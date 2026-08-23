// myalloc.c
//
// Full allocator: segregated free lists, boundary-tag coalescing,
// guaranteed 16-byte alignment, and in-place realloc growth.

#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>
#include "myalloc_internal.h"
#include "../include/myalloc.h"

// One free list PER SIZE CLASS instead of a single flat list. malloc only
// has to search classes at-or-above the requested size, and within each
// class the list tends to be much shorter than the total free-block count.
static block_header_t *free_lists[NUM_CLASSES] = {0};

static void *heap_start = NULL;
static void *heap_end   = NULL;

// ---------- size classes ----------

static int class_index(size_t payload_size) {
    for (int i = 0; i < NUM_CLASSES - 1; i++) {
        if (payload_size <= CLASS_THRESHOLDS[i]) return i;
    }
    return NUM_CLASSES - 1;  // catch-all: bigger than the largest threshold
}

// ---------- free list bookkeeping (now class-aware) ----------

static void free_list_insert(block_header_t *block) {
    int idx = class_index(block->size);
    free_node_t *node = (free_node_t *)payload_of(block);
    node->prev = NULL;
    node->next = free_lists[idx];
    if (free_lists[idx]) {
        free_node_t *old_head_node = (free_node_t *)payload_of(free_lists[idx]);
        old_head_node->prev = block;
    }
    free_lists[idx] = block;
}

static void free_list_remove(block_header_t *block) {
    int idx = class_index(block->size);
    free_node_t *node = (free_node_t *)payload_of(block);
    if (node->prev) {
        free_node_t *prev_node = (free_node_t *)payload_of(node->prev);
        prev_node->next = node->next;
    } else {
        free_lists[idx] = node->next;
    }
    if (node->next) {
        free_node_t *next_node = (free_node_t *)payload_of(node->next);
        next_node->prev = node->prev;
    }
}

// ---------- request size rounding (alignment guarantee) ----------

// Round a requested payload size up so that the TOTAL block size
// (header+payload+footer) is a multiple of ALIGNMENT. See the comment
// on ALIGNMENT in myalloc_internal.h for why this guarantees every
// payload pointer is ALIGNMENT-aligned.
static size_t round_request(size_t size) {
    if (size < MIN_PAYLOAD) size = MIN_PAYLOAD;
    size = (size + 7) & ~((size_t)7);  // multiple of 8 first

    size_t total = HEADER_SIZE + size + FOOTER_SIZE;
    size_t rem = total % ALIGNMENT;
    if (rem != 0) {
        size += (ALIGNMENT - rem);
    }
    return size;
}

// ---------- heap growth ----------

static block_header_t *extend_heap(size_t payload_size) {
    size_t total = HEADER_SIZE + payload_size + FOOTER_SIZE;

    void *raw = sbrk((intptr_t)total);
    if (raw == (void *)-1) {
        return NULL;
    }

    if (heap_start == NULL) heap_start = raw;
    heap_end = (char *)raw + total;

    block_header_t *block = (block_header_t *)raw;
    block->size = payload_size;
    block->is_free = 0;

    block_footer_t *foot = footer_of(block);
    foot->size = payload_size;

    return block;
}

// ---------- splitting ----------

static void split_block(block_header_t *block, size_t needed_size) {
    size_t remaining = block->size - needed_size;

    if (remaining < HEADER_SIZE + FOOTER_SIZE + MIN_PAYLOAD) {
        return;
    }

    block->size = needed_size;
    footer_of(block)->size = needed_size;

    block_header_t *new_block = (block_header_t *)(
        (char *)footer_of(block) + FOOTER_SIZE
    );
    new_block->size = remaining - HEADER_SIZE - FOOTER_SIZE;
    new_block->is_free = 1;
    footer_of(new_block)->size = new_block->size;

    free_list_insert(new_block);
}

// ---------- malloc ----------

