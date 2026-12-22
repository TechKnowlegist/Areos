#ifndef AREOS_JS_SETJMP_H
#define AREOS_JS_SETJMP_H
#if defined(__aarch64__)
typedef unsigned long jmp_buf[22];  // x19 to x30, sp, d8 to d15
#else
typedef unsigned long jmp_buf[8];   // rbx rbp r12 r13 r14 r15 rsp rip
#endif
int setjmp(jmp_buf env) __attribute__((returns_twice));
_Noreturn void longjmp(jmp_buf env, int value);
#endif
