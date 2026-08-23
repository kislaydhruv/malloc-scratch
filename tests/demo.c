#include <stdio.h>
#include "../include/myalloc.h"

int main(void) {
    printf("Allocate a, b, c (64 bytes each):\n");
    void *a = my_malloc(64);
    void *b = my_malloc(64);
    void *c = my_malloc(64);
    my_heap_dump();

    printf("\nFree a and b (adjacent -> should coalesce into one free block):\n");
    my_free(a);
    my_free(b);
    my_heap_dump();

    printf("\nAllocate d needing ~136 bytes (should fit in the coalesced block, no heap growth):\n");
    size_t before = my_heap_total_size();
    void *d = my_malloc(136);
    size_t after = my_heap_total_size();
    printf("heap size before=%zu after=%zu\n", before, after);
    my_heap_dump();

    my_free(c);
    my_free(d);
    return 0;
}
