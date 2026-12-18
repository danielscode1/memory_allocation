/*
 * Benchmarks: run the same workloads against each allocator and report
 * throughput and memory utilization.
 *
 *   ./build/benchmark                   # all allocators, table output
 *   ./build/benchmark simple segfit     # just these
 *   ./build/benchmark --csv > out.csv   # CSV for plotting
 *
 * Metrics
 *   ops        number of malloc + free + realloc calls
 *   Mops/s     ops per second (higher is better)
 *   peak live  most bytes the workload had allocated at one time
 *   heap       bytes the allocator took from its region (heap_size())
 *   util       peak live / heap: how well the allocator avoids
 *              fragmentation and overhead (higher is better, max 100%)
 *
 * To add a workload: write a function taking ctx_t*, use b_malloc / b_free /
 * b_realloc (so bytes are counted), and add it to workloads[].
 */
#include "allocator.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SEED 12345
#define REPS 3 /* each measurement is repeated; the fastest run is reported */

typedef struct {
    const allocator_t *a;
    size_t ops;
    size_t live;      /* bytes currently allocated by the workload */
    size_t peak_live; /* max of live */
} ctx_t;

/* ---- helpers ------------------------------------------------------------ */

static double now_sec(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

/* xorshift64: our own RNG so every allocator sees exactly the same sequence. */
static uint64_t rng_state;
static uint64_t rng(void)
{
    uint64_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return rng_state = x;
}
static size_t rand_range(size_t lo, size_t hi) { return lo + rng() % (hi - lo + 1); }

static void track(ctx_t *c, size_t add, size_t sub)
{
    c->live = c->live + add - sub;
    if (c->live > c->peak_live)
        c->peak_live = c->live;
}

static void *b_malloc(ctx_t *c, size_t n)
{
    char *p = c->a->malloc(n);
    if (!p) {
        fprintf(stderr, "%s: malloc(%zu) failed\n", c->a->name, n);
        exit(1);
    }
    p[0] = 1; /* touch the memory, like a real program would */
    c->ops++;
    track(c, n, 0);
    return p;
}

static void b_free(ctx_t *c, void *p, size_t n)
{
    c->a->free(p);
    c->ops++;
    track(c, 0, n);
}

static void *b_realloc(ctx_t *c, void *p, size_t old_n, size_t new_n)
{
    char *q = c->a->realloc(p, new_n);
    if (!q) {
        fprintf(stderr, "%s: realloc(%zu) failed\n", c->a->name, new_n);
        exit(1);
    }
    q[new_n - 1] = 1;
    c->ops++;
    track(c, new_n, old_n);
    return q;
}

/* ---- workloads ---------------------------------------------------------- */

/* Many small blocks of one size, allocated and freed in batches. */
static void wl_fixed_small(ctx_t *c)
{
    enum { N = 50000, ROUNDS = 10, SIZE = 32 };
    static void *p[N];
    for (int r = 0; r < ROUNDS; r++) {
        for (int i = 0; i < N; i++)
            p[i] = b_malloc(c, SIZE);
        for (int i = 0; i < N; i++)
            b_free(c, p[i], SIZE);
    }
}

/* Random sizes (mostly small, sometimes large), freed in random order. */
static void wl_random_mixed(ctx_t *c)
{
    enum { SLOTS = 1000, OPS = 200000 };
    static void *p[SLOTS];
    static size_t sz[SLOTS];
    memset(p, 0, sizeof p);
    for (int i = 0; i < OPS; i++) {
        size_t k = rng() % SLOTS;
        if (p[k]) {
            b_free(c, p[k], sz[k]);
            p[k] = NULL;
        } else {
            sz[k] = (rng() % 100 == 0) ? rand_range(4096, 65536) : rand_range(8, 1024);
            p[k] = b_malloc(c, sz[k]);
        }
    }
    for (int k = 0; k < SLOTS; k++)
        if (p[k])
            b_free(c, p[k], sz[k]);
}

/* Growing buffers (like a vector/string), interleaved so they get in each other's way. */
static void wl_realloc_grow(ctx_t *c)
{
    enum { BUFS = 100, MAX = 65536 };
    void *p[BUFS];
    size_t sz[BUFS];
    for (int i = 0; i < BUFS; i++) {
        sz[i] = 16;
        p[i] = b_malloc(c, sz[i]);
    }
    for (size_t s = 32; s <= MAX; s *= 2) {
        for (int i = 0; i < BUFS; i++) {
            p[i] = b_realloc(c, p[i], sz[i], s);
            sz[i] = s;
        }
    }
    for (int i = 0; i < BUFS; i++)
        b_free(c, p[i], sz[i]);
}

/* Alternate small/large blocks, free the large ones, then ask for medium
 * ones. A good allocator reuses (splits) the holes; a bad one grows the heap. */
static void wl_fragmentation(ctx_t *c)
{
    enum { N = 20000, SMALL = 16, LARGE = 512, MEDIUM = 256 };
    static void *p[N];
    for (int i = 0; i < N; i++)
        p[i] = b_malloc(c, i % 2 ? LARGE : SMALL);
    for (int i = 1; i < N; i += 2)
        b_free(c, p[i], LARGE);
    for (int i = 1; i < N; i += 2)
        p[i] = b_malloc(c, MEDIUM);
    for (int i = 0; i < N; i++)
        b_free(c, p[i], i % 2 ? MEDIUM : SMALL);
}

typedef struct {
    const char *name;
    void (*fn)(ctx_t *);
} workload_t;

static const workload_t workloads[] = {
    { "fixed_small",   wl_fixed_small },
    { "random_mixed",  wl_random_mixed },
    { "realloc_grow",  wl_realloc_grow },
    { "fragmentation", wl_fragmentation },
};

/* ---- driver ------------------------------------------------------------- */

static int csv;

static void run(const allocator_t *a, const workload_t *w)
{
    ctx_t c;
    double secs = 0;
    size_t heap = 0;
    for (int rep = 0; rep < REPS; rep++) {
        c = (ctx_t){ .a = a };
        if (a->init() != 0) {
            fprintf(stderr, "%s: init failed\n", a->name);
            exit(1);
        }
        rng_state = SEED;
        double t0 = now_sec();
        w->fn(&c);
        double t = now_sec() - t0;
        if (rep == 0 || t < secs)
            secs = t;
        heap = a->heap_size ? a->heap_size() : 0;
        a->destroy();
    }

    if (csv) {
        printf("%s,%s,%zu,%.6f,%zu,%zu\n", a->name, w->name, c.ops, secs,
               c.peak_live, heap);
        return;
    }
    printf("%-8s %-14s %9zu %9.2f %8.1f %12zu ", a->name, w->name, c.ops,
           secs * 1e3, c.ops / secs / 1e6, c.peak_live / 1024);
    if (heap)
        printf("%10zu %6.1f%%\n", heap / 1024, 100.0 * c.peak_live / heap);
    else
        printf("%10s %7s\n", "-", "-");
}

int main(int argc, char **argv)
{
    const allocator_t *selected[16];
    size_t n = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--csv") == 0) {
            csv = 1;
        } else if ((selected[n] = allocator_find(argv[i])) != NULL) {
            if (++n == sizeof selected / sizeof selected[0])
                break;
        } else {
            fprintf(stderr, "usage: %s [--csv] [allocator...]\n", argv[0]);
            return 2;
        }
    }
    if (n == 0)
        for (; n < num_allocators; n++)
            selected[n] = allocators[n];

    if (csv)
        printf("allocator,workload,ops,seconds,peak_live_bytes,heap_bytes\n");
    else
        printf("%-8s %-14s %9s %9s %8s %12s %10s %7s\n", "alloc", "workload",
               "ops", "time ms", "Mops/s", "peak live KB", "heap KB", "util");

    for (size_t w = 0; w < sizeof workloads / sizeof workloads[0]; w++)
        for (size_t i = 0; i < n; i++)
            run(selected[i], &workloads[w]);
    return 0;
}
