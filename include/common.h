#ifndef COMMON_H
#define COMMON_H

#include <stddef.h>
#include <stdlib.h>
#include <stdbool.h>

/* Every pointer returned by malloc_* must be a multiple of this.
 * The tests and benchmarks always pass a buffer that is itself 16-byte aligned. */
#define ALIGNMENT 16

#define ERR_BUFFER 1

/* Round n up to the next multiple of ALIGNMENT. */
#define ALIGN_UP(n) (((n) + (ALIGNMENT - 1)) & ~(size_t)(ALIGNMENT - 1))

#endif
