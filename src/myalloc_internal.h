#ifndef MYALLOC_INTERNAL_H
#define MYALLOC_INTERNAL_H

#include <stddef.h>

// ---- Block layout on the heap ----
//
//   [ header ][        payload         ][ footer ]
//
// header and footer both store `size` (the payload size, not including
// header/footer themselves) so we can walk the heap in BOTH directions:
//   - forward: from a block's start, jump size+HEADER+FOOTER bytes ahead
//   - backward: read the FOOTER of the previous block (it sits right
//     before our header) to find that block's size, then jump back
//
// This "boundary tag" trick is what makes coalescing free neighbours
// O(1) instead of requiring a full heap scan.
//
// Free blocks additionally store next/prev pointers INSIDE the payload
// area (since nobody is using that memory while it's free). This forms
// an explicit doubly-linked free list so malloc doesn't have to walk
// every block on the heap to find a free one — only free ones.

typedef struct block_header {
    size_t size;   // payload size in bytes (excludes header+footer)
    int    is_free;
} block_header_t;

typedef struct block_footer {
    size_t size;   // mirrors header->size, lets us walk backward
} block_footer_t;

// Only valid when is_free == 1. Lives at the START of the payload,
// i.e. right after the header.
typedef struct free_node {
    struct block_header *next;
    struct block_header *prev;
} free_node_t;

#define HEADER_SIZE sizeof(block_header_t)
#define FOOTER_SIZE sizeof(block_footer_t)
#define MIN_PAYLOAD sizeof(free_node_t)  // must fit next/prev when free

// Real allocators guarantee 16-byte alignment (needed for things like
// SSE/AVX types, and it's what glibc malloc guarantees on x86-64).
// We enforce it by making every block's TOTAL size (header+payload+footer)
// a multiple of 16 — that way if the very first block starts 16-aligned,
// every subsequent block's header (and therefore payload) stays aligned,
// since each header address = previous header address + total block size.
#define ALIGNMENT 16

// Size-class buckets for the segregated free list. Rather than one flat
// free list (O(k) search over ALL free blocks), we keep a separate list
// per size range so malloc only searches blocks already close to the
// right size. Upper bound of each class, in payload bytes:
static const size_t CLASS_THRESHOLDS[] = {32, 64, 128, 256, 512, 1024, 2048};
#define NUM_CLASSES 8  // 7 thresholds + 1 catch-all "everything bigger" class

// Given a pointer to a header, get the pointer to its footer.
static inline block_footer_t *footer_of(block_header_t *h) {
    return (block_footer_t *)((char *)h + HEADER_SIZE + h->size);
}

// Given a pointer to a header, get the user-visible payload pointer.
static inline void *payload_of(block_header_t *h) {
    return (char *)h + HEADER_SIZE;
}

// Given a user payload pointer, get back the header.
static inline block_header_t *header_of(void *payload) {
    return (block_header_t *)((char *)payload - HEADER_SIZE);
}

#endif
