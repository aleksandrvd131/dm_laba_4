#include <math.h>
#include <stdio.h>
#include <string.h>

#include "expr.h"
#include "trie.h"
#include "zeta.h"

#define LINE_BUF_SIZE 512

static void trim_newline(char *s) {
    s[strcspn(s, "\r\n")] = '\0';
}

// вычисление выражения и вывод ошибки
static void eval_and_print(const char *expr, const TrieNode *vars) {
    ExprNode *tree = NULL;
    double value = 0.0;
    ExprError err = expr_build_tree(expr, &tree);
    if (!err)
        err = expr_eval_tree(tree, vars, &value);

    switch (err) {
    case EXPR_OK:
        printf("%.6g\n", value);
        break;
    case EXPR_ERR_VAR_NOT_FOUND:
        printf("[нет переменной в trie]\n");
        break;
    case EXPR_ERR_DIV_BY_ZERO:
        printf("[деление на ноль]\n");
        break;
    case EXPR_ERR_DOMAIN:
        printf("[недопустимый аргумент]\n");
        break;
    default:
        printf("[%s]\n", expr_error_message(err));
        break;
    }
    expr_free_tree(tree);
}

// пакетный запуск всех тестов из файла
static void run_from_file(const char *filename) {
    FILE *file = fopen(filename, "r");
    if (!file) {
        printf("не удалось открыть файл: %s\n", filename);
        return;
    }

    TrieNode *vars = trie_create();
    char line[LINE_BUF_SIZE];

    while (fgets(line, sizeof(line), file)) {
        trim_newline(line);
        if (line[0] == '\0' || (line[0] == '/' && line[1] == '/'))
            continue;

        // %n дает сдвиг до начала формулы после аргументов
        if (strncmp(line, "REDUCE ", 7) == 0) {
            ExprNode *tree = NULL;
            ExprError err = expr_build_tree(line + 7, &tree);
            printf("[31] %s  ==>  ", line + 7);
            if (err)
                printf("[%s]\n", expr_error_message(err));
            else {
                expr_print_tree(tree);
                printf("\n");
            }
            expr_free_tree(tree);
        } else if (strncmp(line, "GF ", 3) == 0) {
            int num = 0, is_egf = 0, offset = 0;
            if (sscanf(line + 3, "%d %d %n", &num, &is_egf, &offset) == 2 && offset > 0) {
                double terms[7];
                ExprError err = gf_compute_terms(line + 3 + offset, is_egf, 7, terms);
                printf("[#%d] ", num);
                if (err) {
                    printf("[%s]\n", expr_error_message(err));
                } else {
                    for (int j = 0; j < 7; j++)
                        printf("%.5g%s", terms[j], j < 6 ? ", " : "\n");
                }
            }
        } else if (strncmp(line, "DIFF ", 5) == 0) {
            char var[EXPR_VAR_MAX_LEN];
            int offset = 0;
            if (sscanf(line + 5, "%63s %n", var, &offset) == 1 && offset > 0) {
                ExprNode *tree = NULL;
                ExprError err = expr_build_tree(line + 5 + offset, &tree);
                printf("[32] d(%s)/d%s = ", line + 5 + offset, var);
                if (err) {
                    printf("[%s]\n", expr_error_message(err));
                } else {
                    ExprNode *deriv = expr_diff_tree(tree, var);
                    expr_print_tree(deriv);
                    printf("\n");
                    expr_free_tree(deriv);
                }
                expr_free_tree(tree);
            }
        } else if (strncmp(line, "VAR ", 4) == 0) {
            char name[EXPR_VAR_MAX_LEN];
            double val = 0.0;
            if (sscanf(line + 4, "%63s %lf", name, &val) == 2) {
                if (trie_insert(vars, name, val) != 0)
                    printf("[33] некорректное имя переменной: %s\n", name);
            }
        } else if (strncmp(line, "EVAL ", 5) == 0) {
            printf("[33] %-28s -> ", line + 5);
            eval_and_print(line + 5, vars);
        } else if (strncmp(line, "ZETA2K ", 7) == 0) {
            int k = 0;
            if (sscanf(line + 7, "%d", &k) == 1) {
                double z = 0.0, b = 0.0;
                ExprError err = zeta_compute_even(k, &z, &b);
                if (err)
                    printf("[34] k = %d -> [%s]\n", k, expr_error_message(err));
                else
                    printf("[34] k = %d: B_%-2d = %10.6f,  zeta(%2d) = %.10f\n", k, 2 * k, b, 2 * k, z);
            }
        } else if (strncmp(line, "ZETA3 ", 6) == 0) {
            double eps = 0.0, z = 0.0;
            int cnt = 0;
            if (sscanf(line + 6, "%lf", &eps) == 1) {
                ExprError err = zeta_compute_three(eps, &z, &cnt);
                if (err)
                    printf("[35] eps = %g -> [%s]\n", eps, expr_error_message(err));
                else
                    printf("[35] eps = %-6g -> zeta(3) = %.10f (слагаемых: %d)\n", eps, z, cnt);
            }
        } else {
            printf("неизвестная строка в файле: %s\n", line);
        }
    }

    trie_free(vars);
    fclose(file);
}

