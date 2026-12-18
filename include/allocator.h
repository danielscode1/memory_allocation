#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include <stddef.h>

typedef struct {
  void *buffer;
  size_t buf_size;
} memory_t;

void *malloc_simple(memory_t mem, size_t block_size);

void *free_simple(memory_t mem, void *block);

void *malloc_segfit(memory_t mem, size_t block_size);

void *free_segfit(memory_t mem, void *block);

#endif
