// bump_alloc.c
//
// Step 1: The simplest allocator that could possibly work.
//
// Idea: keep a single pointer to "the next free byte". Every allocation
// just returns the current pointer and moves it forward by `size`.
// There is NO free() — memory is never reclaimed. This is intentionally
// useless for real programs, but it's the fastest way to get comfortable
// with sbrk() and prove the plumbing (build system, tests) works before
// adding any real complexity.

#include <unistd.h>   // sbrk
#include <stddef.h>
#include <stdio.h>

// sbrk(0) returns the CURRENT program break (top of heap) without moving it.
// We use that as our starting "free pointer".
static void *heap_start = NULL;
static void *current_break = NULL;

void *bump_alloc(size_t size) {
    if (heap_start == NULL) {
        heap_start = sbrk(0);          // remember where our heap begins
        current_break = heap_start;
    }

    // Ask the OS to extend the heap by `size` bytes.
    // sbrk(n) moves the break forward by n and returns the OLD break
    // (i.e. the address right before the new space) — that's exactly
    // the pointer we want to hand back to the caller.
    void *result = sbrk((intptr_t)size);
    if (result == (void *)-1) {
        return NULL;  // OS refused to give us more memory
    }

    current_break = (char *)current_break + size;
    return result;
}

// No-op: this allocator can never reclaim memory. We keep the symbol
// so calling code has a consistent shape, but it's a deliberate dead end —
// this is exactly the limitation that motivates the free-list allocator next.
void bump_free(void *ptr) {
    (void)ptr;
}

size_t bump_heap_size(void) {
    if (heap_start == NULL) return 0;
    return (size_t)((char *)current_break - (char *)heap_start);
}
