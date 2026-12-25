/**
 * @file heap.c
 * @brief Implementation of the generic binary heap / priority queue.
 *
 * The heap is stored as a flat array using the usual implicit tree layout:
 * the children of slot @c i live at @c 2*i+1 and @c 2*i+2, and the parent of
 * slot @c i lives at @c (i-1)/2. This keeps every operation cache-friendly and
 * needs no node allocations.
 *
 * All moves go through a single `elem_size`-byte scratch buffer owned by the
 * heap. The heap is documented as not thread-safe, so reusing that buffer for
 * successive hole moves is safe and avoids both VLAs and per-operation malloc.
 */

#include "heap.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct heap {
    /** Flat element storage (implicit binary tree). */
    unsigned char* data;
    /** Reusable `elem_size`-byte scratch buffer for hole moves. */
    unsigned char* scratch;
    /** Number of live elements. */
    size_t size;
    /** Allocated slots in @c data. */
    size_t capacity;
    /** Bytes per element; never zero for a valid heap. */
    size_t elem_size;
    /** Caller-supplied ordering function. */
    heap_cmp_fn cmp;
    /** True when the comparator's positive direction has priority. */
    bool max_heap;
};

/** Byte address of element @p index. */
static inline unsigned char* heap_at(const heap_t* h, size_t index) {
    return h->data + index * h->elem_size;
}

/** True when @p a must be extracted before @p b. */
static inline bool heap_less(const heap_t* h, const void* a, const void* b) {
    const int order = h->cmp(a, b);
    return h->max_heap ? order > 0 : order < 0;
}

/**
 * Restores the heap property by moving the element at @p index toward the
 * root. The element is parked in the scratch buffer and parents are copied
 * down into the hole, so each level costs one element move instead of a
 * three-way swap.
 */
static void heap_sift_up(heap_t* h, size_t index, const void* value) {
    unsigned char* data = h->data;
    unsigned char* scratch = h->scratch;
    const size_t es = h->elem_size;
    const heap_cmp_fn cmp = h->cmp;
    const bool max_heap = h->max_heap;

    memcpy(scratch, value, es);
    while (index > 0) {
        const size_t parent = (index - 1) >> 1;
        unsigned char* pptr = data + parent * es;
        const int order = cmp(scratch, pptr);
        if (!(max_heap ? order > 0 : order < 0)) break;
        memcpy(data + index * es, pptr, es);
        index = parent;
    }
    memcpy(data + index * es, scratch, es);
}

/**
 * Restores the heap property by moving the element at @p index toward the
 * leaves, again moving children into a hole rather than swapping.
 */
static void heap_sift_down(heap_t* h, size_t index, const void* replacement) {
    unsigned char* data = h->data;
    unsigned char* scratch = h->scratch;
    const size_t es = h->elem_size;
    const size_t size = h->size;
    const heap_cmp_fn cmp = h->cmp;
    const bool max_heap = h->max_heap;

    memcpy(scratch, replacement, es);

    for (;;) {
        const size_t left = index * 2 + 1;
        if (left >= size) break;

        unsigned char* lptr = data + left * es;
        unsigned char* best = lptr;
        size_t best_idx = left;
        const size_t right = left + 1;
        if (right < size) {
            unsigned char* rptr = lptr + es;
            const int order = cmp(rptr, lptr);
            if (max_heap ? order > 0 : order < 0) {
                best = rptr;
                best_idx = right;
            }
        }

        const int order = cmp(best, scratch);
        if (!(max_heap ? order > 0 : order < 0)) break;
        memcpy(data + index * es, best, es);
        index = best_idx;
    }

    memcpy(data + index * es, scratch, es);
}

/** Grows storage to at least @p needed slots (1.5x geometric growth). */
static bool heap_grow(heap_t* h, size_t needed) {
    if (needed <= h->capacity) return true;
    if (h->capacity == SIZE_MAX) return false;

    size_t new_capacity = h->capacity + h->capacity / HEAP_GROW_DENOM + 1;
    if (new_capacity <= h->capacity) new_capacity = h->capacity + 1; /* overflow */
    if (new_capacity < needed) new_capacity = needed;

    return heap_reserve(h, new_capacity);
}

