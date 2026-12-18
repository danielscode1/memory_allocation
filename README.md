# Memory Allocator Project

Two allocators, plus tests and benchmarks that compare them:

1. **simple**: a simple allocator (suggested: implicit free list, first fit)
2. **segfit**: a segregated-fit allocator (suggested: explicit free lists per size class)
3. **tests + benchmarks**: check both for correctness and compare speed and memory use,
   with the system `malloc` (`libc`) as a baseline

## Layout

```
include/
  allocator.h     shared interface (allocator_t) and its contract   <- read this first
  memlib.h        mem_region_t: our own "heap" that grows with mem_sbrk()
  common.h        ALIGNMENT (16), ALIGN_UP(), HEAP_MAX
src/
  simple/simple_alloc.c    Part 1  (placeholder for now)
  segfit/segfit_alloc.c    Part 2  (placeholder for now)
  common/memlib.c          heap region (mmap + bump break)
  common/libc_alloc.c      baseline wrapping the system malloc
  common/registry.c        list of allocators, lookup by name
tests/test_alloc.c         correctness tests (Part 3)
bench/bench.c              benchmark workloads (Part 3)
```

## Build and run

Needs a C compiler and `make` (macOS or Linux).

```sh
make test                # run all tests on all allocators
make bench               # run all benchmarks
./build/test_alloc simple          # test one allocator
./build/benchmark simple segfit    # benchmark selected allocators
./build/benchmark --csv > results.csv   # for plots
make SAN=1 test          # with AddressSanitizer + UBSan (finds memory bugs in tests/benchmarks)
make clean
```

## How the pieces fit

- Each allocator gets its memory **only** from its own `mem_region_t` via `mem_sbrk()`
  (no system `malloc` inside the allocators). This keeps the two independent and
  makes `heap_size()` an exact measure of how much memory each one uses.
- Both allocators export an `allocator_t` (see the bottom of each file). Tests and
  benchmarks call them only through that struct, so nothing else has to change when
  the implementations are replaced.
- Both allocator files currently hold a **placeholder bump allocator** (free does
  nothing) so everything runs from day one. Until it is replaced, the test `reuse`
  fails for `simple` and `segfit`, as it should.

## Benchmark metrics

| column | meaning |
|---|---|
| ops | malloc + free + realloc calls |
| Mops/s | throughput, higher is better (fastest of 3 runs) |
| peak live | most bytes the workload had allocated at one time |
| heap | bytes the allocator took from its region |
| util | peak live / heap: memory efficiency (fragmentation + header overhead), higher is better |

Workloads: `fixed_small`, `random_mixed`, `realloc_grow`, `fragmentation`.
All use a fixed seed, so every allocator gets the exact same sequence of requests.
To add a test or workload, write a function and add it to the table at the bottom
of the file.

## Who does what

| part | owner |
|---|---|
| simple allocator | TODO |
| segregated-fit allocator | TODO |
| tests + benchmarks | TODO |


# test comment
