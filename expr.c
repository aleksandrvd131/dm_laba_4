#include "expr.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// сравнение double с учетом погрешности
static int doubles_equal(double first, double second) { return fabs(first - second) < EXPR_EPS; }

// проверка числа на целочисленность (округление к ближайшему целому от погрешности double)
static int is_integer(double value) { return doubles_equal(value, floor(value + 0.5)); }

// проверка узла на конкретное число
static int is_const_num(const ExprNode *node, double expected) {
    return node && node->type == NODE_NUM && doubles_equal(node->number, expected);
}

// отцепление потомка от родителя (чтобы не удалить его вместе с родителем)
static ExprNode *detach_child(ExprNode **slot) {
    ExprNode *child = *slot;
    *slot = NULL;
    return child;
}

// текстовое описание кода ошибки
const char *expr_error_message(ExprError error) {
    const char *messages[] = {"OK",
                              "синтаксическая ошибка",
                              "нет памяти",
                              "пустой указатель",
                              "переменная не найдена в trie",
                              "деление на ноль",
                              "выход за область определения",
                              "переполнение"};
    return (error >= 0 && error <= EXPR_ERR_OVERFLOW) ? messages[error] : "ошибка";
}

// создание произвольного узла дерева
static ExprNode *create_node(ExprNodeType type, ExprNode *left, ExprNode *right) {
    ExprNode *node = (ExprNode *)calloc(1, sizeof(ExprNode));
    if (node) {
        node->type = type;
        node->left = left;
        node->right = right;
    }
    return node;
}

// создание числового узла с нормализацией -0.0
static ExprNode *create_num(double value) {
    ExprNode *node = create_node(NODE_NUM, NULL, NULL);
    if (node)
        node->number = doubles_equal(value, 0.0) ? 0.0 : value;
    return node;
}

// создание узла переменной
static ExprNode *create_var(const char *var_name) {
    ExprNode *node = create_node(NODE_VAR, NULL, NULL);
    if (node) {
        strncpy(node->var_name, var_name, EXPR_VAR_MAX_LEN - 1);
        node->var_name[EXPR_VAR_MAX_LEN - 1] = '\0';
    }
    return node;
}

// рекурсивное удаление дерева (снизу вверх)
void expr_free_tree(ExprNode *root) {
    if (!root)
        return;
    expr_free_tree(root->left);
    expr_free_tree(root->right);
    free(root);
}

// глубокое копирование дерева
ExprNode *expr_copy_tree(const ExprNode *root) {
    if (!root)
        return NULL;
    if (root->type == NODE_NUM)
        return create_num(root->number);
    if (root->type == NODE_VAR)
        return create_var(root->var_name);
    return create_node(root->type, expr_copy_tree(root->left), expr_copy_tree(root->right));
}

// структурное равенство деревьев (для + и * порядок потомков не важен)
int expr_nodes_equal(const ExprNode *first, const ExprNode *second) {
    if (!first || !second)
        return first == second;
    if (first->type != second->type)
        return 0;
    if (first->type == NODE_NUM)
        return doubles_equal(first->number, second->number);
    if (first->type == NODE_VAR)
        return strcmp(first->var_name, second->var_name) == 0;
    if (first->type == NODE_ADD || first->type == NODE_MUL) {
        return (expr_nodes_equal(first->left, second->left) && expr_nodes_equal(first->right, second->right)) ||
               (expr_nodes_equal(first->left, second->right) && expr_nodes_equal(first->right, second->left));
    }
    return expr_nodes_equal(first->left, second->left) && expr_nodes_equal(first->right, second->right);
}

// проверка наличия переменной в поддереве
static int tree_contains_var(const ExprNode *node, const char *var_name) {
    if (!node)
        return 0;
    if (node->type == NODE_VAR)
        return strcmp(node->var_name, var_name) == 0;
    return tree_contains_var(node->left, var_name) || tree_contains_var(node->right, var_name);
}

// выделение числового коэффициента, для (coeff * base) возврат base
static const ExprNode *split_coeff(const ExprNode *node, double *out_coeff) {
    if (node->type == NODE_MUL && node->left->type == NODE_NUM) {
        *out_coeff = node->left->number;
        return node->right;
    }
    *out_coeff = 1.0;
    return node;
}

