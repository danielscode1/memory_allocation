/*
 * memory.c - metric 2: memory utilization U = max P / H_min.
 *
 *   P(t)   requested memory: sum of the sizes asked for by the live blocks
 *   max P  its peak (a property of the workload, the same for both allocators)
 *   H_min  the SMALLEST buffer in which the whole workload runs without a single
 *          malloc returning NULL, found by binary search
 *   U      max P / H_min, between 0 and 1 (1 = no memory wasted at all)
 *
 * Then, in a buffer of exactly H_min bytes, a traced run records at every
 * operation P(t), R(t) (bytes reserved by the live blocks, headers included)
 * and E(t) (end of the highest live block = how high the heap goes), and splits
 * H_min at its peak:
 *
 *   H_min = P
 *         + R - P      headers (8 bytes of metadata per block)
 *                      + internal fragmentation (leftover inside a block: segfit
 *                        keeps up to 19 extra bytes when a free block is not split)
 *         + E - R      external fragmentation (holes between blocks)
 *         + H_min - E  unused tail (end marker, a few bytes)
 */
#include "bench.h"

#include <stdlib.h>
#include <string.h>

#define HEADER         8u      /* both allocators put an 8-byte header before the payload */
#define TIMELINE_POINTS 2000
#define MAX_BUFFER     ((size_t)UINT32_MAX)   /* the allocators use 32-bit offsets */

/* ---- reserved size of a block, read from its header ---------------------
 *
 * Header layouts (from the comments in src/simple_alloc.c, src/segfit_alloc.c and
 * src/segfit_top_alloc.c). All put an 8-byte header right before the payload:
 *   simple:  { next offset (u32), size (u32) }  size = bytes REQUESTED;
 *                                               the block takes size + 8 bytes
 *   segfit:  { size (u32), flags (u32) }        size = WHOLE block (header and
 *                                               any unsplit leftover included)
 *   segfit_top: same layout as segfit
 * block_size_ok() is checked on every malloc: if a layout changes, the benchmark
 * stops instead of reporting wrong numbers.
 */
static uint32_t read_u32(const void *p)
{
    uint32_t v;
    memcpy(&v, p, sizeof v);      /* headers may be unaligned: no pointer cast */
    return v;
}

static size_t block_size(const char *allocator, const void *p)
{
    if (!strcmp(allocator, "simple")) return read_u32((const char *)p - 4) + HEADER;
    return read_u32((const char *)p - HEADER);                      /* segfit, segfit_top */
}

static int block_size_known(const char *allocator)
{
    return !strcmp(allocator, "simple") || !strcmp(allocator, "segfit")
        || !strcmp(allocator, "segfit_top");
}

static int block_size_ok(const char *allocator, size_t requested, size_t reserved)
{
    if (!strcmp(allocator, "simple"))
        return reserved == requested + HEADER;                  /* exact, no rounding */
    /* segfit, segfit_top: at least max(request + header, MIN_BLOCK = 20), plus a leftover
     * smaller than MIN_BLOCK when the free block was not split */
    size_t need = requested + HEADER < 20 ? 20 : requested + HEADER;
    return reserved >= need && reserved < need + 20;
}

/* ---- one buffer, reused and grown as needed ---------------------------- */

static char  *buffer;
static size_t buffer_cap;

static mem_t get_buffer(size_t size)
{
    if (size > buffer_cap) {
        free(buffer);
        buffer = alloc_aligned(size);
        buffer_cap = size;
    }
    return (mem_t){ buffer, size };
}

/* ---- step 1: find H_min ------------------------------------------------ */

/* Does the whole workload run in a buffer of `size` bytes without any NULL? */
static int workload_fits(const allocator_ops_t *a, const trace_t *t, size_t size, void **ptrs)
{
    mem_t mem = get_buffer(size);
    if (a->init(mem) != 0)
        return 0;
    for (size_t i = 0; i < t->n_ops; i++) {
        const op_t *o = &t->ops[i];
        if (o->is_alloc) {
            if (!(ptrs[o->id] = a->malloc(mem, o->size)))
                return 0;
        } else {
            a->free(mem, ptrs[o->id]);
        }
    }
    return 1;
}

