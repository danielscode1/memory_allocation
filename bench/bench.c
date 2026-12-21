/*
 * Benchmarks: run the same workloads against each allocator.
 *
 *   ./build/benchmark                   # all allocators
 *   ./build/benchmark simple segfit     # just these
 *   ./build/benchmark --csv > out.csv   # CSV for plotting
 *
 * Part 1, speed: each workload runs in a large buffer (SPEED_BUF).
 *   ops      number of malloc + free calls
 *   Mops/s   ops per second, fastest of REPS runs (higher is better)
 *
 * Part 2, memory efficiency: each experiment fills a small buffer (FILL_BUF)
 * until malloc returns NULL.
 *   util     bytes the program had allocated when malloc first failed,
 *            divided by the buffer size. Lost to headers/footers, alignment
 *            padding and fragmentation (higher is better, max 100%).
 *   libc is skipped here, since it ignores the buffer.
 *
 * To add a workload or experiment: write a function taking ctx_t*, use
 * b_malloc / b_free, and add it to the table below it.
 */
#include "registry.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SEED      12345
#define REPS      3                     /* speed runs; the fastest is reported */
#define SPEED_BUF ((size_t)256 << 20)   /* 256 MiB */
#define FILL_BUF  ((size_t)1 << 20)     /* 1 MiB */