// объединение (coeff * base) с подходящим слагаемым в дереве sum, при base == NULL поиск NODE_NUM
static ExprNode *merge_like_term(ExprNode *sum, const ExprNode *base, double coeff) {
    // режим 1 - слияние с обычным числом (base == NULL)
    if (!base && sum->type == NODE_NUM) {
        double value = sum->number + coeff;
        sum->number = doubles_equal(value, 0.0) ? 0.0 : value;
        return sum;
    }
    // режим 2 - совпадение базы слагаемого, сложение коэффициентов
    double sum_coeff;
    const ExprNode *sum_base = split_coeff(sum, &sum_coeff);
    if (base && expr_nodes_equal(sum_base, base)) {
        ExprNode *res = expr_simplify_tree(create_node(NODE_MUL, create_num(sum_coeff + coeff), expr_copy_tree(base)));
        expr_free_tree(sum);
        return res;
    }
    if (sum->type == NODE_ADD || sum->type == NODE_SUB) {
        int sign = (sum->type == NODE_ADD) ? 1 : -1;
        // при спуске в правую ветку разности знак coeff меняется (A - B + C = A - (B - C))
        ExprNode *merged = merge_like_term(sum->right, base, sign * coeff);
        if (merged) {
            sum->right = merged;
            return expr_simplify_tree(sum);
        }
        merged = merge_like_term(sum->left, base, coeff);
        if (merged) {
            sum->left = merged;
            return expr_simplify_tree(sum);
        }
    }
    return NULL;
}

// едукция дерева

