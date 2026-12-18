#ifndef REGISTRY_H
#define REGISTRY_H

/*
 * Glue for the tests and benchmarks only (the allocators don't use this):
 * puts each allocator's three functions from allocator.h into a struct,
 * so the tests and benchmarks can loop over all allocators.
 */
#include "allocator.h"

typedef struct {
    const char *name;
    void  (*init)(mem_t mem);
    void *(*malloc)(mem_t mem, size_t size);
    void  (*free)(mem_t mem, void *block);
    int bounded; /* 1 if it really only uses mem.buffer; 0 for the libc baseline */
} allocator_ops_t;

extern const allocator_ops_t *const allocators[];
extern const size_t num_allocators;

/* Look up "simple", "segfit" or "libc"; NULL if unknown. */
const allocator_ops_t *allocator_find(const char *name);

#endif
