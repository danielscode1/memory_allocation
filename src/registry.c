#include "registry.h"

#include <stdlib.h>
#include <string.h>

/* Baseline: the system malloc. It ignores mem, so it is "unbounded" and
 * only used for speed comparisons, not memory-efficiency ones. */
static void libc_init(mem_t mem) { (void)mem; }
static void *libc_malloc(mem_t mem, size_t size) { (void)mem; return malloc(size); }
static void libc_free(mem_t mem, void *block) { (void)mem; free(block); }

static const allocator_ops_t simple_ops = { "simple", init_simple, malloc_simple, free_simple, 1 };
static const allocator_ops_t segfit_ops = { "segfit", init_segfit, malloc_segfit, free_segfit, 1 };
static const allocator_ops_t libc_ops   = { "libc",   libc_init,   libc_malloc,   libc_free,   0 };

const allocator_ops_t *const allocators[] = { &simple_ops, &segfit_ops, &libc_ops };
const size_t num_allocators = sizeof allocators / sizeof allocators[0];

const allocator_ops_t *allocator_find(const char *name)
{
    for (size_t i = 0; i < num_allocators; i++)
        if (strcmp(allocators[i]->name, name) == 0)
            return allocators[i];
    return NULL;
}