// упрощение дерева снизу вверх
ExprNode *expr_simplify_tree(ExprNode *node) {
    if (!node)
        return NULL;
    node->left = expr_simplify_tree(node->left);
    node->right = expr_simplify_tree(node->right);

    ExprNode *left = node->left;
    ExprNode *right = node->right;

    if (node->type == NODE_ADD || node->type == NODE_SUB) {
        int sign = (node->type == NODE_ADD) ? 1 : -1;

        if (left->type == NODE_NUM && right->type == NODE_NUM) {
            double value = left->number + sign * right->number;
            expr_free_tree(node);
            return create_num(value);
        }
        if (is_const_num(right, 0.0)) {
            ExprNode *res = detach_child(&node->left);
            expr_free_tree(node);
            return res;
        }
        // 0 - x -> (-1) * x
        if (is_const_num(left, 0.0)) {
            ExprNode *res = detach_child(&node->right);
            expr_free_tree(node);
            return (sign == 1) ? res : expr_simplify_tree(create_node(NODE_MUL, create_num(-1.0), res));
        }
        // приведение правоассоциативной суммы/разности к левой цепочке для раскрытия скобок
        if (right->type == NODE_ADD || right->type == NODE_SUB) {
            ExprNodeType outer_op = (sign == 1) ? right->type : (right->type == NODE_ADD ? NODE_SUB : NODE_ADD);
            ExprNode *res = create_node(outer_op, create_node(node->type, detach_child(&node->left), detach_child(&right->left)),
                                        detach_child(&right->right));
            expr_free_tree(node);
            return expr_simplify_tree(res);
        }

        double right_coeff = right->number;
        const ExprNode *right_base = (right->type == NODE_NUM) ? NULL : split_coeff(right, &right_coeff);
        ExprNode *merged = merge_like_term(left, right_base, sign * right_coeff);
        if (merged) {
            node->left = NULL;
            expr_free_tree(node);
            return merged;
        }

        // перенос отрицательного знака правого слагаемого в операцию (x + (-2) -> x - 2)
        if (right->type == NODE_NUM && right->number < 0.0) {
            node->type = (sign == 1) ? NODE_SUB : NODE_ADD;
            right->number = -right->number;
        } else if (right->type == NODE_MUL && right->left->type == NODE_NUM && right->left->number < 0.0) {
            node->type = (sign == 1) ? NODE_SUB : NODE_ADD;
            right->left->number = -right->left->number;
            node->right = expr_simplify_tree(right);
            return expr_simplify_tree(node);
        }
        // в сложении число всегда ставится справа (5 + x -> x + 5)
        if (node->type == NODE_ADD && left->type == NODE_NUM) {
            node->left = right;
            node->right = left;
        }
        return node;
    }

    if (node->type == NODE_MUL) {
        if (left->type == NODE_NUM && right->type == NODE_NUM) {
            double value = left->number * right->number;
            expr_free_tree(node);
            return create_num(value);
        }
        if (is_const_num(left, 0.0) || is_const_num(right, 0.0)) {
            expr_free_tree(node);
            return create_num(0.0);
        }
        if (is_const_num(left, 1.0)) {
            ExprNode *res = detach_child(&node->right);
            expr_free_tree(node);
            return res;
        }
        if (is_const_num(right, 1.0)) {
            ExprNode *res = detach_child(&node->left);
            expr_free_tree(node);
            return res;
        }
        // вынос числа влево для единообразия (x * 3 -> 3 * x)
        if (right->type == NODE_NUM) {
            node->left = right;
            node->right = left;
            left = node->left;
            right = node->right;
        }
        // схлопывание вложенных числовых множителей c1 * (c2 * x) -> (c1*c2) * x
        if (left->type == NODE_NUM && right->type == NODE_MUL && right->left->type == NODE_NUM) {
            right->left->number *= left->number;
            ExprNode *res = detach_child(&node->right);
            expr_free_tree(node);
            return expr_simplify_tree(res);
        }
        // вынос числового коэффициента наружу из левого/правого произведения
        if (left->type == NODE_MUL && left->left->type == NODE_NUM) {
            ExprNode *res = create_node(NODE_MUL, create_num(left->left->number),
                                        create_node(NODE_MUL, detach_child(&left->right), detach_child(&node->right)));
            expr_free_tree(node);
            return expr_simplify_tree(res);
        }
        if (right->type == NODE_MUL && right->left->type == NODE_NUM) {
            ExprNode *res = create_node(NODE_MUL, create_num(right->left->number),
                                        create_node(NODE_MUL, detach_child(&node->left), detach_child(&right->right)));
            expr_free_tree(node);
            return expr_simplify_tree(res);
        }
        // занос множителя в числитель дроби
        if (left->type == NODE_DIV) {
            ExprNode *res = create_node(NODE_DIV, create_node(NODE_MUL, detach_child(&left->left), detach_child(&node->right)),
                                        detach_child(&left->right));
            expr_free_tree(node);
            return expr_simplify_tree(res);
        }
        if (right->type == NODE_DIV) {
            ExprNode *res = create_node(NODE_DIV, create_node(NODE_MUL, detach_child(&node->left), detach_child(&right->left)),
                                        detach_child(&right->right));
            expr_free_tree(node);
            return expr_simplify_tree(res);
        }

        // сложение показателей при одинаковом основании (x^a * x^b -> x^(a+b))
        const ExprNode *base_left = (left->type == NODE_POW && left->right->type == NODE_NUM) ? left->left : left;
        const ExprNode *base_right = (right->type == NODE_POW && right->right->type == NODE_NUM) ? right->left : right;
        if (expr_nodes_equal(base_left, base_right) && !(base_left->type == NODE_NUM && base_left->number < 0.0)) {
            double exp_left = (base_left != left) ? left->right->number : 1.0;
            double exp_right = (base_right != right) ? right->right->number : 1.0;
            ExprNode *res = expr_simplify_tree(create_node(NODE_POW, expr_copy_tree(base_left), create_num(exp_left + exp_right)));
            expr_free_tree(node);
            return res;
        }
        return node;
    }

    if (node->type == NODE_DIV) {
        if (is_const_num(right, 0.0))
            return node; // оставляем, чтобы eval поймал деление на 0
        if (is_const_num(left, 0.0)) {
            expr_free_tree(node);
            return create_num(0.0);
        }
        if (is_const_num(right, 1.0)) {
            ExprNode *res = detach_child(&node->left);
            expr_free_tree(node);
            return res;
        }
        if (left->type == NODE_NUM && right->type == NODE_NUM) {
            double value = left->number / right->number;
            expr_free_tree(node);
            return create_num(value);
        }
        if (expr_nodes_equal(left, right)) {
            expr_free_tree(node);
            return create_num(1.0);
        }

        // сокращение одинаковых выражений с коэффициентами (c1*A)/(c2*A) -> c1/c2
        double left_coeff, right_coeff;
        const ExprNode *left_base = split_coeff(left, &left_coeff);
        const ExprNode *right_base = split_coeff(right, &right_coeff);
        if (expr_nodes_equal(left_base, right_base)) {
            expr_free_tree(node);
            return create_num(left_coeff / right_coeff);
        }
        // переворот многоэтажных дробей
        if (left->type == NODE_DIV) {
            ExprNode *res = create_node(NODE_DIV, detach_child(&left->left),
                                        create_node(NODE_MUL, detach_child(&left->right), detach_child(&node->right)));
            expr_free_tree(node);
            return expr_simplify_tree(res);
        }
        if (right->type == NODE_DIV) {
            ExprNode *res = create_node(NODE_DIV, create_node(NODE_MUL, detach_child(&node->left), detach_child(&right->right)),
                                        detach_child(&right->left));
            expr_free_tree(node);
            return expr_simplify_tree(res);
        }
        // замена деления на число умножением (x / 2 -> 0.5 * x) для приведения подобных
        if (right->type == NODE_NUM) {
            ExprNode *res = create_node(NODE_MUL, create_num(1.0 / right->number), detach_child(&node->left));
            expr_free_tree(node);
            return expr_simplify_tree(res);
        }

        // сокращение степеней с одинаковым основанием (x^a / x^b)
        const ExprNode *base_left = (left->type == NODE_POW && left->right->type == NODE_NUM) ? left->left : left;
        const ExprNode *base_right = (right->type == NODE_POW && right->right->type == NODE_NUM) ? right->left : right;
        if (expr_nodes_equal(base_left, base_right)) {
            double exp_left = (base_left != left) ? left->right->number : 1.0;
            double exp_right = (base_right != right) ? right->right->number : 1.0;
            ExprNode *base_copy = expr_copy_tree(base_left);
            expr_free_tree(node);
            if (exp_left >= exp_right) {
                return expr_simplify_tree(create_node(NODE_POW, base_copy, create_num(exp_left - exp_right)));
            }
            return expr_simplify_tree(
                create_node(NODE_DIV, create_num(1.0), create_node(NODE_POW, base_copy, create_num(exp_right - exp_left))));
        }
        return node;
    }

    if (node->type == NODE_POW) {
        if (right->type == NODE_NUM) {
            // 0^0 не трогается, чтобы eval поймал ошибку области определения
            if (doubles_equal(right->number, 0.0) && !is_const_num(left, 0.0)) {
                expr_free_tree(node);
                return create_num(1.0);
            }
            if (doubles_equal(right->number, 1.0)) {
                ExprNode *res = detach_child(&node->left);
                expr_free_tree(node);
                return res;
            }
            if (left->type == NODE_NUM && (left->number > 0.0 || (doubles_equal(left->number, 0.0) && right->number > 0.0) ||
                                           (left->number < 0.0 && is_integer(right->number)))) {
                double value = pow(left->number, right->number);
                if (!isnan(value) && !isinf(value)) {
                    expr_free_tree(node);
                    return create_num(value);
                }
            }
            // свертка (A^b)^c -> A^(b*c) только при целом c (иначе возможна потеря ОДЗ)
            if (left->type == NODE_POW && left->right->type == NODE_NUM && is_integer(right->number)) {
                ExprNode *res = create_node(NODE_POW, detach_child(&left->left), create_num(left->right->number * right->number));
                expr_free_tree(node);
                return expr_simplify_tree(res);
            }
        }
        if (is_const_num(left, 1.0)) {
            expr_free_tree(node);
            return create_num(1.0);
        }
        return node;
    }

    // табличные значения элементарных функций в точках 0, 1, e и pi
    if (node->type == NODE_SIN && left->type == NODE_NUM &&
        (doubles_equal(left->number, 0.0) || doubles_equal(fabs(left->number), CONST_PI))) {
        expr_free_tree(node);
        return create_num(0.0);
    }
    if (node->type == NODE_COS && left->type == NODE_NUM) {
        if (doubles_equal(left->number, 0.0)) {
            expr_free_tree(node);
            return create_num(1.0);
        }
        if (doubles_equal(fabs(left->number), CONST_PI)) {
            expr_free_tree(node);
            return create_num(-1.0);
        }
    }
    if (node->type == NODE_TG && left->type == NODE_NUM &&
        (doubles_equal(left->number, 0.0) || doubles_equal(fabs(left->number), CONST_PI))) {
        expr_free_tree(node);
        return create_num(0.0);
    }
    if (node->type == NODE_LN && left->type == NODE_NUM) {
        if (doubles_equal(left->number, 1.0)) {
            expr_free_tree(node);
            return create_num(0.0);
        }
        if (doubles_equal(left->number, CONST_E)) {
            expr_free_tree(node);
            return create_num(1.0);
        }
    }
    if (node->type == NODE_LOG) {
        int bad_base = (right->type == NODE_NUM && (right->number <= 0.0 || doubles_equal(right->number, 1.0)));
        if (!bad_base && is_const_num(left, 1.0)) {
            expr_free_tree(node);
            return create_num(0.0);
        }
        if (!bad_base && expr_nodes_equal(left, right)) {
            expr_free_tree(node);
            return create_num(1.0);
        }
        // замена log(x, e) на ln(x)
        if (is_const_num(right, CONST_E)) {
            ExprNode *res = create_node(NODE_LN, detach_child(&node->left), NULL);
            expr_free_tree(node);
            return expr_simplify_tree(res);
        }
    }
    return node;
}