heap_t* heap_create_ex(size_t elem_size, size_t initial_capacity, heap_cmp_fn cmp, bool max_heap) {
    if (elem_size == 0 || cmp == NULL) return NULL;

    if (initial_capacity == 0) initial_capacity = HEAP_DEFAULT_CAPACITY;
    if (initial_capacity > SIZE_MAX / elem_size) return NULL;

    heap_t* h = (heap_t*)malloc(sizeof(*h));
    if (h == NULL) return NULL;

    h->data = (unsigned char*)malloc(initial_capacity * elem_size);
    h->scratch = (unsigned char*)malloc(elem_size);
    if (h->data == NULL || h->scratch == NULL) {
        free(h->data);
        free(h->scratch);
        free(h);
        return NULL;
    }

    h->size = 0;
    h->capacity = initial_capacity;
    h->elem_size = elem_size;
    h->cmp = cmp;
    h->max_heap = max_heap;
    return h;
}

heap_t* heap_create(size_t elem_size, heap_cmp_fn cmp) {
    return heap_create_ex(elem_size, 0, cmp, false);
}

heap_t* heap_create_max(size_t elem_size, heap_cmp_fn cmp) {
    return heap_create_ex(elem_size, 0, cmp, true);
}

heap_t* heap_create_from(size_t elem_size, heap_cmp_fn cmp, const void* elements, size_t count,
                         bool max_heap) {
    if (elem_size == 0 || cmp == NULL) return NULL;
    if (count > 0 && elements == NULL) return NULL;

    heap_t* h = heap_create_ex(elem_size, count, cmp, max_heap);
    if (h == NULL) return NULL;

    if (count > 0) {
        memcpy(h->data, elements, count * elem_size);
        h->size = count;

        /* Floyd's bottom-up heapify: leaves are already valid heaps. */
        for (size_t i = count / 2; i > 0;) {
            --i;
            heap_sift_down(h, i, heap_at(h, i));
        }
    }
    return h;
}

void heap_destroy(heap_t* h) {
    if (h == NULL) return;
    free(h->data);
    free(h->scratch);
    free(h);
}

bool heap_reserve(heap_t* h, size_t capacity) {
    if (h == NULL) return false;
    if (capacity <= h->capacity) return true;
    if (capacity > SIZE_MAX / h->elem_size) return false;

    unsigned char* data = (unsigned char*)realloc(h->data, capacity * h->elem_size);
    if (data == NULL) return false;

    h->data = data;
    h->capacity = capacity;
    return true;
}

bool heap_push(heap_t* h, const void* elem) {
    if (h == NULL || elem == NULL) return false;

    if (h->size == h->capacity && !heap_grow(h, h->size + 1)) return false;

    ++h->size;
    heap_sift_up(h, h->size - 1, elem);
    return true;
}

bool heap_pop(heap_t* h, void* out) {
    if (h == NULL || h->size == 0) return false;

    if (out != NULL) memcpy(out, h->data, h->elem_size);

    --h->size;
    if (h->size > 0) {
        heap_sift_down(h, 0, heap_at(h, h->size));
    }
    return true;
}

bool heap_peek(const heap_t* h, void* out) {
    if (h == NULL || out == NULL || h->size == 0) return false;
    memcpy(out, h->data, h->elem_size);
    return true;
}

bool heap_pushpop(heap_t* h, const void* elem, void* out) {
    if (h == NULL || elem == NULL) return false;

    if (h->size == 0) {
        if (out != NULL) memcpy(out, elem, h->elem_size);
        return true;
    }

    if (heap_less(h, elem, h->data)) {
        /* The newcomer outranks the root: return it without touching the heap. */
        if (out != NULL) memcpy(out, elem, h->elem_size);
        return true;
    }

    if (out != NULL) memcpy(out, h->data, h->elem_size);
    heap_sift_down(h, 0, elem);
    return true;
}

bool heap_replace(heap_t* h, const void* elem, void* out) {
    if (h == NULL || elem == NULL || h->size == 0) return false;

    if (out != NULL) memcpy(out, h->data, h->elem_size);
    heap_sift_down(h, 0, elem);
    return true;
}

void heap_clear(heap_t* h) {
    if (h != NULL) h->size = 0;
}

size_t heap_size(const heap_t* h) { return h != NULL ? h->size : 0; }

size_t heap_capacity(const heap_t* h) { return h != NULL ? h->capacity : 0; }

bool heap_is_empty(const heap_t* h) { return h == NULL || h->size == 0; }

const void* heap_data(const heap_t* h) {
    if (h == NULL || h->size == 0) return NULL;
    return h->data;
}
