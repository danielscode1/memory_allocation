/*
 * bench.h - shared declarations of the benchmark (see bench/README.md).
 *
 *   workloads.c   the request sequences, generated once and replayed identically
 *   throughput.c  metric 1: time to run a whole workload
 *   memory.c      metric 2: memory utilization U = max P / H_min
 *   main.c        command line
 */
#ifndef BENCH_H
#define BENCH_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "registry.h"

/* ---- workloads (workloads.c) ------------------------------------------- */

/* One operation: malloc(size) stored under `id`, or free of block `id`. */
typedef struct {
    uint8_t  is_alloc;
    uint32_t id;
    uint32_t size;
} op_t;

/* A workload turned into a list of operations ("trace"). */
typedef struct {
    op_t    *ops;
    size_t   n_ops, cap;
    size_t   n_allocs;
    uint32_t max_id;     /* ids go from 0 to max_id */
} trace_t;

typedef struct {
    const char *name;
    const char *group;   /* "main" = the 4 workloads, "size" = block-size sweep */
    void (*generate)(trace_t *t, const size_t *params);
    size_t params[3];
} workload_t;

extern const workload_t workloads[];
extern const size_t     n_workloads;

trace_t workload_build(const workload_t *w);         /* same trace every time */
void    trace_free(trace_t *t);
size_t  trace_peak_requested(const trace_t *t);      /* max P: depends only on the workload */
int     workload_selected(const workload_t *w, char **sel, int n_sel);  /* n_sel == 0: all */

/* ---- metrics ------------------------------------------------------------ */

/* Metric 1 (throughput.c). One CSV line per timed run:
 *   workload,group,allocator,rep,ops,seconds,ns_per_op
 * labels[i] is the name printed for allocs[i] (name#1, name#2 for the A/A check). */
void run_throughput(char **workload_sel, int n_workload_sel,
                    const allocator_ops_t **allocs, char **labels, int n_allocs,
                    int reps, size_t buffer_mib, FILE *out);

/* Metric 2 (memory.c). One CSV line per (workload, allocator), and if
 * timeline_dir is set, timeline_<workload>_<allocator>.csv for the "main" group. */
void run_memory(char **workload_sel, int n_workload_sel,
                const allocator_ops_t **allocs, int n_allocs,
                const char *timeline_dir, FILE *out);

/* ---- helpers (main.c) ---------------------------------------------------- */

double now_seconds(void);            /* monotonic clock */
void  *alloc_aligned(size_t size);   /* 64-byte aligned; exits on failure */
void   die(const char *fmt, ...);    /* print "error: ..." and exit(1) */

#endif
