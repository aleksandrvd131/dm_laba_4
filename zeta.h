#ifndef ZETA_H
#define ZETA_H

#include "expr.h"

// первые count членов последовательности по опф (is_egf=0) или эпф (is_egf=1)
ExprError gf_compute_terms(const char *expr_str, int is_egf, int count, double *out_terms);

// задание 34 - zeta(2*k) через формулу эйлера и эпф чисел бернулли
ExprError zeta_compute_even(int k, double *out_zeta, double *out_bernoulli);

// задание 35 - zeta(3) с точностью epsilon через опф гармонических чисел
ExprError zeta_compute_three(double epsilon, double *out_zeta, int *out_terms_count);

#endif
