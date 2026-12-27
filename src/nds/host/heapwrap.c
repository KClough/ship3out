#include <stdint.h>
#include <stdio.h>
typedef struct heap_blk heap_blk;
extern heap_blk *ship_temp_heap, *ship_main_heap;
void *__real_ship_heap_alloc_rear(heap_blk *h, uint32_t n);
void *__real_ship_heap_alloc_front(heap_blk *h, uint32_t n);
void __real_ship_heap_free(heap_blk *h, uintptr_t b);
void __real_ship_heap_reset(void *base, void *second);
#define N 65536
static struct { uintptr_t p; uint32_t n; int h; } live[N];
static uint64_t cur[2], peak[2];
static int which(const void *h) { return h == (void *)ship_main_heap; }
static void add(void *p, uint32_t n, int h)
{ if (!p) return; for (int i = 0; i < N; i++) if (!live[i].p) { live[i].p = (uintptr_t)p; live[i].n = n; live[i].h = h; break; }
  cur[h] += n; if (cur[h] > peak[h]) peak[h] = cur[h]; }
void *__wrap_ship_heap_alloc_rear(heap_blk *h, uint32_t n) { void *p = __real_ship_heap_alloc_rear(h, n); add(p, n, which(h)); return p; }
void *__wrap_ship_heap_alloc_front(heap_blk *h, uint32_t n) { void *p = __real_ship_heap_alloc_front(h, n); add(p, n, which(h)); return p; }
void __wrap_ship_heap_free(heap_blk *h, uintptr_t b)
{ for (int i = 0; i < N; i++) if (live[i].p == b) { cur[live[i].h] -= live[i].n; live[i].p = 0; break; } __real_ship_heap_free(h, b); }
void __wrap_ship_heap_reset(void *base, void *second)
{ int h = which(base); if (!second) { for (int i = 0; i < N; i++) if (live[i].p && live[i].h == h) live[i].p = 0; cur[h] = 0; }
  __real_ship_heap_reset(base, second); }
void heapwrap_report(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d)
{ (void)a;(void)b;(void)c;(void)d; fprintf(stderr, "heap live peak: temp %lu KiB, main %lu KiB (now %lu / %lu)\n",
  (unsigned long)(peak[0] / 1024), (unsigned long)(peak[1] / 1024), (unsigned long)(cur[0]/1024), (unsigned long)(cur[1]/1024)); }