// ---------------- задание 32 - дифференцирование ----------------

// символьная производная узла по переменной var_name без финального упрощения
static ExprNode *diff_node(const ExprNode *node, const char *var_name) {
    // быстрый выход, при отсутствии переменной в поддереве производная равна 0
    if (!node || !tree_contains_var(node, var_name))
        return create_num(0.0);

    const ExprNode *left = node->left;
    const ExprNode *right = node->right;

    switch (node->type) {
    case NODE_NUM:
        return create_num(0.0);
    case NODE_VAR:
        return create_num(strcmp(node->var_name, var_name) == 0 ? 1.0 : 0.0);
    case NODE_ADD:
        return create_node(NODE_ADD, diff_node(left, var_name), diff_node(right, var_name));
    case NODE_SUB:
        return create_node(NODE_SUB, diff_node(left, var_name), diff_node(right, var_name));
    case NODE_MUL:
        return create_node(NODE_ADD, create_node(NODE_MUL, diff_node(left, var_name), expr_copy_tree(right)),
                           create_node(NODE_MUL, expr_copy_tree(left), diff_node(right, var_name)));
    case NODE_DIV:
        // (u / B^c)' = (u'*B - c*u*B') / B^(c+1), не раздувает степень знаменателя
        if (right->type == NODE_POW && right->right->type == NODE_NUM) {
            double power = right->right->number;
            ExprNode *num = create_node(
                NODE_SUB, create_node(NODE_MUL, diff_node(left, var_name), expr_copy_tree(right->left)),
                create_node(NODE_MUL, create_num(power), create_node(NODE_MUL, expr_copy_tree(left), diff_node(right->left, var_name))));
            return create_node(NODE_DIV, num, create_node(NODE_POW, expr_copy_tree(right->left), create_num(power + 1.0)));
        }
        return create_node(NODE_DIV,
                           create_node(NODE_SUB, create_node(NODE_MUL, diff_node(left, var_name), expr_copy_tree(right)),
                                       create_node(NODE_MUL, expr_copy_tree(left), diff_node(right, var_name))),
                           create_node(NODE_POW, expr_copy_tree(right), create_num(2.0)));
    case NODE_POW: {
        int left_depends = tree_contains_var(left, var_name);
        int right_depends = tree_contains_var(right, var_name);
        // степенная функция u^c
        if (left_depends && !right_depends) {
            return create_node(
                NODE_MUL,
                create_node(NODE_MUL, expr_copy_tree(right),
                            create_node(NODE_POW, expr_copy_tree(left), create_node(NODE_SUB, expr_copy_tree(right), create_num(1.0)))),
                diff_node(left, var_name));
        }
        // показательная функция c^v
        if (!left_depends && right_depends) {
            return create_node(NODE_MUL, create_node(NODE_MUL, expr_copy_tree(node), create_node(NODE_LN, expr_copy_tree(left), NULL)),
                               diff_node(right, var_name));
        }
        // общий случай (u^v)' = u^v * (v'*ln(u) + v*u'/u)
        return create_node(NODE_MUL, expr_copy_tree(node),
                           create_node(NODE_ADD,
                                       create_node(NODE_MUL, diff_node(right, var_name), create_node(NODE_LN, expr_copy_tree(left), NULL)),
                                       create_node(NODE_DIV, create_node(NODE_MUL, expr_copy_tree(right), diff_node(left, var_name)),
                                                   expr_copy_tree(left))));
    }
    case NODE_SIN:
        return create_node(NODE_MUL, create_node(NODE_COS, expr_copy_tree(left), NULL), diff_node(left, var_name));
    case NODE_COS:
        return create_node(NODE_MUL, create_num(-1.0),
                           create_node(NODE_MUL, create_node(NODE_SIN, expr_copy_tree(left), NULL), diff_node(left, var_name)));
    case NODE_TG:
        return create_node(NODE_DIV, diff_node(left, var_name),
                           create_node(NODE_POW, create_node(NODE_COS, expr_copy_tree(left), NULL), create_num(2.0)));
    case NODE_CTG:
        return create_node(NODE_DIV, create_node(NODE_MUL, create_num(-1.0), diff_node(left, var_name)),
                           create_node(NODE_POW, create_node(NODE_SIN, expr_copy_tree(left), NULL), create_num(2.0)));
    case NODE_LN:
        return create_node(NODE_DIV, diff_node(left, var_name), expr_copy_tree(left));
    case NODE_LOG: {
        if (!tree_contains_var(right, var_name)) {
            return create_node(NODE_DIV, diff_node(left, var_name),
                               create_node(NODE_MUL, expr_copy_tree(left), create_node(NODE_LN, expr_copy_tree(right), NULL)));
        }
        // при переменной в основании переход к ln(u)/ln(v)
        ExprNode *ratio =
            create_node(NODE_DIV, create_node(NODE_LN, expr_copy_tree(left), NULL), create_node(NODE_LN, expr_copy_tree(right), NULL));
        ExprNode *res = diff_node(ratio, var_name);
        expr_free_tree(ratio);
        return res;
    }
    }
    return create_num(0.0);
}

