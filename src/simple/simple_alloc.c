/*
 * simple_alloc.c - Part 1: simple allocator
 * Owner: TODO
 *
 * Suggested design: implicit free list (CS:APP, section 9.9)
 *   - Each block has a header (block size | allocated bit) and a footer with
 *     the same value (a "boundary tag"), so free() can find the previous block.
 *   - malloc: first-fit scan over all blocks; split the block if the leftover
 *     is big enough to be its own block; otherwise grow the heap with mem_sbrk().
 *   - free:   clear the allocated bit, then coalesce with free neighbours.
 *   - realloc: shrink in place, grow into a free next block, or malloc+copy+free.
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

static int simple_init(void)
{
    return mem_init(&heap, HEAP_MAX);
}

static void simple_destroy(void)
{
    mem_deinit(&heap);
}

static void *simple_malloc(size_t size)
{
    if (size == 0 || size > HEAP_MAX)
        return NULL;
    char *p = mem_sbrk(&heap, HDR_SIZE + ALIGN_UP(size));
    if (!p)
        return NULL;
    *(size_t *)p = size;
    return p + HDR_SIZE;
}

static void simple_free(void *ptr)
{
    (void)ptr; /* TODO */
}

static void *simple_realloc(void *ptr, size_t size)
{
    if (!ptr)
        return simple_malloc(size);
    if (size == 0) {
        simple_free(ptr);
        return NULL;
    }
    size_t old = *(size_t *)((char *)ptr - HDR_SIZE);
    void *n = simple_malloc(size);
    if (!n)
        return NULL;
    memcpy(n, ptr, old < size ? old : size);
    simple_free(ptr);
    return n;
}

static size_t simple_heap_size(void)
{
    return mem_heapsize(&heap);
}

const allocator_t simple_allocator = {
    .name      = "simple",
    .init      = simple_init,
    .destroy   = simple_destroy,
    .malloc    = simple_malloc,
    .free      = simple_free,
    .realloc   = simple_realloc,
    .heap_size = simple_heap_size,
};
