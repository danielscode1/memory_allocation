/*
 * Segregated-fit allocator, packed layout (no alignment guarantee).
 *
 * Buffer layout (all positions are uint32_t offsets from the buffer start):
 *
 *   | heads[NUM_CLASSES] | end | block | block | ... | block | end marker |
 *
 *   - heads[c]: offset of the first free block of size class c, or NIL.
 *   - end: offset of the end marker; malloc and free only get the buffer
 *     address, so this is how they know where the buffer ends.
 *   - every block starts with a header: size (whole block, incl. header)
 *     and flags (FLAG_ALLOC, FLAG_PREV_ALLOC).
 *   - a free block additionally stores next/prev (offsets of the neighbours
 *     in its free list) after the header and a footer (copy of its size)
 *     in its last 4 bytes, so the block after it can find its start.
 *   - the end marker is an allocated block of size 0.
 *
 * Blocks are byte-exact (request + header), so headers can sit at any
 * address: fields are read and written with memcpy, not through a cast
 * pointer.
 */
#include "allocator.h"
#include "common.h"

#include <stdint.h>
#include <string.h>

#define NIL 0u

#define NUM_CLASSES 10u
#define MIN_CLASS_SIZE 32u

#define HDR_SIZE 0u
#define HDR_FLAGS 4u
#define FREE_NEXT 8u
#define FREE_PREV 12u

#define FLAG_ALLOC 1u
#define FLAG_PREV_ALLOC 2u

#define HEADER_SIZE 8u
#define FOOTER_SIZE 4u
#define MIN_BLOCK (HEADER_SIZE + 2 * sizeof(uint32_t) + FOOTER_SIZE)
#define STATE_END (NUM_CLASSES * sizeof(uint32_t))
#define STATE_SIZE ((NUM_CLASSES + 1) * sizeof(uint32_t))
#define MIN_BUF_SIZE (STATE_SIZE + MIN_BLOCK + HEADER_SIZE)

// read / write a uint32_t at any byte offset of the buffer
static uint32_t rd32(const uint8_t *buf, uint32_t offset) {
  uint32_t value;
  memcpy(&value, buf + offset, sizeof value);
  return value;
}

static void wr32(uint8_t *buf, uint32_t offset, uint32_t value) {
  memcpy(buf + offset, &value, sizeof value);
}

// size classes: <=32, <=64, <=128, ..., <=8192, larger
static uint32_t size_class(uint32_t size) {
  uint32_t class = 0;
  uint32_t limit = MIN_CLASS_SIZE;
  while (class < NUM_CLASSES - 1 && size > limit) {
    limit <<= 1;
    class++;
  }
  return class;
}

static void set_footer(uint8_t *buf, uint32_t block, uint32_t size) {
  wr32(buf, block + size - FOOTER_SIZE, size);
}

// insert a free block at the front of the list for its size
static void list_push(uint8_t *buf, uint32_t block) {
// where to read from free list
  uint32_t head_offset = size_class(rd32(buf, block + HDR_SIZE)) * sizeof(uint32_t);
// reading from free list
  uint32_t old_first = rd32(buf, head_offset);

  wr32(buf, block + FREE_NEXT, old_first);
  wr32(buf, block + FREE_PREV, NIL);
  if (old_first != NIL)
    wr32(buf, old_first + FREE_PREV, block);
  wr32(buf, head_offset, block);
}

// remove a free block from its list; its size must still be the one it
// was pushed with, because the size decides which list it is in
static void list_remove(uint8_t *buf, uint32_t block) {
  uint32_t next = rd32(buf, block + FREE_NEXT);
  uint32_t prev = rd32(buf, block + FREE_PREV);

  if (prev != NIL)
    wr32(buf, prev + FREE_NEXT, next);
  else
      // removed block was first in list, so free list must be updated
      wr32(buf, size_class(rd32(buf, block + HDR_SIZE)) * sizeof(uint32_t), next);
  if (next != NIL)
    wr32(buf, next + FREE_PREV, prev);
}

int init_segfit(mem_t mem) {
  // check the mem struct
  if (!mem.buffer)
    return ERR_BUFFER;
  if (mem.buf_size < MIN_BUF_SIZE)
    return ERR_BUFFER;

  // calculate and check the end marker's offset
  size_t end_offset = mem.buf_size - HEADER_SIZE;
  //if (end_offset > UINT32_MAX) can still be to big 4GiB + 4
    if (mem.buf_size > UINT32_MAX)
    return ERR_BUFFER;

  uint8_t *buf = (uint8_t *)mem.buffer;

  // all free lists start empty
  for (uint32_t class = 0; class < NUM_CLASSES; class++)
    wr32(buf, class * sizeof(uint32_t), NIL);

  // store the end marker: allocated, size 0, its predecessor is free
  wr32(buf, STATE_END, (uint32_t)end_offset);
  wr32(buf, end_offset + HDR_SIZE, 0);
  wr32(buf, end_offset + HDR_FLAGS, FLAG_ALLOC);

  // store one free block covering everything in between; there is no block
  // before it, so it counts its predecessor as allocated (never merges left)
  uint32_t first = STATE_SIZE;
  uint32_t first_size = (uint32_t)end_offset - first;
  wr32(buf, first + HDR_SIZE, first_size);
  wr32(buf, first + HDR_FLAGS, FLAG_PREV_ALLOC);
  set_footer(buf, first, first_size);
  list_push(buf, first);

  return EXIT_SUCCESS;
}

