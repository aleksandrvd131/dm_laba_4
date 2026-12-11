#include "zeta.h"
#include <math.h>
#include <stdlib.h>

// считаем первые count членов последовательности по формуле (ОПФ или ЭПФ)
ExprError gf_compute_terms(const char *expr_str, int is_egf, int count, double *terms) {
    if (!expr_str || !terms || count <= 0)
        return EXPR_ERR_NULL_ARG;

    ExprNode *root = NULL;
    ExprError err = expr_build_tree(expr_str, &root);
    if (err)
        return err;

    // будем подставлять x = 0 в производные
    TrieNode *vars = trie_create();
    trie_insert(vars, "x", 0.0);

    double val_zero = 0.0;
    err = expr_eval_tree(root, vars, &val_zero);

    if (err == EXPR_ERR_DIV_BY_ZERO && root->type == NODE_DIV) {
        // если в нуле вышло 0/0, просто так подставить x = 0 нельзя
        // раскладываем числитель и знаменатель отдельно и достаем ряд из G(x)*D(x) = N(x)
        long double *num_series = calloc((size_t)(count + 1), sizeof(long double));
        long double *den_series = calloc((size_t)(count + 1), sizeof(long double));
        long double *gf_series = calloc((size_t)count, sizeof(long double));
        ExprNode *num_cur = expr_copy_tree(root->left);
        ExprNode *den_cur = expr_copy_tree(root->right);

        double num_val = 0.0, den_val = 0.0;
        err = expr_eval_tree(num_cur, vars, &num_val);
        if (!err)
            err = expr_eval_tree(den_cur, vars, &den_val);
        // проверяем что это именно 0/0, а не обычное деление на ноль
        if (!err && (fabs(num_val) > EXPR_EPS || fabs(den_val) > EXPR_EPS)) {
            err = EXPR_ERR_DIV_BY_ZERO;
        }

        // берем производные числителя и знаменателя в нуле и делим на m!
        long double fact = 1.0L;
        for (int m = 1; !err && m <= count; m++) {
            ExprNode *num_next = expr_diff_tree(num_cur, "x");
            ExprNode *den_next = expr_diff_tree(den_cur, "x");
            expr_free_tree(num_cur);
            expr_free_tree(den_cur);
            num_cur = num_next;
            den_cur = den_next;

            err = expr_eval_tree(num_cur, vars, &num_val);
            if (!err)
                err = expr_eval_tree(den_cur, vars, &den_val);
            fact *= m;
            num_series[m] = (long double)num_val / fact;
            den_series[m] = (long double)den_val / fact;
        }

        // если и первая производная знаменателя 0, эта схема не сработает
        if (!err && fabsl(den_series[1]) < 1e-15L)
            err = EXPR_ERR_DIV_BY_ZERO;

        // по очереди находим коэффициенты ряда g_n
        fact = 1.0L;
        for (int n = 0; !err && n < count; n++) {
            long double sum = 0.0L;
            for (int j = 0; j < n; j++)
                sum += gf_series[j] * den_series[n + 1 - j];
            gf_series[n] = (num_series[n + 1] - sum) / den_series[1];
            if (n > 0)
                fact *= n;
            // для ЭПФ еще домножаем на n!
            terms[n] = (double)(is_egf ? gf_series[n] * fact : gf_series[n]);
            if (fabs(terms[n]) < EXPR_EPS)
                terms[n] = 0.0;
        }

        expr_free_tree(num_cur);
        expr_free_tree(den_cur);
        free(num_series);
        free(den_series);
        free(gf_series);
    } else if (!err) {
        // обычный случай дифференцируем по очереди и считаем в нуле
        ExprNode *cur = expr_copy_tree(root);
        long double fact = 1.0L;
        terms[0] = (fabs(val_zero) < EXPR_EPS) ? 0.0 : val_zero;

        for (int n = 1; !err && n < count; n++) {
            ExprNode *next = expr_diff_tree(cur, "x");
            expr_free_tree(cur);
            cur = next;

            double dval = 0.0;
            err = expr_eval_tree(cur, vars, &dval);
            fact *= n;
            // для ЭПФ нужна сама производная, для ОПФ делим на n!
            terms[n] = is_egf ? dval : (double)((long double)dval / fact);
            if (fabs(terms[n]) < EXPR_EPS)
                terms[n] = 0.0;
        }
        expr_free_tree(cur);
    }

    expr_free_tree(root);
    trie_free(vars);
    return err;
}

