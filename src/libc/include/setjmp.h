/* Minimal freestanding <setjmp.h> for AArch64 (x19-x30, sp, d8-d15). */
#ifndef _SETJMP_H
#define _SETJMP_H
typedef unsigned long jmp_buf[22];
typedef jmp_buf sigjmp_buf;
int  setjmp(jmp_buf env) __attribute__((returns_twice));
__attribute__((noreturn)) void longjmp(jmp_buf env, int val);
#define sigsetjmp(env, save) setjmp(env)
#define siglongjmp(env, val) longjmp(env, val)
#endif
