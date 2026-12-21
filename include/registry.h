#ifndef REGISTRY_H
#define REGISTRY_H

/*
 * Glue for the tests and benchmarks only (the allocators don't use this).
 *
 * The allocators' functions in allocator.h take the buffer in different ways
 * (init gets the mem_t, malloc and free only its buffer address). This struct
 * gives every allocator the same shape, always taking the whole mem_t, so the
 * tests and benchmarks can loop over all allocators. registry.c fills it in
 * with small wrappers around the functions from allocator.h.
 */
#include "allocator.h"

typedef struct {
    const char *name;
    int   (*init)(mem_t mem);                 /* 0 on success */
    void *(*malloc)(mem_t mem, size_t size);
    void  (*free)(mem_t mem, void *block);
    int bounded; /* 1 if it really only uses mem.buffer; 0 for the libc baseline */
    int aligned; /* 1 if every pointer it returns is ALIGNMENT-aligned */
} allocator_ops_t;

extern const allocator_ops_t *const allocators[];
extern const size_t num_allocators;

/* Look up "simple", "segfit" or "libc"; NULL if unknown. */
const allocator_ops_t *allocator_find(const char *name);

#endif
