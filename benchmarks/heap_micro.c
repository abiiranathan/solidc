/**
 * @file heap_micro.c
 * @brief Throughput micro-benchmark for the generic binary heap.
 *
 * Reports ns/op for push, pop, pushpop, and O(n) construction across element
 * sizes that exercise the small (`int`), medium (pointer-sized), and large
 * (cache-line) move paths. Run before/after src/heap.c changes.
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "../include/heap.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define N 500000

static uint64_t ns_now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static int cmp_u64(const void* a, const void* b) {
    const uint64_t x = *(const uint64_t*)a;
    const uint64_t y = *(const uint64_t*)b;
    return (x > y) - (x < y);
}

typedef struct {
    double push, pop, pushpop, build;
} Row;

static void bench_es(size_t es, Row* r) {
    unsigned char* elem = (unsigned char*)calloc(1, es);
    unsigned char* out = (unsigned char*)calloc(1, es);
    if (!elem || !out) exit(1);

    /* Fill the first 8 bytes with a varying key; the comparator reads it. */
    heap_t* h = heap_create(es, cmp_u64);
    if (!h) exit(1);

    uint64_t t0 = ns_now();
    for (size_t i = 0; i < N; i++) {
        memcpy(elem, &i, sizeof i);
        if (!heap_push(h, elem)) exit(1);
    }
    r->push = (double)(ns_now() - t0) / N;

    t0 = ns_now();
    for (size_t i = 0; i < N; i++) {
        if (!heap_pop(h, out)) exit(1);
    }
    r->pop = (double)(ns_now() - t0) / N;

    /* Refill so pushpop exercises a non-empty heap (all slow-path swaps). */
    for (size_t i = 0; i < N; i++) {
        memcpy(elem, &i, sizeof i);
        if (!heap_push(h, elem)) exit(1);
    }

    t0 = ns_now();
    for (size_t i = 0; i < N; i++) {
        uint64_t key = i ^ 0x5a5a5a5aull;
        memcpy(elem, &key, sizeof key);
        if (!heap_pushpop(h, elem, out)) exit(1);
    }
    r->pushpop = (double)(ns_now() - t0) / N;
    heap_destroy(h);

    unsigned char* array = (unsigned char*)malloc(N * es);
    if (!array) exit(1);
    for (size_t i = 0; i < N; i++) {
        uint64_t key = (i * 2654435761u) % N;
        memcpy(array + i * es, &key, sizeof key);
    }

    t0 = ns_now();
    h = heap_create_from(es, cmp_u64, array, N, false);
    r->build = (double)(ns_now() - t0) / N;
    if (!h) exit(1);

    free(array);
    free(elem);
    free(out);
    heap_destroy(h);
}

int main(void) {
    printf("heap micro-benchmarks (N=%d)\n\n", N);
    printf("%-10s %10s %10s %10s %10s\n", "elem B", "push", "pop", "pushpop", "build");
    const size_t sizes[] = {8, 64};
    for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        Row r = {0};
        bench_es(sizes[i], &r);
        printf("%-10zu %8.1fns %8.1fns %8.1fns %8.1fns\n", sizes[i], r.push, r.pop, r.pushpop,
               r.build);
    }
    return 0;
}
