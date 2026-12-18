#ifndef COMMON_H
#define COMMON_H

#include <stddef.h>

/* Every pointer returned by malloc/realloc must be a multiple of this. */
#define ALIGNMENT 16

/* Round n up to the next multiple of ALIGNMENT. */
#define ALIGN_UP(n) (((n) + (ALIGNMENT - 1)) & ~(size_t)(ALIGNMENT - 1))

/* How much address space each allocator may reserve for its heap. */
#define HEAP_MAX ((size_t)512 << 20) /* 512 MiB */

#endif
