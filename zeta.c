#include "zeta.h"
#include <math.h>
#include <stdlib.h>

// вычисление первых count членов ряда (опф или эпф) по формуле
ExprError gf_compute_terms(const char *expr_str, int is_egf, int count, double *out_terms) {
    if (!expr_str || !out_terms || count <= 0) return EXPR_ERR_NULL_ARG;

    ExprNode *root = NULL;
    ExprError error = expr_build_tree(expr_str, &root);
    if (error) return error;

    // подстановка x = 0 для поиска производных в нуле
    TrieNode *vars = trie_create();
    trie_insert(vars, "x", 0.0);

    double val_zero = 0.0;
    error = expr_eval_tree(root, vars, &val_zero);

    if (error == EXPR_ERR_DIV_BY_ZERO && root->type == NODE_DIV) {
        // устранимая особенность 0/0, из G(x)*D(x) = N(x) находим коэффициенты ряда
        long double *num_series = (long double *)calloc((size_t)(count + 1), sizeof(long double));
        long double *den_series = (long double *)calloc((size_t)(count + 1), sizeof(long double));
        long double *gf_series = (long double *)calloc((size_t)count, sizeof(long double));
        ExprNode *num_cur = expr_copy_tree(root->left);
        ExprNode *den_cur = expr_copy_tree(root->right);

        double num_val = 0.0, den_val = 0.0;
        error = expr_eval_tree(num_cur, vars, &num_val);
        if (!error) error = expr_eval_tree(den_cur, vars, &den_val);
        // проверка именно на неопределенность 0/0 (иначе реальное деление на ноль)
        if (!error && (fabs(num_val) > EXPR_EPS || fabs(den_val) > EXPR_EPS)) {
            error = EXPR_ERR_DIV_BY_ZERO;
        }

        // разложение числителя и знаменателя в ряд через производные в x = 0, f^(m)(0) / m!
        long double factorial = 1.0L;
        for (int m = 1; !error && m <= count; m++) {
            ExprNode *num_next = expr_diff_tree(num_cur, "x");
            ExprNode *den_next = expr_diff_tree(den_cur, "x");
            expr_free_tree(num_cur);
            expr_free_tree(den_cur);
            num_cur = num_next;
            den_cur = den_next;

            error = expr_eval_tree(num_cur, vars, &num_val);
            if (!error) error = expr_eval_tree(den_cur, vars, &den_val);
            factorial *= m;
            num_series[m] = (long double)num_val / factorial;
            den_series[m] = (long double)den_val / factorial;
        }

        // знаменатель D'(0) == 0 означает кратный корень, рекуррента не применима
        if (!error && fabsl(den_series[1]) < 1e-15L) error = EXPR_ERR_DIV_BY_ZERO;

        // восстановление коэффициентов ряда g(x) из G(x)*D(x) = N(x)
        factorial = 1.0L;
        for (int n = 0; !error && n < count; n++) {
            long double sum = 0.0L;
            for (int j = 0; j < n; j++) sum += gf_series[j] * den_series[n + 1 - j];
            gf_series[n] = (num_series[n + 1] - sum) / den_series[1];
            if (n > 0) factorial *= n;
            // для опф берется коэффициент ряда g_n, для эпф умножается на n!
            out_terms[n] = (double)(is_egf ? gf_series[n] * factorial : gf_series[n]);
            if (fabs(out_terms[n]) < EXPR_EPS) out_terms[n] = 0.0;
        }

        expr_free_tree(num_cur);
        expr_free_tree(den_cur);
        free(num_series);
        free(den_series);
        free(gf_series);
    } else if (!error) {
        // обычный случай - последовательное дифференцирование в x = 0
        ExprNode *current = expr_copy_tree(root);
        long double factorial = 1.0L;
        out_terms[0] = (fabs(val_zero) < EXPR_EPS) ? 0.0 : val_zero;

        for (int n = 1; !error && n < count; n++) {
            ExprNode *next = expr_diff_tree(current, "x");
            expr_free_tree(current);
            current = next;

            double deriv_val = 0.0;
            error = expr_eval_tree(current, vars, &deriv_val);
            factorial *= n;
            // для эпф берется сама производная, для опф деление на n!
            out_terms[n] = is_egf ? deriv_val : (double)((long double)deriv_val / factorial);
            if (fabs(out_terms[n]) < EXPR_EPS) out_terms[n] = 0.0;
        }
        expr_free_tree(current);
    }

    expr_free_tree(root);
    trie_free(vars);
    return error;
}

