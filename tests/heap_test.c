/**
 * @file heap_test.c
 * @brief Functional, edge-case, and randomized tests for heap.h.
 */

#include "../include/heap.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEST_ASSERT(cond, fmt, ...)                                                              \
    do {                                                                                         \
        if (!(cond)) {                                                                           \
            fprintf(stderr, "Test failed: %s:%d: " fmt "\n", __FILE__, __LINE__, ##__VA_ARGS__); \
            exit(1);                                                                             \
        }                                                                                        \
    } while (0)

static int cmp_int(const void* a, const void* b) {
    const int x = *(const int*)a;
    const int y = *(const int*)b;
    return (x > y) - (x < y);
}

static int cmp_int_reverse(const void* a, const void* b) { return cmp_int(b, a); }

typedef struct {
    int key;
    char payload[128];
} Record;

static int cmp_record(const void* a, const void* b) {
    const Record* x = (const Record*)a;
    const Record* y = (const Record*)b;
    return (x->key > y->key) - (x->key < y->key);
}

static void test_create_and_accessors(void) {
    heap_t* h = heap_create(sizeof(int), cmp_int);
    TEST_ASSERT(h != NULL, "heap_create failed");
    TEST_ASSERT(heap_size(h) == 0, "new heap should be empty");
    TEST_ASSERT(heap_is_empty(h), "new heap should report empty");
    TEST_ASSERT(heap_capacity(h) >= HEAP_DEFAULT_CAPACITY, "default capacity too small");
    TEST_ASSERT(heap_data(h) == NULL, "empty heap has no data view");

    int v = 0;
    TEST_ASSERT(!heap_peek(h, &v), "peek on empty heap should fail");
    TEST_ASSERT(!heap_pop(h, &v), "pop on empty heap should fail");
    TEST_ASSERT(!heap_push(h, NULL), "push(NULL) should fail");
    TEST_ASSERT(!heap_replace(h, &v, NULL), "replace on empty heap should fail");

    heap_clear(NULL);
    heap_destroy(NULL);
    TEST_ASSERT(heap_size(NULL) == 0, "size(NULL) should be zero");
    TEST_ASSERT(heap_capacity(NULL) == 0, "capacity(NULL) should be zero");
    TEST_ASSERT(heap_is_empty(NULL), "is_empty(NULL) should be true");
    TEST_ASSERT(heap_data(NULL) == NULL, "data(NULL) should be NULL");
    TEST_ASSERT(!heap_push(NULL, &v), "push(NULL heap) should fail");
    TEST_ASSERT(!heap_pop(NULL, &v), "pop(NULL heap) should fail");
    TEST_ASSERT(!heap_peek(NULL, &v), "peek(NULL heap) should fail");

    heap_destroy(h);
}

static void test_invalid_create(void) {
    TEST_ASSERT(heap_create(0, cmp_int) == NULL, "zero element size should fail");
    TEST_ASSERT(heap_create(sizeof(int), NULL) == NULL, "NULL comparator should fail");
    TEST_ASSERT(heap_create_ex(sizeof(int), 0, NULL, false) == NULL, "NULL comparator should fail");
    TEST_ASSERT(heap_create_from(sizeof(int), NULL, NULL, 0, false) == NULL,
                "NULL comparator should fail");
    TEST_ASSERT(heap_create_from(sizeof(int), cmp_int, NULL, 1, false) == NULL,
                "NULL elements should fail");
    TEST_ASSERT(heap_create_from(0, cmp_int, NULL, 0, false) == NULL,
                "zero element size should fail");
}

static void test_min_heap_sort(void) {
    enum { N = 512 };
    heap_t* h = heap_create(sizeof(int), cmp_int);
    TEST_ASSERT(h != NULL, "create failed");

    /* Deterministic pseudo-random insert order with duplicates. */
    unsigned state = 0x12345678u;
    for (int i = 0; i < N; i++) {
        state = state * 1664525u + 1013904223u;
        int v = (int)(state >> 16) % 97;
        TEST_ASSERT(heap_push(h, &v), "push failed at %d", i);
    }
    TEST_ASSERT(heap_size(h) == N, "size mismatch after pushes");

    const void* raw = heap_data(h);
    TEST_ASSERT(raw != NULL, "non-empty heap should expose data");
    for (size_t i = 1; i < heap_size(h); i++) {
        const int child = ((const int*)raw)[i];
        const int parent = ((const int*)raw)[(i - 1) / 2];
        TEST_ASSERT(parent <= child, "heap property violated at %zu", i);
    }

    int previous = -1;
    for (int i = 0; i < N; i++) {
        int out = -1;
        TEST_ASSERT(heap_pop(h, &out), "pop failed at %d", i);
        TEST_ASSERT(out >= previous, "pop out of order at %d: %d < %d", i, out, previous);
        previous = out;
    }
    TEST_ASSERT(heap_is_empty(h), "heap should be empty after draining");
    heap_destroy(h);
}

static void test_max_heap(void) {
    enum { N = 128 };
    heap_t* h = heap_create_max(sizeof(int), cmp_int);
    TEST_ASSERT(h != NULL, "create_max failed");

    for (int i = 0; i < N; i++) {
        int v = i * 3 - 40;
        TEST_ASSERT(heap_push(h, &v), "push failed");
    }

    int previous = 0x7fffffff;
    for (int i = 0; i < N; i++) {
        int out = 0;
        TEST_ASSERT(heap_pop(h, &out), "pop failed");
        TEST_ASSERT(out <= previous, "max-heap pop out of order: %d > %d", out, previous);
        previous = out;
    }
    heap_destroy(h);

    /* create_ex + inverted comparator must also behave as a max-heap. */
    h = heap_create_ex(sizeof(int), 2, cmp_int_reverse, true);
    TEST_ASSERT(h != NULL, "create_ex failed");
    for (int i = 0; i < 32; i++) {
        int v = i;
        TEST_ASSERT(heap_push(h, &v), "push failed");
    }
    int out = 0;
    TEST_ASSERT(heap_peek(h, &out) && out == 0, "inverted comparator max root mismatch (got %d)",
                out);
    heap_destroy(h);
}

static void test_peek_and_reserve(void) {
    heap_t* h = heap_create_ex(sizeof(int), 1, cmp_int, false);
    TEST_ASSERT(h != NULL, "create_ex failed");

    TEST_ASSERT(heap_reserve(h, 1000), "reserve failed");
    TEST_ASSERT(heap_capacity(h) >= 1000, "capacity did not grow");
    TEST_ASSERT(heap_reserve(h, 10), "shrinking reserve should be a no-op success");
    TEST_ASSERT(heap_capacity(h) >= 1000, "reserve shrank capacity");

    int values[] = {9, 2, 7, 2, 1};
    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
        TEST_ASSERT(heap_push(h, &values[i]), "push failed");
    }

    int top = 0;
    TEST_ASSERT(heap_peek(h, &top), "peek failed");
    TEST_ASSERT(top == 1, "peek should see minimum, got %d", top);
    TEST_ASSERT(heap_size(h) == 5, "peek must not remove");

    TEST_ASSERT(!heap_peek(h, NULL), "peek(NULL out) should fail");

    heap_clear(h);
    TEST_ASSERT(heap_size(h) == 0, "clear did not reset size");
    TEST_ASSERT(heap_capacity(h) >= 1000, "clear must keep storage");
    TEST_ASSERT(heap_data(h) == NULL, "cleared heap has no data view");
    heap_destroy(h);
}

