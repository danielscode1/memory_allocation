/*
 * workloads.c - generators for the benchmark workloads.
 *
 *   fixed_small   10,000 blocks of 32 B allocated, then freed in the same order, 10 rounds.
 *   random_mixed  1,000 slots, 200,000 steps: pick a random slot, free it if it is
 *                 used, otherwise allocate 8-1024 B (1 % of requests: 4-64 KiB).
 *                 Same as random_mixed in the old bench/bench.c.
 *   frag_fit      20,000 blocks alternating 16 B / 512 B; free all 512 B blocks
 *                 (the holes cannot merge: a 16 B block sits between each pair);
 *                 then 10,000 requests of 256 B, which fit into the holes.
 *   frag_nofit    same, but 10,000 requests of 600 B, which fit into NO hole:
 *                 pure external fragmentation.
 *   size_S        like fixed_small with 2,000 blocks of S bytes, 50 rounds,
 *                 S = 16 B ... 64 KiB.
 *
 * The sizes were chosen so that one run of `simple` (whose malloc and free walk
 * the list of all allocated blocks) stays in the 0.1-3 s range.
 */
#include "bench.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SEED 12345

/* ---- building a trace -------------------------------------------------- */

static void push(trace_t *t, int is_alloc, size_t id, size_t size)
{
    if (t->n_ops == t->cap) {
        t->cap = t->cap ? 2 * t->cap : 1 << 16;
        t->ops = realloc(t->ops, t->cap * sizeof *t->ops);
        if (!t->ops) { perror("realloc"); exit(1); }
    }
    t->ops[t->n_ops++] = (op_t){ (uint8_t)is_alloc, (uint32_t)id, (uint32_t)size };
    if (id > t->max_id) t->max_id = (uint32_t)id;
    t->n_allocs += is_alloc;
}
#define ALLOC(id, size) push(t, 1, (id), (size))
#define FREE(id)        push(t, 0, (id), 0)

/* xorshift64: our own RNG, so the sequence is identical on every machine. */
static uint64_t rng_state;
static uint64_t rng(void)
{
    uint64_t x = rng_state;
    x ^= x << 13; x ^= x >> 7; x ^= x << 17;
    return rng_state = x;
}
static size_t rand_range(size_t lo, size_t hi) { return lo + rng() % (hi - lo + 1); }

/* ---- generators -------------------------------------------------------- */

/* params: size, number of blocks, rounds */
static void gen_fixed(trace_t *t, const size_t *p)
{
    size_t size = p[0], n = p[1], rounds = p[2];
    for (size_t r = 0; r < rounds; r++) {
        for (size_t i = 0; i < n; i++) ALLOC(i, size);
        for (size_t i = 0; i < n; i++) FREE(i);
    }
}

/* params: slots, steps */
static void gen_random_mixed(trace_t *t, const size_t *p)
{
    size_t slots = p[0], steps = p[1];
    uint8_t *used = calloc(slots, 1);
    for (size_t s = 0; s < steps; s++) {
        size_t k = rng() % slots;
        if (used[k]) {
            FREE(k);
            used[k] = 0;
        } else {
            size_t size = (rng() % 100 == 0) ? rand_range(4096, 65536) : rand_range(8, 1024);
            ALLOC(k, size);
            used[k] = 1;
        }
    }
    for (size_t k = 0; k < slots; k++)          /* end with an empty heap */
        if (used[k]) FREE(k);
    free(used);
}

/* params: number of blocks, size of the requests made after the holes appear */
static void gen_frag(trace_t *t, const size_t *p)
{
    size_t n = p[0], later = p[1];
    for (size_t i = 0; i < n; i++) ALLOC(i, i % 2 ? 512 : 16);   /* 16 | 512 | 16 | 512 ... */
    for (size_t i = 1; i < n; i += 2) FREE(i);                   /* free the 512 B blocks   */
    for (size_t i = 1; i < n; i += 2) ALLOC(i, later);           /* 256 B fit, 600 B do not */
    for (size_t i = 0; i < n; i++) FREE(i);
}

/* ---- the list of workloads -------------------------------------------- */

const workload_t workloads[] = {
    /* name            group   generator          params                 */
    { "fixed_small",  "main", gen_fixed,         { 32, 10000, 10 } },
    { "random_mixed", "main", gen_random_mixed,  { 1000, 200000 } },
    { "frag_fit",     "main", gen_frag,          { 20000, 256 } },
    { "frag_nofit",   "main", gen_frag,          { 20000, 600 } },
    { "size_16",      "size", gen_fixed,         { 16,    2000, 50 } },
    { "size_64",      "size", gen_fixed,         { 64,    2000, 50 } },
    { "size_256",     "size", gen_fixed,         { 256,   2000, 50 } },
    { "size_1024",    "size", gen_fixed,         { 1024,  2000, 50 } },
    { "size_4096",    "size", gen_fixed,         { 4096,  2000, 50 } },
    { "size_16384",   "size", gen_fixed,         { 16384, 2000, 50 } },
    { "size_65536",   "size", gen_fixed,         { 65536, 2000, 50 } },
};
const size_t n_workloads = sizeof workloads / sizeof workloads[0];

trace_t workload_build(const workload_t *w)
{
    trace_t t = { 0 };
    rng_state = SEED;
    w->generate(&t, w->params);
    return t;
}

void trace_free(trace_t *t)
{
    free(t->ops);
    *t = (trace_t){ 0 };
}

size_t trace_peak_requested(const trace_t *t)
{
    size_t *size = calloc(t->max_id + 1, sizeof *size);
    size_t live = 0, peak = 0;
    for (size_t i = 0; i < t->n_ops; i++) {
        const op_t *o = &t->ops[i];
        if (o->is_alloc) {
            size[o->id] = o->size;
            live += o->size;
            if (live > peak) peak = live;
        } else {
            live -= size[o->id];
        }
    }
    free(size);
    return peak;
}

int workload_selected(const workload_t *w, char **sel, int n_sel)
{
    if (n_sel == 0) return 1;
    for (int i = 0; i < n_sel; i++)
        if (!strcmp(sel[i], w->name) || !strcmp(sel[i], w->group)) return 1;
    return 0;
}
