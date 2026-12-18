#ifndef _KIX_MATH_H
#define _KIX_MATH_H
#define HUGE_VAL (__builtin_huge_val())
#define INFINITY (__builtin_inff())
#define NAN (__builtin_nanf(""))
#define M_E 2.7182818284590452354
#define M_PI 3.14159265358979323846
#define isfinite(x) __builtin_isfinite(x)
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define signbit(x) __builtin_signbit(x)
double fabs(double);
double floor(double);
double ceil(double);
double round(double);
double trunc(double);
double sqrt(double);
double pow(double,double);
double fmod(double,double);
double frexp(double,int *);
double ldexp(double,int);
long double ldexpl(long double,int);
double modf(double,double *);
double sin(double);
double cos(double);
double tan(double);
double log(double);
double exp(double);
#endif
