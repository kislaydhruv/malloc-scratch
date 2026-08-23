# myalloc — a memory allocator from scratch

A `malloc`/`free`/`realloc` implementation built to understand what the
standard library allocator actually does underneath the abstraction —
not just to have a working allocator, but to reason correctly about
heap layout, fragmentation, alignment, and pointer safety at the byte
level, and to know exactly where it wins and loses against libc.

## What's implemented

- **`src/bump_alloc.c`** — the simplest possible allocator (grow-only,
  never frees). Built first to validate the `sbrk`-based plumbing
  before adding any real complexity.
- **`src/myalloc.c`** — the full allocator:
  - `my_malloc` — first-fit search over **segregated free lists**
    (8 size-class buckets), falling back to `sbrk` when nothing fits
  - `my_free` — marks a block free and **coalesces** with adjacent
    free blocks in both directions (boundary tags)
  - `my_realloc` — grows **in place** by absorbing the next physical
    block when it's free and big enough; falls back to malloc+copy+free
    only when it genuinely has to
  - **Block splitting** — oversized free blocks are carved down to
    size, with the leftover reinserted into the right size class
  - **Guaranteed 16-byte alignment** on every returned pointer

## Design decisions (and why)

**Boundary tags (header + footer).**
Each block stores its size both before (header) and after (footer) the
payload, so `free()` can find the block physically *before* the one
being freed in O(1) — jump back one footer, read its size, jump back to
its header — without a separate address-ordered index. Classic
technique from CS:APP's malloc lab. Cost: 8 extra bytes/block overhead
in exchange for O(1) backward coalescing instead of an O(n) heap scan.

**Segregated free lists (8 size classes), not one flat list.**
A single free list makes every `malloc` search *all* free blocks
regardless of size. Splitting into classes (≤32, ≤64, ≤128, ≤256,
≤512, ≤1024, ≤2048, catch-all) means malloc only searches lists at or
above the size it needs, so lookup cost scales with "free blocks near
my size" instead of "all free blocks on the heap." The trade-off: 8
list heads instead of 1, and a block's class must be recomputed
correctly on both insert and remove (this is exactly the kind of
bookkeeping that's easy to get subtly wrong — see the bug section below).

**First-fit within a class, not best-fit.**
First-fit is O(1) amortized better and simpler to reason about; best-fit
reduces fragmentation slightly but costs a full scan every time. Given
segregation already narrows the search space significantly, first-fit
within a class was the right complexity/benefit call.

**16-byte alignment via total-block-size rounding.**
Rather than aligning the payload pointer directly, every block's
*total* size (header+payload+footer) is rounded up to a multiple of 16.
Since each block's header address = previous header address + previous
block's total size, this means if the very first block is 16-aligned
(true in practice — `sbrk`'s starting break is page-aligned), every
subsequent header — and therefore every payload pointer — stays
16-aligned automatically, with no per-allocation alignment patching
needed. Verified for sizes 1–1000 bytes in `test_alignment`.

**In-place realloc growth.**
`realloc` checks whether the next physical block is free and, combined
with the current block, big enough to satisfy the new size. If so, it
absorbs it directly (same coalescing machinery as `free`) instead of
doing malloc+memcpy+free. This avoids an unnecessary copy in the common
case of "grow a buffer that has free space right after it" — which is
also why the realloc benchmark below comes out *faster* than libc.

**Free-list pointers stored inside the free block's own payload.**
A free block's memory isn't being used by anyone, so its first 16 bytes
double as `next`/`prev` pointers for its size class's list. This is why
`MIN_PAYLOAD` (16 bytes) exists — every block must be large enough to
hold those two pointers if it later becomes free.

## A real bug this project caught (via AddressSanitizer)

Early version of `my_free`'s backward-coalescing path called
`free_list_remove()` on the block currently being freed — but that
block hadn't been inserted into any free list yet, so its "free-list
pointers" were uninitialized garbage. ASan caught this immediately as
a SEGV with a stack trace pointing at the exact line. Fixed by making
free-list membership explicit: only blocks *already in a list* get
removed before a merge; the block actively being freed is only ever
inserted, once, at the very end of `my_free`. This is the reason the
whole project is validated under `-fsanitize=address` rather than just
"compiles and runs once."

## Benchmark: myalloc vs. libc malloc (N=100,000 operations)

```
Sequential alloc/free        myalloc=  39.65ms   libc=   3.27ms   ratio=12.14x (slower)
Random alloc/free            myalloc=  21.42ms   libc=  21.14ms   ratio=1.01x (competitive)
Growing realloc              myalloc=   0.02ms   libc=   0.06ms   ratio=0.39x (faster)
```

**Read honestly, not cherry-picked:**
- **Sequential (12x slower):** allocating 100k blocks *then* freeing all
  of them means every single allocation extends the heap via `sbrk` —
  nothing gets reused until the free phase at the very end. libc's
  per-thread arenas and size-class caching avoid this cost; this
  allocator pays full heap-growth cost 100,000 times in a row. This is
  the allocator's clearest weak point and an honest one to name in an
  interview.
- **Random alloc/free (competitive, 1.01x):** this is the realistic
  workload — allocate and free in mixed order, forcing real reuse via
  the free list. Segregated classes + coalescing keep this essentially
  tied with libc.
- **Realloc (faster, 0.39x):** in-place growth avoids a copy that
  general-purpose reallocators sometimes can't avoid, so this allocator
  wins here specifically *because* of the coalescing-based growth path.

Run it yourself: `make bench`. Numbers vary somewhat run-to-run (system
noise, background load) — the relative ordering (sequential worst,
random competitive, realloc fastest) is the consistent, meaningful
result, not the exact millisecond values.

## Known limitations (by design, not oversights)

- No thread safety (single-threaded only) — real allocators use
  per-thread arenas or locking, deliberately out of scope here
- No thread-local caching (this is most of why libc wins on the
  sequential benchmark)
- Segregated classes are fixed thresholds, not dynamically tuned

## Building and testing

```
make test-asan   # full test suite under AddressSanitizer
make demo        # visual walkthrough of coalescing in action
make bench       # benchmark vs libc malloc
make bump        # the step-1 baseline allocator
```

## Test coverage (8 tests, all passing under ASan)

- Basic alloc/free round-trip + data integrity
- Reuse of a freed block by a same-size allocation (no unnecessary heap growth)
- Coalescing: freeing two adjacent blocks merges them; a subsequent
  allocation needing the combined space succeeds without heap growth
- Splitting: a large freed block, partially reused, leaves a valid
  remainder in the correct size class rather than wasting the excess
- **Alignment:** every payload pointer, across 9 different request
  sizes (1 to 1000 bytes), is verified 16-byte aligned
- **In-place realloc growth:** growing into free space right after a
  block doesn't move the pointer, doesn't grow the heap, and preserves
  data
- **Realloc fallback:** when in-place growth isn't possible, data still
  survives the malloc+copy+free path correctly
