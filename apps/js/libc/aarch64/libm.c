// libm.c (ARM64) - the simple maths functions.
//
// ARM64 processors can take square roots and round numbers in one
// instruction, so these are just names for those. The harder ones (sines,
// logarithms, powers...) are in the musl folder next door: they come from
// the musl C library (MIT licence) and are accurate to the last digit or so.
// On PCs, ../x86_64/libm.c asks the processor to do them instead.

#include <math.h>

double fabs(double x)  { return __builtin_fabs(x); }
double sqrt(double x)  { double r; __asm__("fsqrt %d0, %d1" : "=w"(r) : "w"(x)); return r; }
double trunc(double x) { double r; __asm__("frintz %d0, %d1" : "=w"(r) : "w"(x)); return r; }
double floor(double x) { double r; __asm__("frintm %d0, %d1" : "=w"(r) : "w"(x)); return r; }
double ceil(double x)  { double r; __asm__("frintp %d0, %d1" : "=w"(r) : "w"(x)); return r; }
double round(double x) { double r; __asm__("frinta %d0, %d1" : "=w"(r) : "w"(x)); return r; }
double fmax(double x, double y) { double r; __asm__("fmaxnm %d0, %d1, %d2" : "=w"(r) : "w"(x), "w"(y)); return r; }
double fmin(double x, double y) { double r; __asm__("fminnm %d0, %d1, %d2" : "=w"(r) : "w"(x), "w"(y)); return r; }
long lrint(double x)   { long r; __asm__("fcvtns %x0, %d1" : "=r"(r) : "w"(x)); return r; }
