/*
 * Correctness tests, run against every allocator through allocator_t.
 *
 *   ./build/test_alloc              # all allocators
 *   ./build/test_alloc simple       # just one
 *
 * To add a test: write a void function using CHECK() and add it to tests[].
 */
#include "allocator.h"
#include "common.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const allocator_t *A; /* allocator under test */
static int failures;

#define CHECK(cond)                                                      \
    do {                                                                 \
        if (!(cond)) {                                                   \
            printf("    %s:%d: check failed: %s\n", __FILE__, __LINE__,  \
                   #cond);                                               \
            failures++;                                                  \
            return;                                                      \
        }                                                                \
    } while (0)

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

/* ------------------------------------------------------------------------ */

static void test_basic(void)
{
    void *p = A->malloc(1);
    CHECK(p != NULL);
    A->free(p);
}

static void test_edge_cases(void)
{
    A->free(NULL);          /* must do nothing */
    void *p = A->malloc(0); /* NULL or a valid pointer are both fine */
    A->free(p);
    p = A->realloc(NULL, 32); /* same as malloc(32) */
    CHECK(p != NULL);
    CHECK(A->realloc(p, 0) == NULL); /* frees p */
}

static void test_alignment(void)
{
    for (size_t s = 1; s <= 10000; s = s * 3 + 1) {
        void *p = A->malloc(s);
        CHECK(p != NULL);
        CHECK((uintptr_t)p % ALIGNMENT == 0);
        A->free(p);
    }
}

static void test_no_overlap(void)
{
    enum { N = 200 };
    void *p[N];
    size_t sz[N];
    for (size_t i = 0; i < N; i++) {
        sz[i] = 1 + (i * 37) % 700;
        p[i] = A->malloc(sz[i]);
        CHECK(p[i] != NULL);
        memset(p[i], pat(i), sz[i]);
    }
    for (size_t i = 0; i < N; i++)
        CHECK(has_fill(p[i], sz[i], pat(i)));
    for (size_t i = 0; i < N; i++)
        A->free(p[i]);
}

static void test_realloc(void)
{
    unsigned char *p = A->malloc(16);
    CHECK(p != NULL);
    for (int i = 0; i < 16; i++)
        p[i] = (unsigned char)i;

    p = A->realloc(p, 4000); /* grow: first 16 bytes kept */
    CHECK(p != NULL);
    for (int i = 0; i < 16; i++)
        CHECK(p[i] == i);

    p = A->realloc(p, 8); /* shrink: first 8 bytes kept */
    CHECK(p != NULL);
    for (int i = 0; i < 8; i++)
        CHECK(p[i] == i);
    A->free(p);
}

/* Free memory must be reused: malloc/free in a loop must not grow the heap. */
static void test_reuse(void)
{
    void *p = A->malloc(64);
    CHECK(p != NULL);
    A->free(p);
    size_t before = A->heap_size();
    for (int i = 0; i < 10000; i++) {
        p = A->malloc(64);
        CHECK(p != NULL);
        A->free(p);
    }
    CHECK(A->heap_size() - before < 4096);
}

/* Random malloc/realloc/free, checking that no block's contents get damaged. */
static void test_random_stress(void)
{
    enum { SLOTS = 500, OPS = 20000 };
    static unsigned char *p[SLOTS];
    static size_t sz[SLOTS];
    memset(p, 0, sizeof p);
    srand(42);

    for (int op = 0; op < OPS; op++) {
        size_t k = (size_t)rand() % SLOTS;
        size_t n = (rand() % 10 == 0) ? 1 + (size_t)rand() % 16384
                                      : 1 + (size_t)rand() % 512;
        if (!p[k]) {
            p[k] = A->malloc(n);
            CHECK(p[k] != NULL);
            sz[k] = n;
            memset(p[k], pat(k), n);
            continue;
        }
        CHECK(has_fill(p[k], sz[k], pat(k)));
        if (rand() % 2) {
            A->free(p[k]);
            p[k] = NULL;
        } else {
            p[k] = A->realloc(p[k], n);
            CHECK(p[k] != NULL);
            CHECK(has_fill(p[k], sz[k] < n ? sz[k] : n, pat(k)));
            sz[k] = n;
            memset(p[k], pat(k), n);
        }
    }
    for (size_t k = 0; k < SLOTS; k++) {
        if (p[k]) {
            CHECK(has_fill(p[k], sz[k], pat(k)));
            A->free(p[k]);
            p[k] = NULL;
        }
    }
}

/* ------------------------------------------------------------------------ */

typedef struct {
    const char *name;
    void (*fn)(void);
    int needs_heap_size; /* skipped for allocators without heap_size() */
} test_t;

static const test_t tests[] = {
    { "basic",        test_basic,         0 },
    { "edge_cases",   test_edge_cases,    0 },
    { "alignment",    test_alignment,     0 },
    { "no_overlap",   test_no_overlap,    0 },
    { "realloc",      test_realloc,       0 },
    { "reuse",        test_reuse,         1 },
    { "random_stress", test_random_stress, 0 },
};

static int run_allocator(const allocator_t *a)
{
    int failed = 0;
    A = a;
    printf("== %s ==\n", a->name);
    if (a->init() != 0) {
        printf("  init failed\n");
        return 1;
    }
    for (size_t i = 0; i < sizeof tests / sizeof tests[0]; i++) {
        const test_t *t = &tests[i];
        if (t->needs_heap_size && !a->heap_size) {
            printf("  SKIP %s\n", t->name);
            continue;
        }
        int before = failures;
        t->fn();
        int ok = failures == before;
        printf("  %s %s\n", ok ? "PASS" : "FAIL", t->name);
        failed += !ok;
    }
    a->destroy();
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
            const allocator_t *a = allocator_find(argv[i]);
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