void *my_malloc(size_t size) {
    if (size == 0) return NULL;

    size = round_request(size);
    int start_idx = class_index(size);

    // Search this class and every larger class — a block from a bigger
    // class is guaranteed big enough; we just don't check smaller
    // classes since nothing there could fit.
    for (int idx = start_idx; idx < NUM_CLASSES; idx++) {
        block_header_t *curr = free_lists[idx];
        while (curr) {
            if (curr->size >= size) {
                free_list_remove(curr);
                curr->is_free = 0;
                split_block(curr, size);
                return payload_of(curr);
            }
            curr = ((free_node_t *)payload_of(curr))->next;
        }
    }

    block_header_t *fresh = extend_heap(size);
    if (!fresh) return NULL;
    return payload_of(fresh);
}

// ---------- coalescing helpers ----------

static block_header_t *next_physical(block_header_t *block) {
    void *next_addr = (char *)footer_of(block) + FOOTER_SIZE;
    if (next_addr >= heap_end) return NULL;
    return (block_header_t *)next_addr;
}

static block_header_t *prev_physical(block_header_t *block) {
    if ((void *)block <= heap_start) return NULL;
    block_footer_t *prev_footer = (block_footer_t *)((char *)block - FOOTER_SIZE);
    size_t prev_size = prev_footer->size;
    return (block_header_t *)((char *)block - HEADER_SIZE - prev_size - FOOTER_SIZE);
}

// Grow `a` to absorb the block immediately after it (`b`). Bookkeeping
// only — caller handles free-list membership (see my_free's comment).
static void absorb_next(block_header_t *a, block_header_t *b) {
    a->size += HEADER_SIZE + FOOTER_SIZE + b->size;
    footer_of(a)->size = a->size;
}

// ---------- free ----------

void my_free(void *ptr) {
    if (!ptr) return;

    block_header_t *block = header_of(ptr);
    block->is_free = 1;   // not yet in any free list — inserted at the end

    block_header_t *next = next_physical(block);
    if (next && next->is_free) {
        free_list_remove(next);
        absorb_next(block, next);
    }

    block_header_t *prev = prev_physical(block);
    if (prev && prev->is_free) {
        free_list_remove(prev);
        absorb_next(prev, block);
        free_list_insert(prev);
        return;
    }

    free_list_insert(block);
}

// ---------- realloc (with in-place growth) ----------

void *my_realloc(void *ptr, size_t size) {
    if (!ptr) return my_malloc(size);
    if (size == 0) { my_free(ptr); return NULL; }

    block_header_t *block = header_of(ptr);
    size_t needed = round_request(size);

    if (block->size >= needed) {
        return ptr;  // already big enough
    }

    // Try growing in place: if the next physical block is free and,
    // combined with our current space, is big enough, absorb it
    // directly instead of doing a malloc+copy+free round trip.
    block_header_t *next = next_physical(block);
    if (next && next->is_free &&
        block->size + HEADER_SIZE + FOOTER_SIZE + next->size >= needed) {
        free_list_remove(next);
        absorb_next(block, next);
        split_block(block, needed);  // give back any excess as a free block
        return ptr;
    }

    // Fallback: allocate fresh, copy, free old.
    void *new_ptr = my_malloc(size);
    if (!new_ptr) return NULL;
    memcpy(new_ptr, ptr, block->size);
    my_free(ptr);
    return new_ptr;
}

// ---------- debug helpers ----------

void my_heap_dump(void) {
    if (!heap_start) { printf("(heap empty)\n"); return; }
    block_header_t *curr = (block_header_t *)heap_start;
    int i = 0;
    while ((void *)curr < heap_end) {
        printf("  [%d] addr=%p size=%zu %s\n",
               i++, (void *)curr, curr->size,
               curr->is_free ? "FREE" : "used");
        curr = (block_header_t *)((char *)footer_of(curr) + FOOTER_SIZE);
    }
}

size_t my_heap_total_size(void) {
    if (!heap_start) return 0;
    return (size_t)((char *)heap_end - (char *)heap_start);
}

size_t my_heap_free_size(void) {
    size_t total = 0;
    for (int idx = 0; idx < NUM_CLASSES; idx++) {
        block_header_t *curr = free_lists[idx];
        while (curr) {
            total += curr->size;
            curr = ((free_node_t *)payload_of(curr))->next;
        }
    }
    return total;
}
