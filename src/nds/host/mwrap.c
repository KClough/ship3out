/* Host-only: log big allocations with their callers. */
#include <stdio.h>
#include <stdlib.h>
void *__real_malloc(size_t); void *__real_calloc(size_t, size_t); void __real_free(void *);
void *__wrap_malloc(size_t n)
{
    void *p = __real_malloc(n);
    if (n >= 32768) fprintf(stderr, "MALLOC %zu -> %p from %p\n", n, p, __builtin_return_address(0));
    return p;
}
void *__wrap_calloc(size_t a, size_t b)
{
    void *p = __real_calloc(a, b);
    if (a * b >= 32768) fprintf(stderr, "MALLOC %zu -> %p from %p (calloc)\n", a * b, p, __builtin_return_address(0));
    return p;
}
void __wrap_free(void *p) { if (p) fprintf(stderr, "FREE %p\n", p); __real_free(p); }