/*
 * Smallest buffer size that works. `fail` is a size known to fail (the peak of
 * requested memory: there is no room left for headers), `ok` one known to work.
 * First double `ok` until it works, then bisect down to `resolution` bytes.
 */
static size_t find_min_heap(const allocator_ops_t *a, const trace_t *t, size_t peak,
                            void **ptrs, size_t *resolution)
{
    size_t fail = peak;
    size_t ok = peak < 4096 ? 8192 : 2 * peak;
    while (!workload_fits(a, t, ok, ptrs)) {
        fail = ok;
        if (ok > MAX_BUFFER / 2)
            die("%s does not fit in 4 GiB", a->name);
        ok *= 2;
    }
    *resolution = ok >> 14 > 16 ? ok >> 14 : 16;     /* about 0.006 % of H_min */
    while (ok - fail > *resolution) {
        size_t mid = fail + (ok - fail) / 2;
        if (workload_fits(a, t, mid, ptrs)) ok = mid; else fail = mid;
    }
    return ok;
}

/* ---- step 2: traced run in a buffer of H_min bytes ---------------------- */

/*
 * E(t) = end of the highest live block. Kept with a max-heap of block ends;
 * a freed block is not removed at once: its entry is skipped when it reaches
 * the top ("lazy deletion"), recognized by an out-of-date generation number.
 */
typedef struct { size_t end; uint32_t id, gen; } top_entry_t;
static top_entry_t *top;
static size_t       top_n;

static void top_push(top_entry_t x)
{
    size_t i = top_n++;
    while (i > 0 && top[(i - 1) / 2].end < x.end) {
        top[i] = top[(i - 1) / 2];
        i = (i - 1) / 2;
    }
    top[i] = x;
}

static void top_pop(void)
{
    top_entry_t x = top[--top_n];
    size_t i = 0;
    for (;;) {
        size_t c = 2 * i + 1;
        if (c >= top_n) break;
        if (c + 1 < top_n && top[c + 1].end > top[c].end) c++;
        if (top[c].end <= x.end) break;
        top[i] = top[c];
        i = c;
    }
    if (top_n) top[i] = x;
}

typedef struct {
    size_t peak_op, requested, reserved, heap_top, live_blocks;
} snapshot_t;

/* Replays the workload in H_min bytes, checks every block size, writes the
 * timeline, and returns the snapshot used for the breakdown (see below). */
static snapshot_t traced_run(const allocator_ops_t *a, const trace_t *t, size_t min_heap,
                             size_t resolution, void **ptrs, FILE *timeline)
{
    mem_t mem = get_buffer(min_heap);
    a->init(mem);

    size_t n = t->n_ops;
    uint32_t *gen      = calloc(t->max_id + 1, sizeof *gen);
    size_t   *req_size = calloc(t->max_id + 1, sizeof *req_size);
    size_t   *res_size = calloc(t->max_id + 1, sizeof *res_size);
    snapshot_t *at     = malloc(n * sizeof *at);       /* the state after each operation */
    top = malloc(t->n_allocs * sizeof *top);
    top_n = 0;

    size_t requested = 0, reserved = 0, live = 0, highest = 0;
    for (size_t i = 0; i < n; i++) {
        const op_t *o = &t->ops[i];
        if (o->is_alloc) {
            char *p = a->malloc(mem, o->size);
            if (!p)
                die("%s: unexpected NULL in a buffer of H_min bytes", a->name);
            size_t r = block_size(a->name, p);
            if (!block_size_ok(a->name, o->size, r))
                die("%s: read a block size of %zu for a request of %u bytes. The header "
                    "layout changed: update block_size() in bench/memory.c", a->name, r, o->size);
            ptrs[o->id] = p;
            req_size[o->id] = o->size;
            res_size[o->id] = r;
            gen[o->id]++;
            requested += o->size;
            reserved += r;
            live++;
            top_push((top_entry_t){ (size_t)(p - buffer) - HEADER + r, o->id, gen[o->id] });
        } else {
            a->free(mem, ptrs[o->id]);
            requested -= req_size[o->id];
            reserved -= res_size[o->id];
            live--;
            gen[o->id]++;                               /* its heap entry is now out of date */
        }
        while (top_n && top[0].gen != gen[top[0].id])
            top_pop();
        size_t heap_top = top_n ? top[0].end : 0;
        if (heap_top > highest) highest = heap_top;
        at[i] = (snapshot_t){ i, requested, reserved, heap_top, live };
    }

    /* Timeline, about TIMELINE_POINTS points. */
    if (timeline) {
        size_t every = n / TIMELINE_POINTS ? n / TIMELINE_POINTS : 1;
        fprintf(timeline, "op,requested,reserved,heap_top,min_heap\n");
        for (size_t i = 0; i < n; i++)
            if (i % every == 0 || i + 1 == n)
                fprintf(timeline, "%zu,%zu,%zu,%zu,%zu\n",
                        i, at[i].requested, at[i].reserved, at[i].heap_top, min_heap);
    }

    /* Moment of the breakdown: the heap is at its highest (within the search
     * resolution); among those moments, the one with the most requested memory.
     * Without the second rule, a moment where the heap is a few bytes higher but
     * almost everything is freed could be picked, and the breakdown would say
     * nothing useful. */
    snapshot_t best = { 0 };
    int found = 0;
    for (size_t i = 0; i < n; i++)
        if (at[i].heap_top + resolution >= highest && (!found || at[i].requested > best.requested)) {
            best = at[i];
            found = 1;
        }

    free(gen); free(req_size); free(res_size); free(at); free(top);
    return best;
}

