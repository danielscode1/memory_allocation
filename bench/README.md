# Benchmark: simple vs segfit

Compares the allocators of this project on **two metrics**: `simple`, `segfit`, and
`segfit_top` (segfit with a separate top block, see `src/segfit_top_alloc.c`):

1. **Throughput**: how long it takes to run a whole workload (many `malloc` / `free`).
2. **Memory utilization**: `U = peak requested memory / smallest heap that works`.

The benchmark does **not modify the allocators**: it calls them through
`src/registry.c`, like the tests do, and reads block sizes from their headers.

## Quick start (macOS or Linux)

```sh
pip3 install pandas matplotlib    # once, for the figures
make bench                        # from the repository root: build, measure, plot (~5 min)
```

Figures and summary tables are written to `bench/results/` (not committed).

## What is measured

### 1. Throughput

```
time of one run = time to replay the whole workload (all its malloc + free calls)
```

- Each workload is **generated once** (fixed random seed), then **replayed identically**
  on both allocators. Generating random numbers is never part of the timed code.
- One untimed **warm-up** run, then **10 timed runs** per allocator, in **rotating order**
  (each allocator goes first in turn). Runs longer than 2 s get 3 repetitions.
- The buffer is written once before any measurement, so page faults are not timed.
  Each new block gets one byte written into it, as a real program would use it.
- Reported: the median time, and how many times slower `simple` is than `segfit`
  (ratio of medians, with a 95 % bootstrap confidence interval).

### 2. Memory utilization

| Symbol | Meaning |
|---|---|
| `P(t)` | requested memory: sum of the sizes asked for by the live blocks |
| `max P` | its peak. It depends only on the workload, so it is the same for both allocators |
| `H_min` | the **smallest buffer** in which the whole workload runs without any `malloc` returning `NULL` (binary search, about 0.006 % precision) |
| `U` | `max P / H_min`. 1 = no byte wasted; 0.5 = the heap needs twice what the program asked for |

There is no fixed heap limit. The only bound is the 32-bit offsets used by the
allocators (4 GiB).

Then the workload is replayed once more in a buffer of exactly `H_min` bytes, and
`H_min` is split at the moment the heap is highest:

```
H_min = requested (P)
      + headers          8 bytes of metadata per block (next offset / size / flags)
      + leftovers        internal fragmentation: bytes inside a block beyond request
                         + header (segfit keeps up to 19 when a free block is not split)
      + holes            external fragmentation: free space between blocks that
                         cannot be used
      + end of buffer    a few bytes (end marker)
```

Neither allocator rounds sizes up, so internal fragmentation stays below 0.1 %:
almost all the waste is headers and holes.

The size of each block is read from its header and **checked on every malloc**
(`simple`: request + 8; `segfit`: between max(request + 8, 20) and that + 19). If
an author changes the header layout, the benchmark stops with a message instead of
reporting wrong numbers: update `block_size()` in `memory.c`.

## Workloads

| Workload | What it does | What it shows |
|---|---|---|
| `fixed_small` | 10,000 blocks of 32 B allocated, then freed in the same order, 10 rounds | raw speed; header cost (8 / 40 = 20 %) |
| `random_mixed` | 1,000 slots, 200,000 steps: pick a slot at random, free it if used, otherwise allocate 8-1024 B (1 % of requests: 4-64 KiB) | the general case |
| `frag_fit` | 20,000 blocks alternating 16 B / 512 B; free the 512 B ones (holes that cannot merge); then 10,000 requests of 256 B | search speed in a heap full of holes; the new blocks fit into the holes |
| `frag_nofit` | same, but the 10,000 requests are 600 B and fit into no hole | pure external fragmentation: 5 MB free but unusable |
| `size_S` | 2,000 blocks of S bytes allocated then freed, 50 rounds; S = 16 B ... 64 KiB | effect of the block size |

## Output (`results/`)

| File | Content |
|---|---|
| `1_throughput.png` | time to run each workload; `×N` = how many times slower `simple` is |
| `2_throughput_by_size.png` | time vs block size |
| `3_memory_utilization.png` | U for each workload |
| `4_memory_by_size.png` | U vs block size |
| `5_memory_breakdown.png` | H_min split into requested / headers / holes / other |
| `6_memory_over_time_<workload>.png` | requested memory and top of each heap over time |
| `summary_throughput.csv` | per workload: median times, ns per operation, ratio and 95 % CI |
| `summary_memory.csv` | per workload: max P, H_min, U, headers, internal and external fragmentation (% of H_min) |
| `raw/` | every timed run, memory measurements, timelines, machine description, A/A check |

**A/A check** (`raw/aa_check.csv`): `segfit` timed against itself. The ratio must be
1 (no bias from the running order). Noise should stay below 5 %: if it does not,
close other applications, plug in the laptop, and rerun.

## Files

| File | Role |
|---|---|
| `run.sh` | runs everything and calls `plots.py` (`make bench` calls it) |
| `bench.h` | shared declarations |
| `main.c` | command line: `list`, `throughput`, `memory` |
| `workloads.c` | the workload generators |
| `throughput.c` | metric 1 |
| `memory.c` | metric 2: H_min search, traced run, breakdown, timelines, block sizes |
| `plots.py` | summary tables and figures |

Manual use:

```sh
./build/benchmark list                                 # workloads, ops, peak requested memory
./build/benchmark throughput -w frag_fit -r 10         # one workload
./build/benchmark throughput -a segfit,segfit -w main  # A/A check
./build/benchmark memory -w frag_nofit -T /tmp         # U and breakdown of one workload
```

## Limits

- Block sizes are read with the current header layouts. They are checked on every
  `malloc`, but `block_size()` in `memory.c` must be updated if a layout changes.
- `src/simple_alloc.c` does not include `<stdint.h>`: it builds on macOS but not on
  Linux until that include is added.
- Timings on a laptop are noisy (no CPU pinning on macOS): check the A/A file.
