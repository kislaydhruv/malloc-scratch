#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stddef.h>

void *bump_alloc(size_t size);
void  bump_free(void *ptr);
size_t bump_heap_size(void);

int main(void) {
    printf("=== Bump Allocator Test ===\n");

    int *a = bump_alloc(sizeof(int));
    *a = 42;
    printf("a = %p, *a = %d\n", (void *)a, *a);
    assert(*a == 42);

    char *b = bump_alloc(16);
    strcpy(b, "hello");
    printf("b = %p, b = \"%s\"\n", (void *)b, b);
    assert(strcmp(b, "hello") == 0);

    // Prove a and b don't overlap
    assert((char *)b >= (char *)a + sizeof(int));

    printf("Heap grown by: %zu bytes\n", bump_heap_size());
    printf("PASS\n");
    return 0;
}
