/* Minimal freestanding <math.h>, implemented with compiler builtins. */
#ifndef _MATH_H
#define _MATH_H
#define HUGE_VAL  __builtin_huge_val()
#define INFINITY  __builtin_inff()
#define NAN       __builtin_nanf("")
#define isnan(x)  __builtin_isnan(x)
#define isinf(x)  __builtin_isinf(x)
#define signbit(x) __builtin_signbit(x)
static inline double fabs(double x)  { return __builtin_fabs(x); }
static inline double sqrt(double x)  { return __builtin_sqrt(x); }
static inline double floor(double x) { return __builtin_floor(x); }
static inline double ceil(double x)  { return __builtin_ceil(x); }
static inline double trunc(double x) { return __builtin_trunc(x); }
static inline double round(double x) { return __builtin_round(x); }
double pow(double x, double y);
double exp(double x);
double log(double x);
double log10(double x);
double log2(double x);
double sin(double x);
double cos(double x);
double tan(double x);
double atan(double x);
double asin(double x);
double acos(double x);
double sinh(double x);
double cosh(double x);
double tanh(double x);
double atanh(double x);
double fmod(double x, double y);
double ldexp(double x, int e);
double frexp(double x, int *e);
#endif
