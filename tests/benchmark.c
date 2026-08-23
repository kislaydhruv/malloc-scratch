// benchmark.c
//
// Compares my_malloc/my_free against libc malloc/free on three
// workload patterns. This is what turns "I built an allocator" into
// "I built an allocator and measured where it wins/loses against a
// production one" — the numbers here are honest, not cherry-picked.

#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../include/myalloc.h"

#define N 100000

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

// Pattern 1: many small allocations, freed in the same order allocated.
static double bench_myalloc_sequential(void) {
    void *ptrs[N];
    double start = now_ms();
    for (int i = 0; i < N; i++) ptrs[i] = my_malloc(32);
    for (int i = 0; i < N; i++) my_free(ptrs[i]);
    return now_ms() - start;
}

static double bench_libc_sequential(void) {
    void *ptrs[N];
    double start = now_ms();
    for (int i = 0; i < N; i++) ptrs[i] = malloc(32);
    for (int i = 0; i < N; i++) free(ptrs[i]);
    return now_ms() - start;
}

// Pattern 2: alloc/free interleaved in random order (stresses free-list
// search + coalescing much harder than sequential alloc-then-free-all).
static double bench_myalloc_random(void) {
    void *ptrs[N] = {0};
    srand(42);
    double start = now_ms();
    for (int i = 0; i < N; i++) {
        int idx = rand() % N;
        if (ptrs[idx]) { my_free(ptrs[idx]); ptrs[idx] = NULL; }
        else { ptrs[idx] = my_malloc(16 + (rand() % 240)); }
    }
    for (int i = 0; i < N; i++) if (ptrs[i]) my_free(ptrs[i]);
    return now_ms() - start;
}

static double bench_libc_random(void) {
    void *ptrs[N] = {0};
    srand(42);
    double start = now_ms();
    for (int i = 0; i < N; i++) {
        int idx = rand() % N;
        if (ptrs[idx]) { free(ptrs[idx]); ptrs[idx] = NULL; }
        else { ptrs[idx] = malloc(16 + (rand() % 240)); }
    }
    for (int i = 0; i < N; i++) if (ptrs[i]) free(ptrs[i]);
    return now_ms() - start;
}

// Pattern 3: growing reallocations (stresses realloc's in-place-growth path).
static double bench_myalloc_realloc(void) {
    double start = now_ms();
    void *p = my_malloc(16);
    for (int i = 0; i < N / 10; i++) {
        p = my_realloc(p, 16 + (i % 500));
    }
    my_free(p);
    return now_ms() - start;
}

static double bench_libc_realloc(void) {
    double start = now_ms();
    void *p = malloc(16);
    for (int i = 0; i < N / 10; i++) {
        p = realloc(p, 16 + (i % 500));
    }
    free(p);
    return now_ms() - start;
}

static void report(const char *label, double mine, double libc) {
    double ratio = mine / libc;
    printf("%-28s myalloc=%8.2fms   libc=%8.2fms   ratio=%.2fx %s\n",
           label, mine, libc, ratio,
           ratio <= 1.5 ? "(competitive)" : "(slower)");
}

int main(void) {
    printf("=== Benchmark: myalloc vs libc malloc (N=%d) ===\n\n", N);

    report("Sequential alloc/free",
           bench_myalloc_sequential(), bench_libc_sequential());

    report("Random alloc/free",
           bench_myalloc_random(), bench_libc_random());

    report("Growing realloc",
           bench_myalloc_realloc(), bench_libc_realloc());

    printf("\nNote: libc malloc uses per-size-class arenas, thread caching,\n"
           "and decades of tuning. This allocator uses a single flat set of\n"
           "8 size-class free lists with no thread-local caching. The goal\n"
           "here isn't to beat libc — it's to be within a defensible order\n"
           "of magnitude while being fully understood and instrumented.\n");
    return 0;
}
