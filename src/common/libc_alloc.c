/* Baseline: wraps the system allocator, so we have a reference to compare against. */
#include "allocator.h"

#include <stdlib.h>

static int libc_init(void) { return 0; }
static void libc_destroy(void) {}
static void *libc_malloc(size_t size) { return malloc(size); }
static void libc_free(void *ptr) { free(ptr); }
static void *libc_realloc(void *ptr, size_t size) { return realloc(ptr, size); }

const allocator_t libc_allocator = {
    .name      = "libc",
    .init      = libc_init,
    .destroy   = libc_destroy,
    .malloc    = libc_malloc,
    .free      = libc_free,
    .realloc   = libc_realloc,
    .heap_size = NULL, /* unknown */
};
