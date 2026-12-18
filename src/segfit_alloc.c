/*
 * segfit_alloc.c - Part 2: segregated-fit allocator
 * Owner: TODO
 *
 * Interface: see the comment at the top of simple_alloc.c. In short, all
 * state (here: the array of free-list heads) must live inside mem.buffer,
 * e.g. in a header at its start, because mem_t is passed by value.
 *
 * Suggested design: segregated explicit free lists
 *   - Size classes, e.g. powers of two: 16, 32, 64, ..., 4096, and one class
 *     for everything larger. The list heads go in the header at the start
 *     of the buffer; init puts the rest of the buffer on the right list as
 *     one big free block.
 *   - A free block stores next/prev pointers in its payload (explicit list);
 *     header + footer boundary tags as in the simple allocator.
 *   - malloc: find the class for the request, take the first block that fits
 *     from that list, and move to bigger classes if it is empty. Split the
 *     block and put the remainder on the list for its own size.
 *     Return NULL if no list has a block that fits.
 *   - free: coalesce with free neighbours (unlink them from their lists),
 *     then insert the merged block into the list for its size.
 *   - Things you could compare in the talk: LIFO vs address-ordered insertion,
 *     first fit vs best fit within a class, how many classes to use.
 *
 * ---------------------------------------------------------------------------
 * PLACEHOLDER: the code below is a bump allocator, so the tests and benchmarks
 * work from day one. It never reuses memory (free does nothing), so the
 * tests "reuse" and "coalesce" fail until you replace it.
 * ---------------------------------------------------------------------------
 */
#include "allocator.h"
#include "common.h"

/* Placeholder state, kept at the start of the buffer. */
typedef struct {
    size_t used; /* bytes of the buffer handed out so far (incl. this header) */
} segfit_state_t;

#define STATE_SIZE ALIGN_UP(sizeof(segfit_state_t))

void init_segfit(mem_t mem)
{
    segfit_state_t *s = mem.buffer;
    s->used = STATE_SIZE;
}

void *malloc_segfit(mem_t mem, size_t block_size)
{
    segfit_state_t *s = mem.buffer;
    if (block_size == 0 || block_size > mem.buf_size)
        return NULL;
    size_t need = ALIGN_UP(block_size);
    if (need > mem.buf_size - s->used)
        return NULL;
    void *p = (char *)mem.buffer + s->used;
    s->used += need;
    return p;
}

void free_segfit(mem_t mem, void *block)
{
    (void)mem;
    (void)block; /* TODO */
}