static void test_pushpop_and_replace(void) {
    heap_t* h = heap_create(sizeof(int), cmp_int);
    TEST_ASSERT(h != NULL, "create failed");

    int out = 0;
    int v = 42;
    TEST_ASSERT(heap_pushpop(h, &v, &out), "pushpop on empty failed");
    TEST_ASSERT(out == 42 && heap_is_empty(h),
                "pushpop on empty should return input and stay empty");

    for (int i = 0; i < 16; i++) {
        v = i;
        TEST_ASSERT(heap_push(h, &v), "push failed");
    }

    /* Newcomer outranks the root: return it, keep the heap unchanged. */
    v = -10;
    TEST_ASSERT(heap_pushpop(h, &v, &out), "pushpop (higher priority) failed");
    TEST_ASSERT(out == -10, "pushpop should return higher-priority newcomer, got %d", out);
    int top = 0;
    TEST_ASSERT(heap_peek(h, &top) && top == 0, "heap should be unchanged after fast pushpop");

    /* Newcomer does not outrank the root: return old root, insert newcomer. */
    v = 1000;
    TEST_ASSERT(heap_pushpop(h, &v, &out), "pushpop (lower priority) failed");
    TEST_ASSERT(out == 0, "pushpop should return old root, got %d", out);
    TEST_ASSERT(heap_peek(h, &top) && top == 1, "new root should be 1, got %d", top);
    TEST_ASSERT(heap_size(h) == 16, "pushpop must preserve size");

    /* Replace keeps size and fixes the ordering property. */
    v = 5000;
    TEST_ASSERT(heap_replace(h, &v, &out), "replace failed");
    TEST_ASSERT(out == 1, "replace should return old root, got %d", out);
    TEST_ASSERT(heap_peek(h, &top) && top == 2, "new root should be 2, got %d", top);
    TEST_ASSERT(heap_size(h) == 16, "replace must not change size");

    TEST_ASSERT(!heap_replace(h, NULL, &out), "replace(NULL elem) should fail");
    TEST_ASSERT(!heap_pushpop(h, NULL, &out), "pushpop(NULL elem) should fail");

    /* NULL output is allowed for both operations. */
    v = 6000;
    TEST_ASSERT(heap_replace(h, &v, NULL), "replace with NULL out failed");
    TEST_ASSERT(heap_pushpop(h, &v, NULL), "pushpop with NULL out failed");
    heap_destroy(h);
}