int main(void) {
    printf("лабораторная работа 4 по дискретной математике (задания 31-35)\n");
    printf("программа строит и упрощает деревья арифметических выражений,\n");
    printf("ищет частные производные, считает выражения с переменными (trie),\n");
    printf("а еще вычисляет zeta(2k) и zeta(3) через производящие функции\n");

    char buf[LINE_BUF_SIZE];

    // основной цикл меню
    while (1) {
        printf("\nвыбери режим:\n");
        printf("  1 - прогнать все из файла (множественный ввод)\n");
        printf("  2 - построить и упростить выражение (31)\n");
        printf("  3 - найти частную производную (32)\n");
        printf("  4 - вычислить выражение с переменными (33)\n");
        printf("  5 - посчитать zeta(2k) (34)\n");
        printf("  6 - посчитать zeta(3) (35)\n");
        printf("  0 - выход\n");
        printf("> ");

        if (!fgets(buf, sizeof(buf), stdin))
            break;

        int choice = -1;
        if (sscanf(buf, "%d", &choice) != 1) {
            printf("нужно ввести число от 0 до 6\n");
            continue;
        }
        if (choice == 0)
            break;

        if (choice == 1) {
            printf("путь к файлу (enter для input.txt): ");
            if (!fgets(buf, sizeof(buf), stdin))
                break;
            trim_newline(buf);
            run_from_file(buf[0] ? buf : "input.txt");
        } else if (choice == 2) {
            printf("выражение: ");
            if (!fgets(buf, sizeof(buf), stdin))
                break;
            trim_newline(buf);
            ExprNode *tree = NULL;
            ExprError err = expr_build_tree(buf, &tree);
            if (err)
                printf("ошибка: %s\n", expr_error_message(err));
            else {
                printf("результат: ");
                expr_print_tree(tree);
                printf("\n");
            }
            expr_free_tree(tree);
        } else if (choice == 3) {
            char var[EXPR_VAR_MAX_LEN];
            printf("выражение: ");
            if (!fgets(buf, sizeof(buf), stdin))
                break;
            trim_newline(buf);
            printf("переменная: ");
            if (!fgets(var, sizeof(var), stdin))
                break;
            trim_newline(var);

            ExprNode *tree = NULL;
            ExprError err = expr_build_tree(buf, &tree);
            if (err) {
                printf("ошибка: %s\n", expr_error_message(err));
            } else {
                ExprNode *deriv = expr_diff_tree(tree, var);
                if (!deriv) {
                    printf("ошибка: не указана переменная\n");
                } else {
                    printf("df/d%s = ", var);
                    expr_print_tree(deriv);
                    printf("\n");
                    expr_free_tree(deriv);
                }
            }
            expr_free_tree(tree);
        } else if (choice == 4) {
            char expr[LINE_BUF_SIZE];
            printf("выражение: ");
            if (!fgets(expr, sizeof(expr), stdin))
                break;
            trim_newline(expr);

            TrieNode *vars = trie_create();
            printf("переменные в формате 'имя значение' (пустая строка чтобы закончить):\n");
            while (fgets(buf, sizeof(buf), stdin)) {
                trim_newline(buf);
                if (buf[0] == '\0')
                    break;
                char name[EXPR_VAR_MAX_LEN];
                double val = 0.0;
                if (sscanf(buf, "%63s %lf", name, &val) != 2 || trie_insert(vars, name, val) != 0)
                    printf("некорректный ввод (нужно имя из строчных латинских букв и число)\n");
            }
            printf("результат: ");
            eval_and_print(expr, vars);
            trie_free(vars);
        } else if (choice == 5) {
            int k = 0;
            printf("натуральное k: ");
            if (!fgets(buf, sizeof(buf), stdin))
                break;
            if (sscanf(buf, "%d", &k) != 1) {
                printf("нужно ввести целое число\n");
                continue;
            }
            double z = 0.0, b = 0.0;
            ExprError err = zeta_compute_even(k, &z, &b);
            if (err)
                printf("ошибка: %s\n", expr_error_message(err));
            else
                printf("B_%d = %.6f, zeta(%d) = %.10f\n", 2 * k, b, 2 * k, z);
        } else if (choice == 6) {
            double eps = 0.0;
            printf("точность epsilon (например 1e-4): ");
            if (!fgets(buf, sizeof(buf), stdin))
                break;
            if (sscanf(buf, "%lf", &eps) != 1) {
                printf("нужно ввести число\n");
                continue;
            }
            double z = 0.0;
            int cnt = 0;
            ExprError err = zeta_compute_three(eps, &z, &cnt);
            if (err)
                printf("ошибка: %s\n", expr_error_message(err));
            else
                printf("zeta(3) = %.10f (слагаемых: %d)\n", z, cnt);
        } else {
            printf("нет такого пункта\n");
        }
    }

    return 0;
}