typedef struct {
    const allocator_ops_t *a;
    mem_t mem;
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

/* malloc that may fail (returns NULL), used by the fill experiments. */
static void *b_try_malloc(ctx_t *c, size_t n)
{
    char *p = c->a->malloc(c->mem, n);
    c->ops++;
    if (!p)
        return NULL;
    p[0] = 1; /* touch the memory, like a real program would */
    c->live += n;
    if (c->live > c->peak_live)
        c->peak_live = c->live;
    return p;
}

/* malloc that must succeed, used by the speed workloads. */
static void *b_malloc(ctx_t *c, size_t n)
{
    void *p = b_try_malloc(c, n);
    if (!p) {
        fprintf(stderr, "%s: malloc(%zu) failed (out of buffer?)\n", c->a->name, n);
        exit(1);
    }
    return p;
}

static void b_free(ctx_t *c, void *p, size_t n)
{
    c->a->free(c->mem, p);
    c->ops++;
    c->live -= n;
}

/* ---- part 1: speed workloads -------------------------------------------- */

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

/* Alternate small/large blocks, free the large ones, then ask for medium
 * ones that fit into the holes. Speed of searching a fragmented heap. */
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

/* ---- part 2: memory-efficiency experiments ------------------------------ */

enum { MAX_BLOCKS = FILL_BUF / 16 };
static void *fp[MAX_BLOCKS];
static size_t fsz[MAX_BLOCKS];

/* Allocate sizes from next_size() until malloc fails; returns block count. */
static size_t fill(ctx_t *c, size_t start, size_t (*next_size)(void))
{
    size_t n = start;
    while (n < MAX_BLOCKS) {
        fsz[n] = next_size();
        if (!(fp[n] = b_try_malloc(c, fsz[n])))
            break;
        n++;
    }
    return n;
}

static size_t size_16(void) { return 16; }
static size_t size_256(void) { return 256; }
static size_t size_random(void) { return rand_range(8, 1024); }

static void ex_fill_16(ctx_t *c) { fill(c, 0, size_16); }
static void ex_fill_256(ctx_t *c) { fill(c, 0, size_256); }
static void ex_fill_random(ctx_t *c) { fill(c, 0, size_random); }

/* Fill with random sizes, free a random half, fill again. The holes left
 * behind are the fragmentation the allocator has to cope with. */
static void ex_fill_after_free(ctx_t *c)
{
    size_t n = fill(c, 0, size_random);
    size_t kept = 0;
    for (size_t i = 0; i < n; i++) {
        if (rng() % 2) {
            b_free(c, fp[i], fsz[i]);
        } else {
            fp[kept] = fp[i];
            fsz[kept] = fsz[i];
            kept++;
        }
    }
    fill(c, kept, size_random);
}

/* ---- driver ------------------------------------------------------------- */

typedef struct {
    const char *name;
    void (*fn)(ctx_t *);
} workload_t;

static const workload_t speed_workloads[] = {
    { "fixed_small",   wl_fixed_small },
    { "random_mixed",  wl_random_mixed },
    { "fragmentation", wl_fragmentation },
};

static const workload_t fill_experiments[] = {
    { "fill_16",         ex_fill_16 },
    { "fill_256",        ex_fill_256 },
    { "fill_random",     ex_fill_random },
    { "fill_after_free", ex_fill_after_free },
};

static int csv;
static void *speed_buf, *fill_buf;

static void run_speed(const allocator_ops_t *a, const workload_t *w)
{
    ctx_t c;
    double secs = 0;
    for (int rep = 0; rep < REPS; rep++) {
        c = (ctx_t){ .a = a, .mem = { speed_buf, SPEED_BUF } };
        if (a->init(c.mem) != 0) {
            fprintf(stderr, "%s: init failed\n", a->name);
            exit(1);
        }
        rng_state = SEED;
        double t0 = now_sec();
        w->fn(&c);
        double t = now_sec() - t0;
        if (rep == 0 || t < secs)
            secs = t;
    }
    if (csv)
        printf("speed,%s,%s,%zu,%.6f,\n", a->name, w->name, c.ops, secs);
    else
        printf("%-8s %-16s %9zu %9.2f %8.1f\n", a->name, w->name, c.ops,
               secs * 1e3, c.ops / secs / 1e6);
}

static void run_fill(const allocator_ops_t *a, const workload_t *w)
{
    ctx_t c = { .a = a, .mem = { fill_buf, FILL_BUF } };
    if (a->init(c.mem) != 0) {
        fprintf(stderr, "%s: init failed\n", a->name);
        exit(1);
    }
    rng_state = SEED;
    w->fn(&c);
    double util = (double)c.live / FILL_BUF;
    if (csv)
        printf("memory,%s,%s,%zu,,%.4f\n", a->name, w->name, c.ops, util);
    else
        printf("%-8s %-16s %12zu %6.1f%%\n", a->name, w->name, c.live / 1024,
               100.0 * util);
}

int main(int argc, char **argv)
{
    const allocator_ops_t *selected[16];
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

    /* malloc returns 16-byte aligned memory; touch it all once so page
     * faults don't end up in the timings. */
    speed_buf = malloc(SPEED_BUF);
    fill_buf = malloc(FILL_BUF);
    if (!speed_buf || !fill_buf) {
        fprintf(stderr, "could not allocate benchmark buffers\n");
        return 1;
    }
    memset(speed_buf, 0, SPEED_BUF);

    if (csv)
        printf("kind,allocator,workload,ops,seconds,util\n");
    else
        printf("SPEED (buffer %zu MiB)\n%-8s %-16s %9s %9s %8s\n", SPEED_BUF >> 20,
               "alloc", "workload", "ops", "time ms", "Mops/s");
    for (size_t w = 0; w < sizeof speed_workloads / sizeof speed_workloads[0]; w++)
        for (size_t i = 0; i < n; i++)
            run_speed(selected[i], &speed_workloads[w]);

    if (!csv)
        printf("\nMEMORY EFFICIENCY (buffer %zu KiB, filled until malloc fails)\n"
               "%-8s %-16s %12s %7s\n", FILL_BUF >> 10,
               "alloc", "experiment", "live KB", "util");
    for (size_t w = 0; w < sizeof fill_experiments / sizeof fill_experiments[0]; w++)
        for (size_t i = 0; i < n; i++)
            if (selected[i]->bounded)
                run_fill(selected[i], &fill_experiments[w]);

    free(speed_buf);
    free(fill_buf);
    return 0;
}
