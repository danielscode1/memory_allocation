/*
 * main.c - command line of the benchmark.
 *
 *   ./build/benchmark list
 *   ./build/benchmark throughput [-w WORKLOADS] [-a ALLOCATORS] [-r REPS] [-B MIB]  > runs.csv
 *   ./build/benchmark memory     [-w WORKLOADS] [-a ALLOCATORS] [-T TIMELINE_DIR]  > memory.csv
 *
 *   -w  comma-separated workload names or groups ("main", "size"); default: all
 *   -a  comma-separated allocators; default: simple,segfit,segfit_top
 *       the same allocator twice (-a segfit,segfit) is the A/A check
 *   -r  timed repetitions per allocator (default 10)
 *   -B  size of the throughput buffer in MiB (default 512)
 *   -T  directory for the memory-over-time CSV files
 *
 * Results go to stdout (CSV), progress to stderr. bench/run.sh calls all of this.
 */
#include "bench.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_ITEMS 32

/* ---- helpers shared with the other files (declared in bench.h) ---------- */

double now_seconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

void *alloc_aligned(size_t size)
{
    void *p = NULL;
    if (posix_memalign(&p, 64, size ? size : 64) != 0)
        die("out of memory (%zu bytes)", size);
    return p;
}

void die(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "error: ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    va_end(ap);
    exit(1);
}

/* ---- command line --------------------------------------------------------- */

/* "a,b,c" -> {"a", "b", "c"}; modifies s. */
static int split_list(char *s, char **out)
{
    int n = 0;
    for (char *tok = strtok(s, ","); tok && n < MAX_ITEMS; tok = strtok(NULL, ","))
        out[n++] = tok;
    return n;
}

static void usage(const char *prog)
{
    fprintf(stderr, "usage: %s list | throughput [-w ...] [-a ...] [-r N] [-B MiB] "
                    "| memory [-w ...] [-a ...] [-T dir]\n", prog);
    exit(2);
}

static void list_workloads(void)
{
    printf("workload,group,ops,allocs,peak_requested\n");
    for (size_t i = 0; i < n_workloads; i++) {
        trace_t t = workload_build(&workloads[i]);
        printf("%s,%s,%zu,%zu,%zu\n", workloads[i].name, workloads[i].group,
               t.n_ops, t.n_allocs, trace_peak_requested(&t));
        trace_free(&t);
    }
}

int main(int argc, char **argv)
{
    if (argc < 2) usage(argv[0]);
    const char *mode = argv[1];

    char *workload_sel[MAX_ITEMS], *alloc_names[MAX_ITEMS];
    int n_workload_sel = 0, n_allocs = 0, reps = 10;
    size_t buffer_mib = 512;
    const char *timeline_dir = NULL;
    static char default_allocs[] = "simple,segfit,segfit_top";

    for (int i = 2; i < argc; i += 2) {
        if (i + 1 >= argc) usage(argv[0]);
        if      (!strcmp(argv[i], "-w")) n_workload_sel = split_list(argv[i + 1], workload_sel);
        else if (!strcmp(argv[i], "-a")) n_allocs = split_list(argv[i + 1], alloc_names);
        else if (!strcmp(argv[i], "-r")) reps = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "-B")) buffer_mib = strtoul(argv[i + 1], NULL, 10);
        else if (!strcmp(argv[i], "-T")) timeline_dir = argv[i + 1];
        else usage(argv[0]);
    }
    if (n_allocs == 0) n_allocs = split_list(default_allocs, alloc_names);

    /* Look up the allocators. If one is given twice (A/A check), label the
     * copies name#1, name#2 so the two series can be told apart. */
    const allocator_ops_t *allocs[MAX_ITEMS];
    char *labels[MAX_ITEMS];
    for (int i = 0; i < n_allocs; i++) {
        if (!(allocs[i] = allocator_find(alloc_names[i])))
            die("unknown allocator: %s", alloc_names[i]);
        int copies = 0, index = 0;
        for (int j = 0; j < n_allocs; j++)
            if (!strcmp(alloc_names[j], alloc_names[i])) {
                copies++;
                if (j <= i) index++;
            }
        labels[i] = malloc(64);
        if (copies > 1) snprintf(labels[i], 64, "%s#%d", alloc_names[i], index);
        else            snprintf(labels[i], 64, "%s", alloc_names[i]);
    }

    if (!strcmp(mode, "list"))
        list_workloads();
    else if (!strcmp(mode, "throughput"))
        run_throughput(workload_sel, n_workload_sel, allocs, labels, n_allocs, reps, buffer_mib, stdout);
    else if (!strcmp(mode, "memory"))
        run_memory(workload_sel, n_workload_sel, allocs, n_allocs, timeline_dir, stdout);
    else
        usage(argv[0]);
    return 0;
}
