#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include <stddef.h>

typedef struct {
  void *buffer;
  size_t buf_size;
} mem_t;

int init_simple(mem_t mem);

void *malloc_simple(void *mem, size_t block_size);

void free_simple(void *mem, void *block);

int init_segfit(mem_t mem);

void *malloc_segfit(void *mem, size_t block_size);

void free_segfit(void *mem, void *block);

int init_segfit_top(mem_t mem);

void *malloc_segfit_top(void *mem, size_t block_size);

void free_segfit_top(void *mem, void *block);

#endif
