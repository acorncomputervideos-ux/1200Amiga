/* kprintf.h - minimal printf for freestanding builds (%s %c %d %u %x %p, widths). */
#ifndef KPRINTF_H
#define KPRINTF_H

#include <stdarg.h>

/* Provided by the platform layer. */
void plat_putc(char c);

void kputs(const char *s);
void kvprintf(const char *fmt, va_list ap);
void kprintf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

#endif