// задание 34 - zeta(2k) через формулу эйлера и эпф чисел бернулли
ExprError zeta_compute_even(int k, double *out_zeta, double *out_bernoulli) {
    if (k <= 0 || !out_zeta) return EXPR_ERR_DOMAIN;

    int order = 2 * k;
    double *bernoulli = (double *)malloc((size_t)(order + 1) * sizeof(double));
    if (!bernoulli) return EXPR_ERR_MEMORY;

    // получение B_{2k} как 2k-го члена эпф x / (e^x - 1)
    ExprError error = gf_compute_terms("x / (c_e^x - 1)", 1, order + 1, bernoulli);
    if (!error) {
        if (out_bernoulli) *out_bernoulli = bernoulli[order];
        // формула эйлера (-1)^(k+1) * B_{2k} * (2*pi)^(2k) / (2 * (2k)!)
        long double result = (long double)bernoulli[order] / 2.0L;
        for (int i = 1; i <= order; i++) result = result * (2.0L * CONST_PI) / i;
        if ((k + 1) % 2) result = -result;
        *out_zeta = (double)result;
    }

    free(bernoulli);
    return error;
}

/*
 * из опф G(x) = -ln(1-x)/(1-x) следует (1-x)*G(x) = -ln(1-x),
 * откуда d0*H_n + d1*H_{n-1} = [x^n](-ln(1-x)) = 1/n.
 */
ExprError zeta_compute_three(double epsilon, double *out_zeta, int *out_terms_count) {
    if (epsilon <= 0.0 || !out_zeta) return EXPR_ERR_DOMAIN;

    ExprNode *gf_tree = NULL, *den_tree = NULL, *num_tree = NULL;
    ExprNode *den_diff = NULL, *num_diff = NULL;
    TrieNode *vars = trie_create();
    trie_insert(vars, "x", 0.0);

    // разбор опф, знаменателя, числителя и их первых производных
    ExprError error = expr_build_tree("~ln(1 - x) / (1 - x)", &gf_tree);
    if (!error) error = expr_build_tree("1 - x", &den_tree);
    if (!error) error = expr_build_tree("~ln(1 - x)", &num_tree);
    if (!error) {
        den_diff = expr_diff_tree(den_tree, "x");
        num_diff = expr_diff_tree(num_tree, "x");
    }

    double h_zero = 0.0, den_zero = 0.0, den_d1 = 0.0, num_d1 = 0.0;
    if (!error) error = expr_eval_tree(gf_tree, vars, &h_zero);
    if (!error) error = expr_eval_tree(den_tree, vars, &den_zero);
    if (!error) error = expr_eval_tree(den_diff, vars, &den_d1);
    if (!error) error = expr_eval_tree(num_diff, vars, &num_d1);

    if (!error) {
        long double harmonic = h_zero;
        long double ratio = -den_d1 / den_zero;
        long double num_coeff = num_d1;
        long double sum = 0.0L;
        int n = 1;

        // суммирование H_n / n^2 до достижения точности epsilon
        for (;; n++) {
            // рекуррентный пересчет H_n из H_{n-1} без повторного суммирования
            harmonic = (num_coeff / n - den_d1 * harmonic) / den_zero;
            sum += harmonic / ((long double)n * n);
            num_coeff *= ratio;
            // оценка остатка ряда сверху (H_n + 1) / (2 * n)
            if ((harmonic + 1.0L) / (2.0L * n) < (long double)epsilon) break;
        }
        // умножение на 0.5 по тождеству sum(H_n / n^2) = 2 * zeta(3)
        *out_zeta = (double)(0.5L * sum);
        if (out_terms_count) *out_terms_count = n;
    }

    expr_free_tree(gf_tree);
    expr_free_tree(den_tree);
    expr_free_tree(den_diff);
    expr_free_tree(num_tree);
    expr_free_tree(num_diff);
    trie_free(vars);
    return error;
}
