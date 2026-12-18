# Memory Allocator Project

Two allocators, plus tests and benchmarks that compare them:

1. **simple**: a simple allocator (suggested: implicit free list, first fit)
2. **segfit**: a segregated-fit allocator (suggested: explicit free lists per size class)
3. **tests + benchmarks**: check both for correctness and compare speed and memory use,
   with the system `malloc` (`libc`) as a speed baseline

## Interface

`include/allocator.h` is the agreed interface. The caller owns a buffer and passes it
in on every call:

```c
typedef struct { void *buffer; size_t buf_size; } mem_t;

void  init_simple(mem_t mem);                     // set up the buffer
void *malloc_simple(mem_t mem, size_t block_size); // NULL if it doesn't fit
void  free_simple(mem_t mem, void *block);         // free(NULL) does nothing
// same three for _segfit
```

Rules the tests check:
- returned pointers are 16-byte aligned and lie inside the buffer
- `malloc` returns `NULL` when a request can't fit (watch out for overflow with huge sizes)
- `free(NULL)` does nothing; `malloc(0)` may return `NULL`
- freed memory gets reused, and neighbouring free blocks get merged

`mem_t` is passed **by value**, so an allocator can't store anything in it. All of its
state (free-list heads and so on) has to live inside the buffer itself, usually in a
small header at the start. The tests and benchmarks always pass a 16-byte aligned buffer.

## Layout

```
include/
  allocator.h     the agreed interface
  common.h        ALIGNMENT (16), ALIGN_UP()
  registry.h      test/benchmark glue: the three functions of each allocator in a struct
src/
  simple_alloc.c    Part 1  (placeholder for now)
  segfit_alloc.c    Part 2  (placeholder for now)
  registry.c        list of allocators + libc baseline
tests/test_alloc.c         correctness tests (Part 3)
bench/bench.c              benchmarks (Part 3)
```

## Build and run

Needs a C compiler and `make` (macOS or Linux).

```sh
make test                          # all tests, all allocators
make bench                         # all benchmarks
./build/test_alloc simple          # test one allocator
./build/benchmark simple segfit    # benchmark selected allocators
./build/benchmark --csv > results.csv   # for plots
make SAN=1 test                    # with AddressSanitizer + UBSan
make clean
```

Both allocator files currently hold a **placeholder bump allocator** (free does nothing)
so everything runs from day one. Until it is replaced, the tests `reuse` and `coalesce`
fail for `simple` and `segfit`, as they should.

## Benchmarks

**Speed**: each workload runs in a 256 MiB buffer; `Mops/s` is malloc + free calls per
second (fastest of 3 runs).
Workloads: `fixed_small`, `random_mixed`, `fragmentation`.

**Memory efficiency**: each experiment fills a 1 MiB buffer until `malloc` returns
`NULL`. `util` = bytes allocated at that point / buffer size. Headers, padding and
fragmentation lower it. libc is skipped here because it ignores the buffer.
Experiments: `fill_16`, `fill_256`, `fill_random`, `fill_after_free` (fill, free a random
half, fill again).

All use a fixed seed, so every allocator gets the exact same requests.

## Who does what

| part | owner |
|---|---|
| simple allocator | TODO |
| segregated-fit allocator | TODO |
| tests + benchmarks | TODO |