// задание 34 zeta(2k) по формуле Эйлера через числа Бернулли
ExprError zeta_compute_even(int k, double *zeta, double *bernoulli) {
    if (k <= 0 || !zeta)
        return EXPR_ERR_DOMAIN;

    int order = 2 * k;
    double *b = malloc((size_t)(order + 1) * sizeof(double));
    if (!b)
        return EXPR_ERR_MEMORY;

    // числа Бернулли берем из их ЭПФ x / (e^x - 1)
    ExprError err = gf_compute_terms("x / (c_e^x - 1)", 1, order + 1, b);
    if (!err) {
        if (bernoulli)
            *bernoulli = b[order];
        // делим на i прямо в цикле, чтобы факториал и степень не переполнились
        long double res = (long double)b[order] / 2.0L;
        for (int i = 1; i <= order; i++)
            res = res * (2.0L * CONST_PI) / i;
        if ((k + 1) % 2)
            res = -res;
        *zeta = (double)res;
    }

    free(b);
    return err;
}

// задание 35
// из (1-x)*G(x) = -ln(1-x) получаем рекурренту для H_n, чтобы не считать сотни тысяч производных
ExprError zeta_compute_three(double epsilon, double *zeta, int *terms_count) {
    if (epsilon <= 0.0 || !zeta)
        return EXPR_ERR_DOMAIN;

    ExprNode *gf_tree = NULL, *den_tree = NULL, *num_tree = NULL;
    ExprNode *den_diff = NULL, *num_diff = NULL;
    TrieNode *vars = trie_create();
    trie_insert(vars, "x", 0.0);

    ExprError err = expr_build_tree("~ln(1 - x) / (1 - x)", &gf_tree);
    if (!err)
        err = expr_build_tree("1 - x", &den_tree);
    if (!err)
        err = expr_build_tree("~ln(1 - x)", &num_tree);
    if (!err) {
        den_diff = expr_diff_tree(den_tree, "x");
        num_diff = expr_diff_tree(num_tree, "x");
    }

    double h_zero = 0.0, den_zero = 0.0, den_d1 = 0.0, num_d1 = 0.0;
    if (!err)
        err = expr_eval_tree(gf_tree, vars, &h_zero);
    if (!err)
        err = expr_eval_tree(den_tree, vars, &den_zero);
    if (!err)
        err = expr_eval_tree(den_diff, vars, &den_d1);
    if (!err)
        err = expr_eval_tree(num_diff, vars, &num_d1);

    if (!err) {
        long double harmonic = h_zero;
        long double ratio = -den_d1 / den_zero;
        long double num_coeff = num_d1;
        long double sum = 0.0L;
        int n = 1;

        for (;; n++) {
            // пересчитываем следующее H_n из предыдущего
            harmonic = (num_coeff / n - den_d1 * harmonic) / den_zero;
            sum += harmonic / ((long double)n * n);
            num_coeff *= ratio;
            // останавливаемся, когда хвост ряда точно меньше epsilon
            if ((harmonic + 1.0L) / (2.0L * n) < (long double)epsilon)
                break;
        }
        // по формуле sum(H_n / n^2) = 2 * zeta(3)
        *zeta = (double)(0.5L * sum);
        if (terms_count)
            *terms_count = n;
    }

    expr_free_tree(gf_tree);
    expr_free_tree(den_tree);
    expr_free_tree(den_diff);
    expr_free_tree(num_tree);
    expr_free_tree(num_diff);
    trie_free(vars);
    return err;
}
