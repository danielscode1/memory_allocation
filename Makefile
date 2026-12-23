# make           build tests and benchmark (optimized, with debug info)
# make test      build and run the correctness tests
# make bench     run the benchmarks and draw the figures (bench/results/)
# make SAN=1 test  same, but with AddressSanitizer + UBSan (into build-san/)
# make clean

CFLAGS   = -std=gnu11 -Wall -Wextra -O2 -g
CPPFLAGS = -Iinclude
BUILD    = build

ifeq ($(SAN),1)
CFLAGS  += -O0 -fsanitize=address,undefined -fno-omit-frame-pointer
BUILD    = build-san
endif

LIB_SRCS = src/registry.c \
           src/simple_alloc.c \
           src/segfit_alloc.c \
           src/segfit_top_alloc.c

LIB_OBJS = $(LIB_SRCS:%.c=$(BUILD)/%.o)
HEADERS  = $(wildcard include/*.h)

all: $(BUILD)/test_alloc $(BUILD)/benchmark

$(BUILD)/test_alloc: $(LIB_OBJS) $(BUILD)/tests/test_alloc.o
	$(CC) $(CFLAGS) $^ -o $@

BENCH_SRCS = bench/main.c bench/workloads.c bench/throughput.c bench/memory.c
BENCH_OBJS = $(BENCH_SRCS:%.c=$(BUILD)/%.o)

$(BUILD)/benchmark: $(LIB_OBJS) $(BENCH_OBJS)
	$(CC) $(CFLAGS) $^ -o $@

$(BUILD)/%.o: %.c $(HEADERS) bench/bench.h
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

test: $(BUILD)/test_alloc
	./$(BUILD)/test_alloc

bench: $(BUILD)/benchmark
	sh bench/run.sh

clean:
	rm -rf build build-san

.PHONY: all test bench clean
