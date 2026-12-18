#ifndef MEMLIB_H
#define MEMLIB_H

#include <stddef.h>

/*
 * A contiguous, growable region of memory that stands in for the process heap.
 *
 * Each allocator owns one region and grows it with mem_sbrk(), the way a real
 * allocator calls sbrk(). The region is reserved up front with mmap(), so the
 * heap never moves. Because each allocator has its own region, the two do not
 * interfere, and mem_heapsize() tells us exactly how much memory each one used.
 */
typedef struct {
    char *start; /* first byte of the region */
    char *brk;   /* current break: one past the last byte handed out */
    char *end;   /* one past the last reserved byte */
} mem_region_t;

/* Reserve max_size bytes. Returns 0 on success, -1 on failure. */
int mem_init(mem_region_t *r, size_t max_size);

/* Release the whole region. */
void mem_deinit(mem_region_t *r);

/* Grow the heap by incr bytes and return the old break, or NULL if full. */
void *mem_sbrk(mem_region_t *r, size_t incr);

/* Bytes currently between start and brk. */
size_t mem_heapsize(const mem_region_t *r);

#endif
