/*
 * simple_alloc.c - Part 1: simple allocator
 * Owner: TODO
 *
 * Interface (allocator.h): the caller owns a buffer and passes it in as
 * mem_t { buffer, buf_size } on every call. mem_t is passed BY VALUE, so the
 * allocator cannot store anything in it: all its state (e.g. a pointer to
 * the first free block) has to live inside the buffer itself, typically in
 * a small header at the start. No globals means several independent
 * allocator instances can exist at once, one per buffer.
 *
 * Suggested design: implicit free list (CS:APP, section 9.9)
 *   - init: turn the whole buffer into one big free block.
 *   - Each block has a header (block size | allocated bit) and a footer with
 *     the same value (a "boundary tag"), so free() can find the previous block.
 *   - malloc: first-fit scan over all blocks; split the block if the leftover
 *     is big enough to be its own block; return NULL if nothing fits.
 *   - free:   clear the allocated bit, then coalesce with free neighbours.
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
} simple_state_t;

#define STATE_SIZE ALIGN_UP(sizeof(simple_state_t))

void init_simple(mem_t mem)
{
    simple_state_t *s = mem.buffer;
    s->used = STATE_SIZE;
}

void *malloc_simple(mem_t mem, size_t block_size)
{
    simple_state_t *s = mem.buffer;
    if (block_size == 0 || block_size > mem.buf_size)
        return NULL;
    size_t need = ALIGN_UP(block_size);
    if (need > mem.buf_size - s->used)
        return NULL;
    void *p = (char *)mem.buffer + s->used;
    s->used += need;
    return p;
}

void free_simple(mem_t mem, void *block)
{
    (void)mem;
    (void)block; /* TODO */
}
