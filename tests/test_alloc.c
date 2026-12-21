/*
 * Correctness tests, run against every allocator.
 *
 *   ./build/test_alloc              # all allocators
 *   ./build/test_alloc simple       # just one
 *
 * Every test gets a fresh, initialized buffer M of TEST_BUF bytes.
 * Tests that need a different size make their own with new_mem().
 * To add a test: write a void function using CHECK() and add it to tests[].
 */
#include "common.h"
#include "registry.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEST_BUF ((size_t)32 << 20) /* 32 MiB */

static const allocator_ops_t *A; /* allocator under test */
static mem_t M;                  /* its buffer for the current test */
static int failures;

/* Buffers from new_mem(), freed by the runner after each test
 * (so a failing CHECK that returns early does not leak them). */
static void *bufs[4];
static int nbufs;

#define CHECK(cond)                                                      \
    do {                                                                 \
        if (!(cond)) {                                                   \
            printf("    %s:%d: check failed: %s\n", __FILE__, __LINE__,  \
                   #cond);                                               \
            failures++;                                                  \
            return;                                                      \
        }                                                                \
    } while (0)

/* A fresh, 16-byte aligned, initialized buffer, freed after the test. */
static mem_t new_mem(size_t size)
{
    mem_t m = { malloc(size), size };
    if (nbufs == (int)(sizeof bufs / sizeof bufs[0]) || !m.buffer ||
        (uintptr_t)m.buffer % ALIGNMENT != 0) {
        fprintf(stderr, "could not get an aligned test buffer\n");
        exit(2);
    }
    bufs[nbufs++] = m.buffer;
    if (A->init(m) != 0) {
        fprintf(stderr, "%s: init failed for a %zu-byte buffer\n", A->name, size);
        exit(2);
    }
    return m;
}

/* Fill byte for block number id, so overlapping blocks are detected. */
static unsigned char pat(size_t id) { return (unsigned char)(id * 31 + 7); }

static int has_fill(const void *p, size_t n, unsigned char b)
{
    const unsigned char *q = p;
    for (size_t i = 0; i < n; i++)
        if (q[i] != b)
            return 0;
    return 1;
}

/* Is [p, p+n) inside the buffer? */
static int in_buffer(mem_t m, const void *p, size_t n)
{
    const char *b = m.buffer, *q = p;
    return q >= b && q + n <= b + m.buf_size;
}

/* ------------------------------------------------------------------------ */

static void test_basic(void)
{
    void *p = A->malloc(M, 1);
    CHECK(p != NULL);
    A->free(M, p);
}

static void test_edge_cases(void)
{
    A->free(M, NULL);          /* must do nothing */
    void *p = A->malloc(M, 0); /* NULL or a valid pointer are both fine */
    A->free(M, p);
    p = A->malloc(M, 64); /* still works afterwards */
    CHECK(p != NULL);
    A->free(M, p);
}

static void test_alignment(void)
{
    for (size_t s = 1; s <= 10000; s = s * 3 + 1) {
        void *p = A->malloc(M, s);
        CHECK(p != NULL);
        CHECK((uintptr_t)p % ALIGNMENT == 0);
        A->free(M, p);
    }
}

/* Blocks must lie inside the buffer and must not overlap each other. */
static void test_no_overlap(void)
{
    enum { N = 200 };
    void *p[N];
    size_t sz[N];
    for (size_t i = 0; i < N; i++) {
        sz[i] = 1 + (i * 37) % 700;
        p[i] = A->malloc(M, sz[i]);
        CHECK(p[i] != NULL);
        if (A->bounded)
            CHECK(in_buffer(M, p[i], sz[i]));
        memset(p[i], pat(i), sz[i]);
    }
    for (size_t i = 0; i < N; i++)
        CHECK(has_fill(p[i], sz[i], pat(i)));
    for (size_t i = 0; i < N; i++)
        A->free(M, p[i]);
}

/* Requests that cannot fit return NULL, and the allocator keeps working. */
static void test_out_of_memory(void)
{
    CHECK(A->malloc(M, M.buf_size) == NULL);     /* no room for metadata */
    CHECK(A->malloc(M, M.buf_size * 2) == NULL);
    CHECK(A->malloc(M, SIZE_MAX) == NULL);       /* careful with overflow! */
    CHECK(A->malloc(M, SIZE_MAX - 8) == NULL);
    CHECK(A->malloc(M, 64) != NULL);
}

/* Freed memory must be reused: in a 4 KiB buffer, 10,000 malloc/free pairs
 * only work if free gives the memory back. */
static void test_reuse(void)
{
    mem_t m = new_mem(4096);
    for (int i = 0; i < 10000; i++) {
        void *p = A->malloc(m, 64);
        CHECK(p != NULL);
        A->free(m, p);
    }
}

/* After filling the buffer with small blocks and freeing them all, one big
 * block must fit again, which needs free blocks to be merged (coalesced). */
static void test_coalesce(void)
{
    enum { BUF = 64 * 1024, MAXN = BUF / 16 };
    static void *p[MAXN];
    mem_t m = new_mem(BUF);
    size_t n = 0;
    while (n < MAXN && (p[n] = A->malloc(m, 48)) != NULL)
        n++;
    CHECK(n > 0);
    /* free in an awkward order: every other block first, then the rest */
    for (size_t i = 0; i < n; i += 2)
        A->free(m, p[i]);
    for (size_t i = 1; i < n; i += 2)
        A->free(m, p[i]);
    CHECK(A->malloc(m, BUF / 2) != NULL);
}

/* Random malloc/free, checking that no block's contents get damaged. */
static void test_random_stress(void)
{
    enum { SLOTS = 500, OPS = 20000 };
    static unsigned char *p[SLOTS];
    static size_t sz[SLOTS];
    memset(p, 0, sizeof p);
    srand(42);

    for (int op = 0; op < OPS; op++) {
        size_t k = (size_t)rand() % SLOTS;
        if (p[k]) {
            CHECK(has_fill(p[k], sz[k], pat(k)));
            A->free(M, p[k]);
            p[k] = NULL;
        } else {
            sz[k] = (rand() % 10 == 0) ? 1 + (size_t)rand() % 16384
                                       : 1 + (size_t)rand() % 512;
            p[k] = A->malloc(M, sz[k]);
            CHECK(p[k] != NULL);
            memset(p[k], pat(k), sz[k]);
        }
    }
    for (size_t k = 0; k < SLOTS; k++) {
        if (p[k]) {
            CHECK(has_fill(p[k], sz[k], pat(k)));
            A->free(M, p[k]);
            p[k] = NULL;
        }
    }
}

/* ------------------------------------------------------------------------ */

typedef struct {
    const char *name;
    void (*fn)(void);
    int needs_bounded; /* skipped for libc, which ignores the buffer */
    int needs_aligned; /* skipped for allocators that don't promise alignment */
} test_t;

static const test_t tests[] = {
    { "basic",         test_basic,         0, 0 },
    { "edge_cases",    test_edge_cases,    0, 0 },
    { "alignment",     test_alignment,     0, 1 },
    { "no_overlap",    test_no_overlap,    0, 0 },
    { "out_of_memory", test_out_of_memory, 1, 0 },
    { "reuse",         test_reuse,         1, 0 },
    { "coalesce",      test_coalesce,      1, 0 },
    { "random_stress", test_random_stress, 0, 0 },
};

static int run_allocator(const allocator_ops_t *a)
{
    int failed = 0;
    A = a;
    printf("== %s ==\n", a->name);
    for (size_t i = 0; i < sizeof tests / sizeof tests[0]; i++) {
        const test_t *t = &tests[i];
        if ((t->needs_bounded && !a->bounded) || (t->needs_aligned && !a->aligned)) {
            printf("  SKIP %s\n", t->name);
            continue;
        }
        M = new_mem(TEST_BUF);
        int before = failures;
        t->fn();
        while (nbufs > 0)
            free(bufs[--nbufs]);
        int ok = failures == before;
        printf("  %s %s\n", ok ? "PASS" : "FAIL", t->name);
        failed += !ok;
    }
    return failed;
}

int main(int argc, char **argv)
{
    int failed = 0;
    if (argc == 1) {
        for (size_t i = 0; i < num_allocators; i++)
            failed += run_allocator(allocators[i]);
    } else {
        for (int i = 1; i < argc; i++) {
            const allocator_ops_t *a = allocator_find(argv[i]);
            if (!a) {
                fprintf(stderr, "unknown allocator: %s\n", argv[i]);
                return 2;
            }
            failed += run_allocator(a);
        }
    }
    printf("\n%d failed test(s)\n", failed);
    return failed ? 1 : 0;
}
