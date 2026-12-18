#include "memlib.h"

#include <sys/mman.h>

int mem_init(mem_region_t *r, size_t max_size)
{
    void *p = mmap(NULL, max_size, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANON, -1, 0);
    if (p == MAP_FAILED)
        return -1;
    r->start = r->brk = p;
    r->end = (char *)p + max_size;
    return 0;
}

void mem_deinit(mem_region_t *r)
{
    if (r->start)
        munmap(r->start, (size_t)(r->end - r->start));
    r->start = r->brk = r->end = NULL;
}

void *mem_sbrk(mem_region_t *r, size_t incr)
{
    if ((size_t)(r->end - r->brk) < incr)
        return NULL;
    char *old = r->brk;
    r->brk += incr;
    return old;
}

size_t mem_heapsize(const mem_region_t *r)
{
    return (size_t)(r->brk - r->start);
}
