#include "oguz_calc.h"
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
typedef struct { const char *p; bool valid; unsigned depth; } parser_t;
static void spaces(parser_t *p) { while (*p->p == ' ') ++p->p; }
static double expression(parser_t *p);
static double factor(parser_t *p) {
    spaces(p);
    if (++p->depth > 16) { p->valid = false; --p->depth; return 0; }
    double value = 0;
    if (*p->p == '+' || *p->p == '-') {
        char sign = *p->p++; value = factor(p); if (sign == '-') value = -value;
    } else if (*p->p == '(') {
        ++p->p; value = expression(p); spaces(p);
        if (*p->p == ')') ++p->p; else p->valid = false;
    } else if (isdigit((unsigned char)*p->p) || *p->p == '.') {
        char *end; value = strtod(p->p,&end);
        if (end == p->p) p->valid = false;
        p->p = end;
    } else p->valid = false;
    --p->depth; return value;
}
static double term(parser_t *p) {
    double value = factor(p); spaces(p);
    while (p->valid && (*p->p == '*' || *p->p == '/')) {
        char op = *p->p++; double right = factor(p);
        if (op == '/' && right == 0) { p->valid = false; return 0; }
        value = op == '*' ? value * right : value / right; spaces(p);
    }
    return value;
}
static double expression(parser_t *p) {
    double value = term(p); spaces(p);
    while (p->valid && (*p->p == '+' || *p->p == '-')) {
        char op = *p->p++; double right = term(p);
        value = op == '+' ? value + right : value - right; spaces(p);
    }
    return value;
}
bool oguz_calc_eval(const char *input, double *result) {
    if (!input || !result || strlen(input) > 95) return false;
    parser_t p = {input,true,0}; double value = expression(&p); spaces(&p);
    if (!p.valid || *p.p || !isfinite(value)) return false;
    *result = value; return true;
}
