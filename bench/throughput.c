/*
 * throughput.c - metric 1: time to run a whole workload.
 *
 * Each workload: one untimed warm-up run per allocator, then `reps` timed runs
 * in rotating order (each allocator goes first in turn, so none is favoured by
 * running second). Runs longer than 2 s get 3 repetitions.
 *
 * What is timed: the replay of the trace (malloc + free calls through registry.c,
 * plus one byte written into each new block, as a real program would use it).
 * What is NOT timed: generating the trace, init, page faults (the buffer is
 * touched once before any measurement).
 */
#include "bench.h"

#include <stdlib.h>
#include <string.h>

#define LONG_RUN_SECONDS 2.0   /* runs longer than this get only LONG_RUN_REPS repetitions */
#define LONG_RUN_REPS    3

/* Replay the trace once. Returns the time in seconds, or -1 if a malloc failed. */
static double timed_replay(const allocator_ops_t *a, mem_t mem, const trace_t *t, void **ptrs)
{
    if (a->init(mem) != 0)
        return -1;

    const op_t *ops = t->ops;
    size_t n = t->n_ops;
    double start = now_seconds();
    for (size_t i = 0; i < n; i++) {
        if (ops[i].is_alloc) {
            char *p = a->malloc(mem, ops[i].size);
            if (!p)
                return -1;
            *(volatile char *)p = 1;   /* use the block; volatile: the compiler cannot drop it */
            ptrs[ops[i].id] = p;
        } else {
            a->free(mem, ptrs[ops[i].id]);
        }
    }
    return now_seconds() - start;
}

void run_throughput(char **workload_sel, int n_workload_sel,
                    const allocator_ops_t **allocs, char **labels, int n_allocs,
                    int reps, size_t buffer_mib, FILE *out)
{
    /* One big buffer for every run, written once so its pages are already
     * mapped: page faults would otherwise land inside the timings. */
    size_t buffer_size = buffer_mib << 20;
    char *buffer = alloc_aligned(buffer_size);
    memset(buffer, 0, buffer_size);
    mem_t mem = { buffer, buffer_size };

    fprintf(out, "workload,group,allocator,rep,ops,seconds,ns_per_op\n");

    for (size_t wi = 0; wi < n_workloads; wi++) {
        const workload_t *w = &workloads[wi];
        if (!workload_selected(w, workload_sel, n_workload_sel))
            continue;

        trace_t t = workload_build(w);
        void **ptrs = calloc(t.max_id + 1, sizeof *ptrs);

        /* warm-up: one untimed run per allocator */
        double slowest = 0;
        for (int i = 0; i < n_allocs; i++) {
            double s = timed_replay(allocs[i], mem, &t, ptrs);
            if (s < 0)
                die("%s / %s: malloc returned NULL (buffer of %zu MiB too small?)", w->name, labels[i], buffer_mib);
            if (s > slowest) slowest = s;
        }
        int n_reps = (slowest > LONG_RUN_SECONDS && reps > LONG_RUN_REPS) ? LONG_RUN_REPS : reps;

        /* timed runs, rotating order: rep 0 = A B, rep 1 = B A, ... */
        for (int r = 0; r < n_reps; r++) {
            for (int j = 0; j < n_allocs; j++) {
                int i = (j + r) % n_allocs;
                double s = timed_replay(allocs[i], mem, &t, ptrs);
                fprintf(out, "%s,%s,%s,%d,%zu,%.6f,%.3f\n",
                        w->name, w->group, labels[i], r, t.n_ops, s, s * 1e9 / (double)t.n_ops);
                fflush(out);
            }
        }
        fprintf(stderr, "  throughput  %-13s %d runs per allocator\n", w->name, n_reps);

        free(ptrs);
        trace_free(&t);
    }
    free(buffer);
}
