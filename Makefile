# make           build tests and benchmark (optimized, with debug info)
# make test      build and run the correctness tests
# make bench     build and run the benchmarks
# make SAN=1 test  same, but with AddressSanitizer + UBSan (into build-san/)
# make clean

CFLAGS   = -std=gnu11 -Wall -Wextra -O2 -g
CPPFLAGS = -Iinclude
BUILD    = build

ifeq ($(SAN),1)
CFLAGS  += -O0 -fsanitize=address,undefined -fno-omit-frame-pointer
BUILD    = build-san
endif

LIB_SRCS = src/common/memlib.c \
           src/common/registry.c \
           src/common/libc_alloc.c \
           src/simple/simple_alloc.c \
           src/segfit/segfit_alloc.c

LIB_OBJS = $(LIB_SRCS:%.c=$(BUILD)/%.o)
HEADERS  = $(wildcard include/*.h)

all: $(BUILD)/test_alloc $(BUILD)/benchmark

$(BUILD)/test_alloc: $(LIB_OBJS) $(BUILD)/tests/test_alloc.o
	$(CC) $(CFLAGS) $^ -o $@

$(BUILD)/benchmark: $(LIB_OBJS) $(BUILD)/bench/bench.o
	$(CC) $(CFLAGS) $^ -o $@

$(BUILD)/%.o: %.c $(HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

test: $(BUILD)/test_alloc
	./$(BUILD)/test_alloc

bench: $(BUILD)/benchmark
	./$(BUILD)/benchmark

clean:
	rm -rf build build-san

.PHONY: all test bench clean
