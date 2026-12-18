#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include <stddef.h>

typedef struct {
  void *buffer;
  size_t buf_size;
} mem_t;

void init_simple(mem_t *mem);

void *malloc_simple(mem_t *mem, size_t block_size);

void free_simple(mem_t *mem, void *block);

void init_segfit(mem_t *mem);

void *malloc_segfit(mem_t *mem, size_t block_size);

void free_segfit(mem_t *mem, void *block);

#endif
