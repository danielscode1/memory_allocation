/*
 * segfit_alloc.c - Part 2: segregated-fit allocator
 * Owner: TODO
 *
 * Suggested design: segregated explicit free lists
 *   - Size classes, e.g. powers of two: 16, 32, 64, ..., 4096, and one class
 *     for everything larger. Keep an array of free-list heads, one per class.
 *   - A free block stores next/prev pointers in its payload (explicit list);
 *     header + footer boundary tags as in the simple allocator.
 *   - malloc: work out the class for the request, take the first block that
 *     fits from that list, and move to bigger classes if it is empty. Split the
 *     block and put the remainder on the list for its own size.
 *     Grow the heap with mem_sbrk() if nothing fits.
 *   - free: coalesce with free neighbours (unlink them from their lists),
 *     then insert the merged block into the list for its size.
 *   - Things you could compare in the talk: LIFO vs address-ordered insertion,
 *     first fit vs best fit within a class, how many classes to use.
 *
 * ---------------------------------------------------------------------------
 * PLACEHOLDER: the code below is a bump allocator, so the tests and benchmarks
 * work from day one. It never reuses memory (free does nothing), so
 * test "reuse" fails until you replace it.
 * ---------------------------------------------------------------------------
 */
#include "allocator.h"
#include "common.h"
#include "memlib.h"

#include <string.h>

static mem_region_t heap;

/* Placeholder header: the payload size, padded to ALIGNMENT bytes. */
#define HDR_SIZE ALIGNMENT

static int segfit_init(void)
{
    return mem_init(&heap, HEAP_MAX);
}

static void segfit_destroy(void)
{
    mem_deinit(&heap);
}

static void *segfit_malloc(size_t size)
{
    if (size == 0 || size > HEAP_MAX)
        return NULL;
    char *p = mem_sbrk(&heap, HDR_SIZE + ALIGN_UP(size));
    if (!p)
        return NULL;
    *(size_t *)p = size;
    return p + HDR_SIZE;
}

static void segfit_free(void *ptr)
{
    (void)ptr; /* TODO */
}

static void *segfit_realloc(void *ptr, size_t size)
{
    if (!ptr)
        return segfit_malloc(size);
    if (size == 0) {
        segfit_free(ptr);
        return NULL;
    }
    size_t old = *(size_t *)((char *)ptr - HDR_SIZE);
    void *n = segfit_malloc(size);
    if (!n)
        return NULL;
    memcpy(n, ptr, old < size ? old : size);
    segfit_free(ptr);
    return n;
}

static size_t segfit_heap_size(void)
{
    return mem_heapsize(&heap);
}

const allocator_t segfit_allocator = {
    .name      = "segfit",
    .init      = segfit_init,
    .destroy   = segfit_destroy,
    .malloc    = segfit_malloc,
    .free      = segfit_free,
    .realloc   = segfit_realloc,
    .heap_size = segfit_heap_size,
};