// дифференцирование с последующей редукцией
ExprNode *expr_diff_tree(const ExprNode *root, const char *var_name) {
    if (!root || !var_name || !var_name[0])
        return NULL;
    return expr_simplify_tree(diff_node(root, var_name));
}

// ---------------- задание 31 - парсер ----------------

// состояние парсера - строка, текущая позиция, код ошибки
typedef struct {
    const char *input;
    int pos;
    ExprError error;
} ExprParser;

// пропуск пробельных символов
static void skip_spaces(ExprParser *parser) {
    while (isspace((unsigned char)parser->input[parser->pos]))
        parser->pos++;
}

// проверка имени на зарезервированную функцию
static int is_func_name(const char *word) {
    return !strcmp(word, "sin") || !strcmp(word, "cos") || !strcmp(word, "tg") || !strcmp(word, "ctg") || !strcmp(word, "ln") ||
           !strcmp(word, "log");
}

static ExprNode *parse_add(ExprParser *parser);
static ExprNode *parse_unary(ExprParser *parser);

// чтение идентификатора из строчных латинских букв
static int read_ident(ExprParser *parser, char *out_word) {
    int len = 0;
    skip_spaces(parser);
    while (parser->input[parser->pos] >= 'a' && parser->input[parser->pos] <= 'z' && len < EXPR_VAR_MAX_LEN - 1) {
        out_word[len++] = parser->input[parser->pos++];
    }
    out_word[len] = '\0';
    return len > 0 && !isalnum((unsigned char)parser->input[parser->pos]) && parser->input[parser->pos] != '_';
}