static void test_create_from(void) {
    int values[] = {7, 1, 9, 3, 5, 3, 0, 8, 2, 6};
    enum { N = sizeof(values) / sizeof(values[0]) };

    heap_t* h = heap_create_from(sizeof(int), cmp_int, values, N, false);
    TEST_ASSERT(h != NULL, "heap_create_from failed");
    TEST_ASSERT(heap_size(h) == N, "heapified size mismatch");

    int previous = -1;
    for (int i = 0; i < N; i++) {
        int out = -1;
        TEST_ASSERT(heap_pop(h, &out), "pop failed");
        TEST_ASSERT(out >= previous, "heapify produced bad order at %d", i);
        previous = out;
    }
    heap_destroy(h);

    /* Empty input is valid and produces an empty heap. */
    h = heap_create_from(sizeof(int), cmp_int, NULL, 0, true);
    TEST_ASSERT(h != NULL && heap_is_empty(h), "empty heap_create_from failed");
    heap_destroy(h);
}

static void test_large_elements(void) {
    enum { N = 64 };
    Record records[N];
    heap_t* h = heap_create(sizeof(Record), cmp_record);
    TEST_ASSERT(h != NULL, "create failed");

    for (int i = 0; i < N; i++) {
        records[i].key = (i * 37) % N;
        memset(records[i].payload, (unsigned char)(records[i].key + 1), sizeof records[i].payload);
        TEST_ASSERT(heap_push(h, &records[i]), "push failed");
    }

    int previous = -1;
    for (int i = 0; i < N; i++) {
        Record out;
        memset(&out, 0, sizeof out);
        TEST_ASSERT(heap_pop(h, &out), "pop failed");
        TEST_ASSERT(out.key >= previous, "record order mismatch at %d", i);
        TEST_ASSERT((unsigned char)out.payload[0] == (unsigned char)(out.key + 1),
                    "record payload corrupted at %d", i);
        previous = out.key;
    }
    heap_destroy(h);
}

static void test_stress(void) {
    enum { N = 20000 };
    int* values = (int*)malloc(N * sizeof(int));
    TEST_ASSERT(values != NULL, "malloc failed");
    heap_t* h = heap_create(sizeof(int), cmp_int);
    TEST_ASSERT(h != NULL, "create failed");

    unsigned state = 0xdeadbeefu;
    for (int i = 0; i < N; i++) {
        state = state * 1103515245u + 12345u;
        values[i] = (int)(state >> 8);
        TEST_ASSERT(heap_push(h, &values[i]), "push failed at %d", i);
    }

    for (int i = 0; i < N; i++) {
        int out = 0;
        TEST_ASSERT(heap_pop(h, &out), "pop failed at %d", i);
        values[i] = out;
    }
    for (int i = 1; i < N; i++) {
        TEST_ASSERT(values[i - 1] <= values[i], "stress order mismatch at %d", i);
    }

    free(values);
    heap_destroy(h);
}

int main(void) {
    test_create_and_accessors();
    test_invalid_create();
    test_min_heap_sort();
    test_max_heap();
    test_peek_and_reserve();
    test_pushpop_and_replace();
    test_create_from();
    test_large_elements();
    test_stress();
    puts("heap tests passed");
    return 0;
}