void *malloc_segfit(void *mem, size_t block_size) {
  // check arguments
  if (!mem)
    return NULL;
  if (block_size == 0 || block_size > UINT32_MAX)
    return NULL;

  uint8_t *buf = (uint8_t *)mem;
  uint32_t end_offset = rd32(buf, STATE_END);

  // whole block: request + header, at least big enough to hold the free
  // list links and the footer once it is freed again
  if (block_size + HEADER_SIZE > end_offset - STATE_SIZE)
    return NULL;
  uint32_t need = (uint32_t)block_size + HEADER_SIZE;
  if (need < MIN_BLOCK)
    need = MIN_BLOCK;

  // searching the request's class first, then the larger ones
  for (uint32_t class = size_class(need); class < NUM_CLASSES; class++) {
    uint32_t cur = rd32(buf, class * sizeof(uint32_t));

    while (cur != NIL) {
      uint32_t cur_size = rd32(buf, cur + HDR_SIZE);

      if (cur_size >= need) {
        // allocate memory
        uint32_t flags = rd32(buf, cur + HDR_FLAGS);
        list_remove(buf, cur);

        if (cur_size - need >= MIN_BLOCK) {
          // split: the rest stays a free block
          uint32_t rest = cur + need;
          uint32_t rest_size = cur_size - need;
          wr32(buf, cur + HDR_SIZE, need);
          wr32(buf, rest + HDR_SIZE, rest_size);
          wr32(buf, rest + HDR_FLAGS, FLAG_PREV_ALLOC);
          set_footer(buf, rest, rest_size);
          list_push(buf, rest);
        } else {
          // use the whole block and tell the next one it is now in use
          uint32_t next = cur + cur_size;
          wr32(buf, next + HDR_FLAGS, rd32(buf, next + HDR_FLAGS) | FLAG_PREV_ALLOC);
        }
        wr32(buf, cur + HDR_FLAGS, flags | FLAG_ALLOC);

        return (void *)(buf + cur + HEADER_SIZE);
      }

      cur = rd32(buf, cur + FREE_NEXT);
    }
  }

  return NULL;
}

void free_segfit(void *mem, void *block) {
  // check arguments
  if (!mem)
    return;
  if (!block)
    return;

  uint8_t *buf = (uint8_t *)mem;
  uint8_t *block_bytes = (uint8_t *)block;
  uint32_t end_offset = rd32(buf, STATE_END);

  // guarding against pointers outside the block area
  if (block_bytes < buf + STATE_SIZE + HEADER_SIZE || block_bytes >= buf + end_offset)
    return;

  uint32_t cur = (uint32_t)(block_bytes - buf) - HEADER_SIZE;
  uint32_t flags = rd32(buf, cur + HDR_FLAGS);
  uint32_t size = rd32(buf, cur + HDR_SIZE);

  // guarding against double free; clear the bit right away, so a second
  // free of this pointer is ignored even after the block got merged
  if (!(flags & FLAG_ALLOC))
    return;
  wr32(buf, cur + HDR_FLAGS, flags & ~FLAG_ALLOC);

  // merge with the next block if it is free
  uint32_t next = cur + size;
  uint32_t next_flags = rd32(buf, next + HDR_FLAGS);
  if (!(next_flags & FLAG_ALLOC)) {
    list_remove(buf, next);
    size += rd32(buf, next + HDR_SIZE);
  }

  // merge with the previous block if it is free (its footer gives its size)
  if (!(flags & FLAG_PREV_ALLOC)) {
    uint32_t prev_size = rd32(buf, cur - FOOTER_SIZE);
    uint32_t prev = cur - prev_size;
    list_remove(buf, prev);
    size += prev_size;
    cur = prev;
    flags = rd32(buf, prev + HDR_FLAGS);
  }

  // store the merged free block
  wr32(buf, cur + HDR_SIZE, size);
  wr32(buf, cur + HDR_FLAGS, flags & FLAG_PREV_ALLOC);
  set_footer(buf, cur, size);
  list_push(buf, cur);

  // tell the block after it that its predecessor is free now
  uint32_t after = cur + size;
  wr32(buf, after + HDR_FLAGS, rd32(buf, after + HDR_FLAGS) & ~FLAG_PREV_ALLOC);
}
