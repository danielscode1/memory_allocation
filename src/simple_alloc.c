#include "allocator.h"
#include "common.h"

#define TAIL 0u

#define HDR_NEXT 0u
#define HDR_SIZE 1u

#define HEADER_SIZE (2 * sizeof(uint32_t))

int init_simple(mem_t mem) {
  // check the mem struct
  if (!mem.buffer)
    return ERR_BUFFER;
  if (mem.buf_size < 2 * HEADER_SIZE)
    return ERR_BUFFER;

  // calculate and check free tail_offset
  size_t tail_offset = mem.buf_size - HEADER_SIZE;
  if (tail_offset > UINT32_MAX)
    return ERR_BUFFER;

  // store tail header
  uint8_t *buf_bytes = (uint8_t *)(mem.buffer);
  uint32_t *tail_ptr = (uint32_t *)(buf_bytes + tail_offset);
  tail_ptr[HDR_NEXT] = TAIL;
  tail_ptr[HDR_SIZE] = 0;

  // store initial header
  uint32_t *head_ptr = (uint32_t *)(mem.buffer);
  head_ptr[HDR_NEXT] = (uint32_t)tail_offset;
  head_ptr[HDR_SIZE] = 0;

  return EXIT_SUCCESS;
}

void *malloc_simple(void *mem, size_t block_size) {
  // check arguments
  if (!mem)
    return NULL;
  if (block_size == 0 || block_size > UINT32_MAX)
    return NULL;

  // loop init
  uint8_t *mem_bytes = (uint8_t *)mem;

  uint32_t cur_offset = 0;
  uint32_t *cur_header = ((uint32_t *)mem_bytes);
  uint32_t block_end_offset;
  uint32_t next_offset;

  // searching for a fit gap
  while (true) {
    next_offset = cur_header[HDR_NEXT];
    if (next_offset == TAIL)
      break;

    block_end_offset = cur_offset + HEADER_SIZE + cur_header[HDR_SIZE];

    if (next_offset > block_end_offset &&
        next_offset - block_end_offset >= block_size + HEADER_SIZE) {
      // allocate memory
      uint32_t *new_header = (uint32_t *)(mem_bytes + block_end_offset);
      new_header[HDR_NEXT] = next_offset;
      new_header[HDR_SIZE] = (uint32_t)block_size;
      cur_header[HDR_NEXT] = block_end_offset;

      return (void *)(((uint8_t *)new_header) + HEADER_SIZE);
    }

    cur_offset = next_offset;
    cur_header = (uint32_t *)(mem_bytes + next_offset);
  }

  return NULL;
}

void free_simple(void *mem, void *block) {
  // check arguments
  if (!mem)
    return;
  if (!block)
    return;

  // loop init
  uint8_t *mem_bytes = (uint8_t *)mem;
  uint8_t *block_bytes = (uint8_t *)block;

  // guarding against first header removal
  if (block_bytes < mem_bytes + 2 * HEADER_SIZE)
    return;

  uint32_t *prev_header = NULL;
  uint32_t *cur_header = ((uint32_t *)mem_bytes);
  uint32_t next_offset;

  // searching for the freed block
  while (true) {
    next_offset = cur_header[HDR_NEXT];
    if (next_offset == TAIL || (uint8_t *)cur_header > block_bytes)
      return;

    if ((uint8_t *)cur_header + HEADER_SIZE == block_bytes) {
      prev_header[HDR_NEXT] = next_offset;

      return;
    }

    prev_header = cur_header;
    cur_header = (uint32_t *)(mem_bytes + next_offset);
  }
}