/* ---- driver ------------------------------------------------------------ */

void run_memory(char **workload_sel, int n_workload_sel,
                const allocator_ops_t **allocs, int n_allocs,
                const char *timeline_dir, FILE *out)
{
    fprintf(out, "workload,group,allocator,ops,peak_requested,min_heap,resolution,utilization,"
                 "peak_op,requested_at_peak,internal_frag_at_peak,external_frag_at_peak,"
                 "unused_tail,live_blocks_at_peak,monotone\n");

    for (size_t wi = 0; wi < n_workloads; wi++) {
        const workload_t *w = &workloads[wi];
        if (!workload_selected(w, workload_sel, n_workload_sel))
            continue;

        trace_t t = workload_build(w);
        size_t peak = trace_peak_requested(&t);
        void **ptrs = calloc(t.max_id + 1, sizeof *ptrs);

        for (int ai = 0; ai < n_allocs; ai++) {
            const allocator_ops_t *a = allocs[ai];
            if (!block_size_known(a->name)) {
                fprintf(stderr, "  memory: skipping %s (no block size reader)\n", a->name);
                continue;
            }

            size_t resolution;
            size_t min_heap = find_min_heap(a, &t, peak, ptrs, &resolution);
            /* Sanity check: a bit more memory must also work. If not, the search
             * assumption (more memory never hurts) does not hold here. */
            int monotone = workload_fits(a, &t, min_heap + resolution, ptrs)
                        && workload_fits(a, &t, min_heap + min_heap / 2, ptrs);

            FILE *timeline = NULL;
            if (timeline_dir && !strcmp(w->group, "main")) {
                char path[512];
                snprintf(path, sizeof path, "%s/timeline_%s_%s.csv", timeline_dir, w->name, a->name);
                timeline = fopen(path, "w");
            }
            snapshot_t s = traced_run(a, &t, min_heap, resolution, ptrs, timeline);
            if (timeline) fclose(timeline);

            fprintf(out, "%s,%s,%s,%zu,%zu,%zu,%zu,%.4f,%zu,%zu,%zu,%zu,%zu,%zu,%s\n",
                    w->name, w->group, a->name, t.n_ops, peak, min_heap, resolution,
                    (double)peak / (double)min_heap, s.peak_op, s.requested,
                    s.reserved - s.requested, s.heap_top - s.reserved, min_heap - s.heap_top,
                    s.live_blocks, monotone ? "yes" : "NO");
            fflush(out);
            fprintf(stderr, "  memory      %-13s %-10s H_min = %10zu B   U = %.3f%s\n",
                    w->name, a->name, min_heap, (double)peak / (double)min_heap,
                    monotone ? "" : "   (WARNING: not monotone)");
        }
        free(ptrs);
        trace_free(&t);
    }
    free(buffer);
    buffer = NULL;
    buffer_cap = 0;
}
