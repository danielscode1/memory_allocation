#include "registry.h"

#include <stdlib.h>
#include <string.h>

/* simple: malloc and free take only the buffer address */
static void *simple_malloc(mem_t mem, size_t size) { return malloc_simple(mem.buffer, size); }
static void simple_free(mem_t mem, void *block) { free_simple(mem.buffer, block); }

/* segfit: same signatures as simple */
static void *segfit_malloc(mem_t mem, size_t size) { return malloc_segfit(mem.buffer, size); }
static void segfit_free(mem_t mem, void *block) { free_segfit(mem.buffer, block); }

/* segfit_top: segfit with a separate top block, same signatures */
static void *segfit_top_malloc(mem_t mem, size_t size) { return malloc_segfit_top(mem.buffer, size); }
static void segfit_top_free(mem_t mem, void *block) { free_segfit_top(mem.buffer, block); }

/* Baseline: the system malloc. It ignores mem, so it is "unbounded" and
 * only used for speed comparisons, not memory-efficiency ones. */
static int libc_init(mem_t mem) { (void)mem; return 0; }
static void *libc_malloc(mem_t mem, size_t size) { (void)mem; return malloc(size); }
static void libc_free(mem_t mem, void *block) { (void)mem; free(block); }

/*                                        name      init         malloc         free         bounded aligned */
static const allocator_ops_t simple_ops = { "simple", init_simple, simple_malloc, simple_free, 1, 0 };
static const allocator_ops_t segfit_ops = { "segfit", init_segfit, segfit_malloc, segfit_free, 1, 0 };
static const allocator_ops_t segfit_top_ops = { "segfit_top", init_segfit_top, segfit_top_malloc, segfit_top_free, 1, 0 };
static const allocator_ops_t libc_ops   = { "libc",   libc_init,   libc_malloc,   libc_free,   0, 1 };

const allocator_ops_t *const allocators[] = { &simple_ops, &segfit_ops, &segfit_top_ops, &libc_ops };
const size_t num_allocators = sizeof allocators / sizeof allocators[0];

const allocator_ops_t *allocator_find(const char *name)
{
    for (size_t i = 0; i < num_allocators; i++)
        if (strcmp(allocators[i]->name, name) == 0)
            return allocators[i];
    return NULL;
}
