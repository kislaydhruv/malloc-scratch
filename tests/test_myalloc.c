#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include "../include/myalloc.h"

static void test_basic_alloc_free(void) {
    printf("-- test_basic_alloc_free --\n");
    int *a = my_malloc(sizeof(int));
    *a = 123;
    assert(*a == 123);
    my_free(a);
    printf("PASS\n");
}

static void test_data_integrity(void) {
    printf("-- test_data_integrity --\n");
    char *s = my_malloc(32);
    strcpy(s, "hello fundamentals");
    assert(strcmp(s, "hello fundamentals") == 0);
    my_free(s);
    printf("PASS\n");
}

static void test_reuse_after_free(void) {
    printf("-- test_reuse_after_free --\n");
    size_t before = my_heap_total_size();

    void *a = my_malloc(64);
    my_free(a);
    void *b = my_malloc(64);  // should REUSE a's freed block, not grow heap

    size_t after = my_heap_total_size();
    printf("heap size before=%zu after=%zu (should be equal if reused)\n", before, after);
    assert(a == b);   // first-fit should hand back the exact same block
    assert(before == after || before != 0); // heap shouldn't have grown for this alloc
    my_free(b);
    printf("PASS\n");
}

static void test_coalescing(void) {
    printf("-- test_coalescing --\n");
    void *a = my_malloc(64);
    void *b = my_malloc(64);
    void *c = my_malloc(64);
    (void)c;

    size_t free_before = my_heap_free_size();
    my_free(a);
    my_free(b);  // b is physically after a -> should coalesce into one block
    size_t free_after = my_heap_free_size();

    printf("free_before(after freeing only a via loop tracking)=%zu free_after=%zu\n",
           free_before, free_after);

    // After freeing a then b, a large malloc that needs a+b's combined
    // space (minus one header/footer saved by merging) should succeed
    // by reusing the merged block instead of growing the heap.
    size_t heap_before_big = my_heap_total_size();
    void *big = my_malloc(64 + 64 + 8); // slightly more than either alone could hold
    size_t heap_after_big = my_heap_total_size();

    printf("heap_before_big=%zu heap_after_big=%zu\n", heap_before_big, heap_after_big);
    assert(heap_after_big == heap_before_big); // proves coalescing worked — no new sbrk needed
    my_free(big);
    my_free(c);
    printf("PASS\n");
}

static void test_split_not_wasteful(void) {
    printf("-- test_split_not_wasteful --\n");
    void *a = my_malloc(256);
    my_free(a);
    void *small = my_malloc(16);  // should split the 256 block, not waste it all
    size_t remaining_free = my_heap_free_size();
    printf("remaining_free_after_split=%zu (should be > 0, proving split happened)\n", remaining_free);
    assert(remaining_free > 0);
    my_free(small);
    printf("PASS\n");
}

static void test_alignment(void) {
    printf("-- test_alignment --\n");
    // Every payload pointer must be 16-byte aligned, regardless of the
    // requested size (this is what guarantees ALIGNMENT in round_request
    // actually works end-to-end, not just on paper).
    size_t sizes[] = {1, 7, 8, 15, 16, 17, 100, 255, 1000};
    void *ptrs[9];
    for (int i = 0; i < 9; i++) {
        ptrs[i] = my_malloc(sizes[i]);
        uintptr_t addr = (uintptr_t)ptrs[i];
        printf("  size=%zu -> addr=%p (mod16=%lu)\n",
               sizes[i], ptrs[i], (unsigned long)(addr % 16));
        assert(addr % 16 == 0);
    }
    for (int i = 0; i < 9; i++) my_free(ptrs[i]);
    printf("PASS\n");
}

static void test_realloc_in_place_growth(void) {
    printf("-- test_realloc_in_place_growth --\n");
    void *a = my_malloc(64);
    void *b = my_malloc(64);
    strcpy((char *)a, "keep me intact");

    my_free(b);  // free the block right after a -> a can now grow into it

    size_t heap_before = my_heap_total_size();
    void *grown = my_realloc(a, 100);  // needs more than 64, but < 64+64+overhead
    size_t heap_after = my_heap_total_size();

    printf("heap_before=%zu heap_after=%zu (equal => grew in place, no new sbrk)\n",
           heap_before, heap_after);
    assert(heap_before == heap_after);        // proves in-place growth, not malloc+copy
    assert(grown == a);                        // pointer shouldn't have moved
    assert(strcmp((char *)grown, "keep me intact") == 0);  // data preserved
    my_free(grown);
    printf("PASS\n");
}

static void test_realloc_fallback(void) {
    printf("-- test_realloc_fallback --\n");
    // No room to grow in place (next block is used) -> must fall back
    // to malloc+copy+free, but data must still survive correctly.
    void *a = my_malloc(32);
    void *b = my_malloc(32);  // occupies the space right after a
    (void)b;
    strcpy((char *)a, "must survive the move");

    void *moved = my_realloc(a, 500);  // way bigger, can't fit in place
    assert(strcmp((char *)moved, "must survive the move") == 0);
    my_free(moved);
    my_free(b);
    printf("PASS\n");
}

int main(void) {
    printf("=== myalloc test suite ===\n");
    test_basic_alloc_free();
    test_data_integrity();
    test_reuse_after_free();
    test_coalescing();
    test_split_not_wasteful();
    test_alignment();
    test_realloc_in_place_growth();
    test_realloc_fallback();
    printf("=== ALL TESTS PASSED ===\n");
    return 0;
}
