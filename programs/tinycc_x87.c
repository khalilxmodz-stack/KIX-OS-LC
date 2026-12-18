#include <math.h>

/* i386 TinyCC's host-side constant parser needs a real long-double scale. */
long double ldexpl(long double value, int exponent)
{
    while (exponent > 0) {
        value *= 2.0L;
        --exponent;
    }
    while (exponent < 0) {
        value *= 0.5L;
        ++exponent;
    }
    return value;
}
