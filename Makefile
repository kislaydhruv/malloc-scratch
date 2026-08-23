CC = gcc
CFLAGS = -Wall -Wextra -g
ASAN_FLAGS = -fsanitize=address

.PHONY: all test test-asan demo bump bench clean

all: test demo bump bench

# Main test suite, built with AddressSanitizer for memory-safety validation
test-asan:
	$(CC) $(CFLAGS) $(ASAN_FLAGS) -o tests/test_myalloc src/myalloc.c tests/test_myalloc.c
	./tests/test_myalloc

# Plain build without ASan (closer to "production" behavior/speed)
test:
	$(CC) $(CFLAGS) -o tests/test_myalloc src/myalloc.c tests/test_myalloc.c
	./tests/test_myalloc

demo:
	$(CC) $(CFLAGS) -o tests/demo src/myalloc.c tests/demo.c
	./tests/demo

bump:
	$(CC) $(CFLAGS) $(ASAN_FLAGS) -o tests/test_bump src/bump_alloc.c tests/test_bump.c
	./tests/test_bump

bench:
	$(CC) -O2 $(CFLAGS) -o tests/benchmark src/myalloc.c tests/benchmark.c
	./tests/benchmark

clean:
	rm -f tests/test_myalloc tests/test_bump tests/demo tests/benchmark
