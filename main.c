#include <assert.h>
#include <math.h>
#include <stdio.h>

#include "expr.h"
#include "trie.h"
#include "zeta.h"

int main(void) {
    // задание 31
    printf("ЗАДАНИЕ 31\n");
    const char *reduce_tests[] = {"x + 0 - 0 + y * 0 + z * 1 + w / 1 + 0 / (x + 1)",
                                  "x^0 + y^1 + 2^3 + 4 * 5 - 10 / 2",
                                  "3 * x^2 + 5 * x^2 - 2 * x^2 + y - y",
                                  "x^2 + y + x^2 - (2 * x^2 + y) + (x + 1 - x)",
                                  "(sin(x) + 1) / (1 + sin(x))",
                                  "sin(0) + cos(0) + cos(c_pi) + sin(c_pi) + tg(0) + ln(1) + ln(c_e) + log(c_pi, c_pi)",
                                  "(x^3 + sin(x)) ` x",
                                  "((c_e^x * x) ` x) ` x",
                                  "#x ` x"};
    for (int i = 0; i < 9; i++) {
        ExprNode *tree = NULL;
        assert(expr_build_tree(reduce_tests[i], &tree) == EXPR_OK);
        if (i == 3)
            assert(tree->type == NODE_NUM && fabs(tree->number - 1.0) < EXPR_EPS);
        printf("  %s  ==>  ", reduce_tests[i]);
        expr_print_tree(tree);
        printf("\n");
        expr_free_tree(tree);
    }

    // валидация заданий 21-30 по первым 7 членам ряда
    printf("\nВалидация заданий 21-30\n");
    struct {
        int num, is_egf;
        const char *expr;
        double expected[7];
    } gf_tasks[10] = {{21, 0, "x / (1 - x - x^2)", {0, 1, 1, 2, 3, 5, 8}},
                      {22, 0, "(1 - (1 - 4*x)^0.5) / (2*x)", {1, 1, 2, 5, 14, 42, 132}},
                      {23, 1, "x / (c_e^x - 1)", {1, -0.5, 1.0 / 6, 0, -1.0 / 30, 0, 1.0 / 42}},
                      {24, 0, "~ln(1 - x) / (1 - x)", {0, 1, 1.5, 11.0 / 6, 25.0 / 12, 137.0 / 60, 49.0 / 20}},
                      {25, 1, "c_e^(c_e^x - 1)", {1, 1, 2, 5, 15, 52, 203}},
                      {26, 1, "(1 + sin(x)) / cos(x)", {1, 1, 1, 2, 5, 16, 61}},
                      {27, 1, "x / ln(1 + x)", {1, 0.5, -1.0 / 6, 0.25, -19.0 / 30, 9.0 / 4, -863.0 / 84}},
                      {28, 0, "1 / (1 - 4*x)^0.5", {1, 2, 6, 20, 70, 252, 924}},
                      {29, 1, "c_e^(cos(sin(x)) - 1)", {1, 0, -1, 0, 8, 0, -127}},
                      {30, 1, "c_e^(~x) / (1 - x)", {1, 0, 1, 2, 9, 44, 265}}};
    for (int i = 0; i < 10; i++) {
        double terms[7];
        assert(gf_compute_terms(gf_tasks[i].expr, gf_tasks[i].is_egf, 7, terms) == EXPR_OK);
        printf("  #%d: ", gf_tasks[i].num);
        for (int j = 0; j < 7; j++) {
            assert(fabs(terms[j] - gf_tasks[i].expected[j]) < 1e-6);
            printf("%.5g%s", terms[j], j < 6 ? ", " : "  [OK]\n");
        }
    }

    // задание 32
    printf("\nЗАДАНИЕ 32\n");
    const char *diff_tests[] = {"x^3 * y^2 + sin(x*y)", "tg(x) + ctg(x)", "log(x^2 + 1, 2)", "x^y"};
    for (int i = 0; i < 4; i++) {
        ExprNode *tree = NULL;
        assert(expr_build_tree(diff_tests[i], &tree) == EXPR_OK);
        ExprNode *deriv_x = expr_diff_tree(tree, "x");
        ExprNode *deriv_y = expr_diff_tree(tree, "y");
        printf("  f = %s\n    df/dx = ", diff_tests[i]);
        expr_print_tree(deriv_x);
        printf("\n    df/dy = ");
        expr_print_tree(deriv_y);
        printf("\n");
        expr_free_tree(tree);
        expr_free_tree(deriv_x);
        expr_free_tree(deriv_y);
    }

    // задание 33
    printf("\nЗАДАНИЕ 33\n");
    TrieNode *vars = trie_create();
    trie_insert(vars, "x", 2.0);
    trie_insert(vars, "y", 3.0);
    trie_insert(vars, "alpha", CONST_PI / 4.0);

    const char *eval_tests[] = {
        "x^y + 2*sin(alpha)^2 + #x", "log(x^3, 2) + ln(c_e^y)", "x + z", "1 / (x - 2)", "ln(~x)", "ctg(0)", "2 + * 3"};
    for (int i = 0; i < 7; i++) {
        ExprNode *tree = NULL;
        double value = 0.0;
        printf("  %-28s -> ", eval_tests[i]);
        ExprError error = expr_build_tree(eval_tests[i], &tree);
        if (!error)
            error = expr_eval_tree(tree, vars, &value);
        switch (error) {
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
            printf("[%s]\n", expr_error_message(error));
            break;
        }
        expr_free_tree(tree);
    }
    trie_free(vars);

    // задание 34
    printf("\nЗАДАНИЕ 34\n");
    for (int k = 1; k <= 6; k++) {
        double zeta_val = 0.0, bernoulli_val = 0.0;
        assert(zeta_compute_even(k, &zeta_val, &bernoulli_val) == EXPR_OK);
        printf("  k = %d: B_%-2d = %10.6f,  zeta(%2d) = %.10f\n", k, 2 * k, bernoulli_val, 2 * k, zeta_val);
    }

    // задание 35 - zeta(3) для разных точностей epsilon
    printf("\nЗАДАНИЕ 35\n");
    double epsilons[] = {1e-2, 1e-3, 1e-4, 1e-5};
    for (int i = 0; i < 4; i++) {
        double zeta3_val = 0.0;
        int terms_count = 0;
        assert(zeta_compute_three(epsilons[i], &zeta3_val, &terms_count) == EXPR_OK);
        assert(fabs(zeta3_val - 1.2020569031595942) < epsilons[i]);
        printf("  eps = %-6g -> zeta(3) = %.10f (слагаемых: %d)\n", epsilons[i], zeta3_val, terms_count);
    }

    return 0;
}
