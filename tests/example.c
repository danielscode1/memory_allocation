#include "../include/allocator.h"
#include <stdlib.h>

#define BUF_SIZE 1000
#define ALLOC_SIZE 200

int main() {
  void *pointer;
  char *buf[BUF_SIZE];
  mem_t mem = {
    .buffer = buf,
    .buf_size = sizeof buf
  };

  // simple allocator test run
  init_simple(mem);
  pointer = malloc_simple(mem.buffer, ALLOC_SIZE);
  if (!pointer) return EXIT_FAILURE;
  free_simple(mem.buffer, pointer);

  // segfit allocator test run
  init_segfit(mem);
  pointer = malloc_segfit(mem.buffer, ALLOC_SIZE);
  if (!pointer) return EXIT_FAILURE;
  free_segfit(mem.buffer, pointer);

  return EXIT_SUCCESS;
}