// разбор базовых элементов - скобки, числа, константы c_e/c_pi, переменные и функции
static ExprNode *parse_primary(ExprParser *parser) {
    skip_spaces(parser);
    char cur = parser->input[parser->pos];

    if (cur == '(') {
        parser->pos++;
        ExprNode *inner = parse_add(parser);
        skip_spaces(parser);
        if (parser->error || parser->input[parser->pos] != ')') {
            expr_free_tree(inner);
            parser->error = EXPR_ERR_SYNTAX;
            return NULL;
        }
        parser->pos++;
        return inner;
    }

    if (isdigit((unsigned char)cur) || (cur == '.' && isdigit((unsigned char)parser->input[parser->pos + 1]))) {
        char *end_ptr = NULL;
        double value = strtod(parser->input + parser->pos, &end_ptr);
        parser->pos = (int)(end_ptr - parser->input);
        return create_num(value);
    }

    // проверка окончания слова (чтобы c_e1 не прочиталось как c_e)
    if (!strncmp(parser->input + parser->pos, "c_e", 3) && !isalnum((unsigned char)parser->input[parser->pos + 3]) &&
        parser->input[parser->pos + 3] != '_') {
        parser->pos += 3;
        return create_num(CONST_E);
    }
    if (!strncmp(parser->input + parser->pos, "c_pi", 4) && !isalnum((unsigned char)parser->input[parser->pos + 4]) &&
        parser->input[parser->pos + 4] != '_') {
        parser->pos += 4;
        return create_num(CONST_PI);
    }

    char word[EXPR_VAR_MAX_LEN];
    if (cur >= 'a' && cur <= 'z' && read_ident(parser, word)) {
        if (!is_func_name(word))
            return create_var(word);

        skip_spaces(parser);
        if (parser->input[parser->pos] != '(') {
            parser->error = EXPR_ERR_SYNTAX;
            return NULL;
        }
        parser->pos++;

        // для log считывание второго аргумента после запятой
        ExprNode *arg1 = parse_add(parser);
        ExprNode *arg2 = NULL;
        if (!parser->error && !strcmp(word, "log")) {
            skip_spaces(parser);
            if (parser->input[parser->pos] != ',') {
                parser->error = EXPR_ERR_SYNTAX;
            } else {
                parser->pos++;
                arg2 = parse_add(parser);
            }
        }
        skip_spaces(parser);
        if (parser->error || parser->input[parser->pos] != ')') {
            expr_free_tree(arg1);
            expr_free_tree(arg2);
            parser->error = EXPR_ERR_SYNTAX;
            return NULL;
        }
        parser->pos++;

        ExprNodeType fn_type = !strcmp(word, "sin")   ? NODE_SIN
                               : !strcmp(word, "cos") ? NODE_COS
                               : !strcmp(word, "tg")  ? NODE_TG
                               : !strcmp(word, "ctg") ? NODE_CTG
                               : !strcmp(word, "ln")  ? NODE_LN
                                                      : NODE_LOG;
        return create_node(fn_type, arg1, arg2);
    }

    parser->error = EXPR_ERR_SYNTAX;
    return NULL;
}

