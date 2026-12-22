/* The few names musl's maths code expects that AREOS's math.h leaves out. */
#include <math.h>
#include <stdint.h>
typedef double double_t;
typedef float float_t;
#define hidden __attribute__((visibility("hidden")))
double scalbn(double, int);
#define FLT_EVAL_METHOD 0
#define weak_alias(old, new)
#define isless(x, y) __builtin_isless(x, y)
#define M_PI_2 1.57079632679489661923
