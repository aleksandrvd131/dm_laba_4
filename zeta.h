#ifndef ZETA_H
#define ZETA_H

#include "expr.h"

// is_egf = 0 для ОПФ, 1 для ЭПФ
ExprError gf_compute_terms(const char *expr_str, int is_egf, int count, double *terms);
ExprError zeta_compute_even(int k, double *zeta, double *bernoulli);
ExprError zeta_compute_three(double epsilon, double *zeta, int *terms_count);

#endif
