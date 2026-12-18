#include "allocator.h"

#include <string.h>

const allocator_t *const allocators[] = {
    &simple_allocator,
    &segfit_allocator,
    &libc_allocator,
};

const size_t num_allocators = sizeof allocators / sizeof allocators[0];

const allocator_t *allocator_find(const char *name)
{
    for (size_t i = 0; i < num_allocators; i++)
        if (strcmp(allocators[i]->name, name) == 0)
            return allocators[i];
    return NULL;
}
