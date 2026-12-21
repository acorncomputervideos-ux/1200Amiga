/* Minimal freestanding <stdlib.h>. */
#ifndef _STDLIB_H
#define _STDLIB_H
#include <stddef.h>
__attribute__((noreturn)) void exit(int status);
__attribute__((noreturn)) void abort(void);
void qsort(void *base, size_t n, size_t size, int (*cmp)(const void *, const void *));
int abs(int v);
#endif
