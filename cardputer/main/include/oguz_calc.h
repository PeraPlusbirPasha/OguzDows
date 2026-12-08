#pragma once
#include <stdbool.h>
/* Bounded arithmetic expression: + - * /, unary signs and parentheses. */
bool oguz_calc_eval(const char *expression, double *result);