// разбор степени (^), правоассоциативность через parse_unary
static ExprNode *parse_pow(ExprParser *parser) {
    ExprNode *base = parse_primary(parser);
    skip_spaces(parser);
    if (!parser->error && parser->input[parser->pos] == '^') {
        parser->pos++;
        ExprNode *exponent = parse_unary(parser);
        if (parser->error) {
            expr_free_tree(base);
            expr_free_tree(exponent);
            return NULL;
        }
        return create_node(NODE_POW, base, exponent);
    }
    return base;
}

// разбор унарных операций (-, ~, #)
static ExprNode *parse_unary(ExprParser *parser) {
    skip_spaces(parser);
    char op = parser->input[parser->pos];
    if (op == '~' || op == '-' || op == '#') {
        parser->pos++;
        ExprNode *arg = parse_unary(parser);
        if (parser->error) {
            expr_free_tree(arg);
            return NULL;
        }
        // ~a как (-1)*a, #a как 1/a
        return (op == '#') ? create_node(NODE_DIV, create_num(1.0), arg) : create_node(NODE_MUL, create_num(-1.0), arg);
    }
    return parse_pow(parser);
}

// разбор оператора дифференцирования (`)
static ExprNode *parse_diff(ExprParser *parser) {
    ExprNode *left = parse_unary(parser);
    while (!parser->error) {
        skip_spaces(parser);
        if (parser->input[parser->pos] != '`')
            break;
        parser->pos++;
        char var_name[EXPR_VAR_MAX_LEN];
        if (!read_ident(parser, var_name) || is_func_name(var_name)) {
            expr_free_tree(left);
            parser->error = EXPR_ERR_SYNTAX;
            return NULL;
        }
        ExprNode *deriv = expr_diff_tree(left, var_name);
        expr_free_tree(left);
        left = deriv;
    }
    return left;
}

// разбор умножения и деления (*, /)
static ExprNode *parse_mul(ExprParser *parser) {
    ExprNode *left = parse_diff(parser);
    while (!parser->error) {
        skip_spaces(parser);
        char op = parser->input[parser->pos];
        if (op != '*' && op != '/')
            break;
        parser->pos++;
        ExprNode *right = parse_diff(parser);
        if (parser->error) {
            expr_free_tree(left);
            expr_free_tree(right);
            return NULL;
        }
        left = create_node(op == '*' ? NODE_MUL : NODE_DIV, left, right);
    }
    return left;
}

// разбор сложения и вычитания (+, -)
static ExprNode *parse_add(ExprParser *parser) {
    ExprNode *left = parse_mul(parser);
    while (!parser->error) {
        skip_spaces(parser);
        char op = parser->input[parser->pos];
        if (op != '+' && op != '-')
            break;
        parser->pos++;
        ExprNode *right = parse_mul(parser);
        if (parser->error) {
            expr_free_tree(left);
            expr_free_tree(right);
            return NULL;
        }
        left = create_node(op == '+' ? NODE_ADD : NODE_SUB, left, right);
    }
    return left;
}

// полный разбор строки в упрощенное дерево
ExprError expr_build_tree(const char *input, ExprNode **out_root) {
    if (!input || !out_root)
        return EXPR_ERR_NULL_ARG;
    *out_root = NULL;

    ExprParser parser = {input, 0, EXPR_OK};
    ExprNode *root = parse_add(&parser);
    skip_spaces(&parser);
    if (parser.error || parser.input[parser.pos] != '\0' || !root) {
        expr_free_tree(root);
        return parser.error ? parser.error : EXPR_ERR_SYNTAX;
    }
    *out_root = expr_simplify_tree(root);
    return *out_root ? EXPR_OK : EXPR_ERR_MEMORY;
}

