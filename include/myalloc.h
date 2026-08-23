#ifndef MYALLOC_H
#define MYALLOC_H

#include <stddef.h>

// Public API — mirrors the real malloc/free/realloc signatures
void *my_malloc(size_t size);
void  my_free(void *ptr);
void *my_realloc(void *ptr, size_t size);

// Debug/inspection helpers (useful for tests + understanding heap state)
void my_heap_dump(void);      // print every block: [addr] size=... free=...
size_t my_heap_total_size(void);
size_t my_heap_free_size(void);

#endif
