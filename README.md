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
bench/                     benchmarks (Part 3), see bench/README.md
```

## Build and run

Needs a C compiler and `make` (macOS or Linux).

```sh
make test                          # all tests, all allocators
make bench                         # all benchmarks + figures (bench/results/)
./build/test_alloc simple          # test one allocator
make SAN=1 test                    # with AddressSanitizer + UBSan
make clean
```

Both allocator files currently hold a **placeholder bump allocator** (free does nothing)
so everything runs from day one. Until it is replaced, the tests `reuse` and `coalesce`
fail for `simple` and `segfit`, as they should.

## Benchmarks

`simple` vs `segfit` on two metrics, over 4 workloads (`fixed_small`, `random_mixed`,
`frag_fit`, `frag_nofit`) and a block-size sweep:

- **throughput**: time to run a whole workload (median of 10 runs);
- **memory utilization**: `U = peak requested memory / smallest heap that works`.

Details, workloads and outputs: [bench/README.md](bench/README.md).

## Who does what

| part | owner |
|---|---|
| simple allocator | TODO |
| segregated-fit allocator | TODO |
| tests + benchmarks | TODO |
