/*
 * libc.c - the few C library functions Musashi needs on bare metal.
 *
 * Musashi's FPU code calls sprintf("%e") and sscanf("%le") when converting
 * packed-decimal FPU values; a 68EC020 has no FPU, so those paths never run
 * here and get simple stand-ins.
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../lib/kprintf.h"
#include "../platform/platform.h"

FILE *const stdout = (FILE *)1;
FILE *const stderr = (FILE *)2;

size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++)) {} return r; }
char *strcat(char *d, const char *s) { strcpy(d + strlen(d), s); return d; }
int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}
int abs(int v) { return v < 0 ? -v : v; }

struct out { char *buf; size_t n, len; };

static void emit(struct out *o, char c)
{
    if (o->len + 1 < o->n) o->buf[o->len] = c;
    o->len++;
}

static void emit_num(struct out *o, uint64_t v, unsigned base, int width, char pad, int neg)
{
    char tmp[24];
    int n = 0;
    do { unsigned d = (unsigned)(v % base); tmp[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10); v /= base; } while (v);
    if (neg) tmp[n++] = '-';
    while (width-- > n) emit(o, pad);
    while (n) emit(o, tmp[--n]);
}

int vsnprintf(char *buf, size_t n, const char *fmt, va_list ap)
{
    struct out o = { buf, n, 0 };
    for (; *fmt; fmt++) {
        if (*fmt != '%') { emit(&o, *fmt); continue; }
        char pad = ' ';
        int width = 0, lng = 0;
        fmt++;
        if (*fmt == '-') fmt++;
        if (*fmt == '0') { pad = '0'; fmt++; }
        while (*fmt >= '0' && *fmt <= '9') width = width * 10 + (*fmt++ - '0');
        if (*fmt == '.') { fmt++; while (*fmt >= '0' && *fmt <= '9') fmt++; }
        while (*fmt == 'l' || *fmt == 'z') { lng++; fmt++; }
        switch (*fmt) {
        case 's': { const char *s = va_arg(ap, const char *); if (!s) s = "(null)";
                    int len = (int)strlen(s); while (width-- > len) emit(&o, ' ');
                    while (*s) emit(&o, *s++); break; }
        case 'c': emit(&o, (char)va_arg(ap, int)); break;
        case 'd': case 'i': { int64_t v = lng ? va_arg(ap, long) : va_arg(ap, int);
                    emit_num(&o, v < 0 ? (uint64_t)-v : (uint64_t)v, 10, width, pad, v < 0); break; }
        case 'u': emit_num(&o, lng ? va_arg(ap, unsigned long) : va_arg(ap, unsigned), 10, width, pad, 0); break;
        case 'x': case 'X': emit_num(&o, lng ? va_arg(ap, unsigned long) : va_arg(ap, unsigned), 16, width, pad, 0); break;
        case 'p': emit(&o, '0'); emit(&o, 'x'); emit_num(&o, (uintptr_t)va_arg(ap, void *), 16, 0, ' ', 0); break;
        case 'e': case 'f': case 'g': { double d = va_arg(ap, double);   /* integer part only */
                    emit_num(&o, (uint64_t)(d < 0 ? -d : d), 10, 0, ' ', d < 0); break; }
        case '%': emit(&o, '%'); break;
        default:  emit(&o, '%'); if (*fmt) emit(&o, *fmt); break;
        }
        if (!*fmt) break;
    }
    if (n) buf[o.len < n ? o.len : n - 1] = 0;
    return (int)o.len;
}

int snprintf(char *buf, size_t n, const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    int r = vsnprintf(buf, n, fmt, ap);
    va_end(ap);
    return r;
}

int sprintf(char *buf, const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    int r = vsnprintf(buf, SIZE_MAX, fmt, ap);
    va_end(ap);
    return r;
}

int vfprintf(FILE *f, const char *fmt, va_list ap)
{
    (void)f;
    char buf[256];
    int r = vsnprintf(buf, sizeof buf, fmt, ap);
    kputs(buf);
    return r;
}

int fprintf(FILE *f, const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    int r = vfprintf(f, fmt, ap);
    va_end(ap);
    return r;
}

int printf(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    int r = vfprintf(stdout, fmt, ap);
    va_end(ap);
    return r;
}

int puts(const char *s) { kputs(s); kputs("\n"); return 0; }

int sscanf(const char *s, const char *fmt, ...)
{
    (void)s; (void)fmt;
    return 0;
}

void exit(int status)
{
    kprintf("exit(%d)\n", status);
    plat_halt();
}

void abort(void) { exit(134); }

void __assert_fail(const char *expr, const char *file, int line)
{
    kprintf("assertion failed: %s (%s:%d)\n", expr, file, line);
    abort();
}

/* Shell sort: used once at startup by Musashi's disassembler. */
void qsort(void *base, size_t n, size_t size, int (*cmp)(const void *, const void *))
{
    uint8_t *b = base, tmp[64];
    if (size > sizeof tmp) return;
    for (size_t gap = n / 2; gap; gap /= 2)
        for (size_t i = gap; i < n; i++) {
            memcpy(tmp, b + i * size, size);
            size_t j = i;
            for (; j >= gap && cmp(b + (j - gap) * size, tmp) > 0; j -= gap)
                memcpy(b + j * size, b + (j - gap) * size, size);
            memcpy(b + j * size, tmp, size);
        }
}

/* sin/cos for Musashi's 68040 FPU paths (unused by a 68EC020):
 * range-reduced Taylor series, good to about 1e-12. */
double sin(double x)
{
    const double pi = 3.14159265358979323846, two_pi = 2 * pi;
    x -= two_pi * __builtin_floor(x / two_pi + 0.5);    /* now in [-pi, pi] */
    double term = x, sum = x;
    for (int i = 1; i < 12; i++) {
        term *= -x * x / ((2 * i) * (2 * i + 1));
        sum += term;
    }
    return sum;
}

double cos(double x) { return sin(x + 1.57079632679489661923); }
