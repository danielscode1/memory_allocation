#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include <stddef.h>

/*
 * Common interface every allocator implements, so the tests and benchmarks
 * can run against any of them.
 *
 * Contract (same as the C standard library):
 *   - malloc(n) returns a pointer aligned to ALIGNMENT (16), or NULL on failure.
 *     malloc(0) may return NULL.
 *   - free(NULL) does nothing.
 *   - realloc(NULL, n) acts like malloc(n). realloc(p, 0) frees p and returns NULL.
 *     Otherwise it keeps the first min(old, new) bytes, and may move the block.
 *   - heap_size() returns how many bytes the allocator has taken from its
 *     mem_region_t. It may be NULL if this is unknown (as for libc).
 */
typedef struct allocator {
    const char *name;
    int    (*init)(void);
    void   (*destroy)(void);
    void  *(*malloc)(size_t size);
    void   (*free)(void *ptr);
    void  *(*realloc)(void *ptr, size_t size);
    size_t (*heap_size)(void);
} allocator_t;

extern const allocator_t simple_allocator; /* Part 1: src/simple/  */
extern const allocator_t segfit_allocator; /* Part 2: src/segfit/  */
extern const allocator_t libc_allocator;   /* baseline: the system malloc */

/* All allocators, in the order they are reported (see src/common/registry.c). */
extern const allocator_t *const allocators[];
extern const size_t num_allocators;

/* Look an allocator up by name ("simple", "segfit", "libc"); NULL if unknown. */
const allocator_t *allocator_find(const char *name);

#endif