// ---------------- задание 33 - вычисление и печать ----------------

// рекурсивное вычисление значения дерева с проверкой области определения
ExprError expr_eval_tree(const ExprNode *root, const TrieNode *vars, double *out_result) {
    if (!root || !out_result)
        return EXPR_ERR_NULL_ARG;
    if (root->type == NODE_NUM) {
        *out_result = root->number;
        return EXPR_OK;
    }
    if (root->type == NODE_VAR) {
        return trie_find(vars, root->var_name, out_result) ? EXPR_OK : EXPR_ERR_VAR_NOT_FOUND;
    }

    double left_val = 0.0, right_val = 0.0, result = 0.0;
    ExprError error = expr_eval_tree(root->left, vars, &left_val);
    if (error)
        return error;
    if (root->right && (error = expr_eval_tree(root->right, vars, &right_val)))
        return error;

    switch (root->type) {
    case NODE_ADD:
        result = left_val + right_val;
        break;
    case NODE_SUB:
        result = left_val - right_val;
        break;
    case NODE_MUL:
        result = left_val * right_val;
        break;
    case NODE_DIV:
        if (fabs(right_val) < 1e-15)
            return EXPR_ERR_DIV_BY_ZERO;
        result = left_val / right_val;
        break;
    case NODE_POW:
        // 0 в отрицательной степени -> деление на ноль
        if (fabs(left_val) < 1e-15 && right_val < 0.0)
            return EXPR_ERR_DIV_BY_ZERO;
        // 0^0 и отрицательное число в нецелой степени -> выход за ОДЗ
        if ((fabs(left_val) < 1e-15 && fabs(right_val) < 1e-15) || (left_val < 0.0 && !is_integer(right_val))) {
            return EXPR_ERR_DOMAIN;
        }
        result = pow(left_val, right_val);
        break;
    case NODE_SIN:
        result = sin(left_val);
        break;
    case NODE_COS:
        result = cos(left_val);
        break;
    case NODE_TG:
        if (fabs(cos(left_val)) < EXPR_EPS)
            return EXPR_ERR_DOMAIN;
        result = tan(left_val);
        break;
    case NODE_CTG:
        if (fabs(sin(left_val)) < EXPR_EPS)
            return EXPR_ERR_DOMAIN;
        result = cos(left_val) / sin(left_val);
        break;
    case NODE_LN:
        if (left_val <= 0.0)
            return EXPR_ERR_DOMAIN;
        result = log(left_val);
        break;
    case NODE_LOG:
        if (left_val <= 0.0 || right_val <= 0.0 || doubles_equal(right_val, 1.0)) {
            return EXPR_ERR_DOMAIN;
        }
        result = log(left_val) / log(right_val);
        break;
    default:
        break;
    }

    if (isnan(result) || isinf(result))
        return EXPR_ERR_OVERFLOW;
    // зачистка -0.0 и машинной погрешности около нуля
    *out_result = doubles_equal(result, 0.0) ? 0.0 : result;
    return EXPR_OK;
}

// печать дерева в инфиксной форме
void expr_print_tree(const ExprNode *root) {
    if (!root)
        return;
    if (root->type == NODE_NUM) {
        if (doubles_equal(root->number, CONST_E))
            printf("c_e");
        else if (doubles_equal(root->number, CONST_PI))
            printf("c_pi");
        else if (root->number < 0.0)
            printf("~%.6g", -root->number);
        else
            printf("%.6g", root->number);
    } else if (root->type == NODE_VAR) {
        printf("%s", root->var_name);
    } else if (root->type >= NODE_ADD && root->type <= NODE_POW) {
        const char *ops[] = {" + ", " - ", " * ", " / ", "^"};
        printf("(");
        expr_print_tree(root->left);
        printf("%s", ops[root->type - NODE_ADD]);
        expr_print_tree(root->right);
        printf(")");
    } else if (root->type == NODE_LOG) {
        printf("log(");
        expr_print_tree(root->left);
        printf(", ");
        expr_print_tree(root->right);
        printf(")");
    } else {
        const char *funcs[] = {"sin", "cos", "tg", "ctg", "ln"};
        printf("%s(", funcs[root->type - NODE_SIN]);
        expr_print_tree(root->left);
        printf(")");
    }
}
