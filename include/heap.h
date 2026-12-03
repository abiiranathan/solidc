/**
 * @file heap.h
 * @brief Generic binary heap / priority queue.
 *
 * A contiguous, array-backed binary heap. The element with the highest
 * priority is always at the root and can be inspected in O(1); insertion and
 * removal are O(log n). Building a heap from an existing array is O(n) via
 * Floyd's bottom-up heapify.
 *
 * Design goals
 * ------------
 * - **One allocation for storage** (plus one small scratch buffer) and zero
 *   per-element allocations.
 * - **Type-erased**: any trivially copyable element type works; the caller
 *   supplies the element size and a three-way comparator.
 * - **Min- or max-heap** without rewriting the comparator: pass
 *   @c max_heap = true to heap_create_ex().
 * - **Copy semantics**: elements are copied into the heap, so the caller's
 *   buffer only needs to live for the duration of the call. If an element
 *   owns heap memory, the caller still owns it and must release it after
 *   heap_pop()/heap_destroy().
 *
 * Ordering contract
 * -----------------
 * The comparator receives pointers to two stored elements and must return a
 * negative value when the first should be extracted before the second, zero
 * when they are equivalent, and a positive value otherwise (the same shape as
 * @c qsort's comparator). For a min-heap, `cmp(a, b) < 0` means @p a is the
 * higher priority element. The comparator must define a consistent ordering
 * for the lifetime of the heap; changing it while elements are stored is
 * undefined.
 *
 * Thread safety
 * -------------
 * A heap is not thread-safe. Concurrent operations, including a peek while
 * another thread pushes, must be synchronized by the caller. Distinct heaps
 * may be used concurrently.
 *
 * Example
 * -------
 * @code
 * static int cmp_int(const void* a, const void* b) {
 *     int x = *(const int*)a, y = *(const int*)b;
 *     return (x > y) - (x < y);
 * }
 *
 * heap_t* h = heap_create(sizeof(int), cmp_int);   // min-heap
 * for (int i = 0; i < 8; i++) heap_push(h, &i);
 *
 * int v;
 * while (heap_pop(h, &v)) printf("%d\n", v);       // 0 .. 7
 * heap_destroy(h);
 * @endcode
 */

#ifndef SOLIDC_HEAP_H
#define SOLIDC_HEAP_H

#include <stdbool.h>
#include <stddef.h>

#if defined(__cplusplus)
extern "C" {
#endif

/** Default capacity used when heap_create() is given no initial size. */
#define HEAP_DEFAULT_CAPACITY 16u

/** Growth factor denominator: capacity grows by 1.5x (cap + cap / 2). */
#define HEAP_GROW_DENOM 2u

/**
 * @brief Three-way comparison callback used to order heap elements.
 *
 * @param a Pointer to the first stored element.
 * @param b Pointer to the second stored element.
 * @return Negative if @p a has higher priority than @p b, zero if they are
 *         equivalent, positive if @p a has lower priority.
 *
 * @note The comparator must not modify either element or the heap.
 */
typedef int (*heap_cmp_fn)(const void* a, const void* b);

/** Opaque binary heap type. Create with heap_create()/heap_create_ex(). */
typedef struct heap heap_t;

/**
 * @brief Creates an empty min-heap.
 *
 * Equivalent to `heap_create_ex(elem_size, 0, cmp, false)`.
 *
 * @param elem_size Size in bytes of one element. Must be greater than zero.
 * @param cmp Three-way element comparator. Must not be NULL.
 * @return A new heap, or NULL on invalid arguments or allocation failure.
 *
 * @note Destroy with heap_destroy(). The heap copies elements by value.
 */
heap_t* heap_create(size_t elem_size, heap_cmp_fn cmp);

/**
 * @brief Creates an empty heap with explicit capacity and ordering.
 *
 * @param elem_size Size in bytes of one element. Must be greater than zero.
 * @param initial_capacity Initial slot count. Zero selects
 *        @c HEAP_DEFAULT_CAPACITY; other values are used as-is.
 * @param cmp Three-way element comparator. Must not be NULL.
 * @param max_heap When true, the element for which `cmp(a, b) > 0` is
 *        extracted first (a max-heap). When false, the smallest element is
 *        extracted first (a min-heap).
 * @return A new heap, or NULL on invalid arguments or allocation failure.
 *
 * @note Capacity is a performance hint only; the heap grows as needed.
 */
heap_t* heap_create_ex(size_t elem_size, size_t initial_capacity, heap_cmp_fn cmp, bool max_heap);

/**
 * @brief Creates a max-heap.
 *
 * Convenience wrapper for `heap_create_ex(elem_size, 0, cmp, true)`.
 *
 * @param elem_size Size in bytes of one element. Must be greater than zero.
 * @param cmp Three-way element comparator. Must not be NULL.
 * @return A new max-heap, or NULL on invalid arguments or allocation failure.
 */
heap_t* heap_create_max(size_t elem_size, heap_cmp_fn cmp);

/**
 * @brief Builds a heap from an existing array in O(n) time.
 *
 * Copies @p count elements into a new heap and heapifies them bottom-up with
 * Floyd's algorithm. The input array is not modified and may be released as
 * soon as this function returns.
 *
 * @param elem_size Size in bytes of one element. Must be greater than zero.
 * @param cmp Three-way element comparator. Must not be NULL.
 * @param elements Array of @p count elements. May be NULL only when
 *        @p count is zero.
 * @param count Number of elements to copy.
 * @param max_heap When true, build a max-heap; otherwise a min-heap.
 * @return A new heap, or NULL on invalid arguments or allocation failure.
 */
heap_t* heap_create_from(size_t elem_size, heap_cmp_fn cmp, const void* elements, size_t count,
                         bool max_heap);

/**
 * @brief Destroys a heap and releases its storage.
 *
 * @param h Heap to destroy. NULL is a safe no-op.
 *
 * @note This does not free memory owned by the stored elements themselves.
 */
void heap_destroy(heap_t* h);

/**
 * @brief Inserts a copy of an element.
 *
 * @param h Heap to insert into. Must not be NULL.
 * @param elem Pointer to the element to copy. Must not be NULL and must point
 *        to at least `elem_size` readable bytes. Pointing inside @p h's own
 *        storage is not supported.
 * @return true on success; false on NULL arguments or allocation failure
 *         while growing. On failure the heap is unchanged.
 *
 * @note O(log n) comparisons and element moves.
 */
bool heap_push(heap_t* h, const void* elem);

/**
 * @brief Removes the highest-priority element.
 *
 * @param h Heap to remove from. Must not be NULL.
 * @param out Optional destination for the removed element. May be NULL when
 *        the value is not needed. Otherwise it must point to at least
 *        `elem_size` writable bytes.
 * @return true if an element was removed; false if @p h is NULL or empty.
 *
 * @note O(log n) comparisons and element moves.
 */
bool heap_pop(heap_t* h, void* out);

/**
 * @brief Copies the highest-priority element without removing it.
 *
 * @param h Heap to inspect. Must not be NULL.
 * @param out Destination for the element. Must not be NULL and must point to
 *        at least `elem_size` writable bytes.
 * @return true if an element was copied; false if @p h is NULL, @p out is
 *         NULL, or the heap is empty.
 *
 * @note O(1).
 */
bool heap_peek(const heap_t* h, void* out);

/**
 * @brief Atomically pushes a new element and pops the highest-priority one.
 *
 * This is the classic `push` + `pop` pair with a useful fast path: when
 * @p elem already outranks the current root it is returned directly without
 * touching the heap. Otherwise the old root is returned and @p elem replaces
 * it in O(log n) time. The heap size never exceeds its previous size.
 *
 * @param h Heap to operate on. Must not be NULL.
 * @param elem Pointer to the element to insert. Must not be NULL.
 * @param out Optional destination for the removed element. May be NULL.
 * @return true on success; false on NULL arguments.
 * @note When the heap is empty, @p elem is copied to @p out and the heap stays
 *       empty.
 */
bool heap_pushpop(heap_t* h, const void* elem, void* out);

/**
 * @brief Replaces the highest-priority element with a new value.
 *
 * @param h Heap to modify. Must not be NULL.
 * @param elem Pointer to the replacement element. Must not be NULL.
 * @param out Optional destination for the old root. May be NULL.
 * @return true on success; false if @p h or @p elem is NULL, or the heap is
 *         empty.
 *
 * @note O(log n), or O(1) when the replacement is already the root.
 */
bool heap_replace(heap_t* h, const void* elem, void* out);

/**
 * @brief Ensures the heap can hold at least @p capacity elements.
 *
 * @param h Heap to reserve storage for. Must not be NULL.
 * @param capacity Requested slot count. Values below the current capacity are
 *        ignored.
 * @return true on success; false on NULL @p h or allocation failure. On
 *         failure the heap still owns its previous, valid storage.
 *
 * @note Amortized O(1) when growing geometrically; use this before a burst of
 *       pushes to avoid repeated reallocations.
 */
bool heap_reserve(heap_t* h, size_t capacity);

/**
 * @brief Removes all elements without releasing storage.
 *
 * @param h Heap to clear. NULL is a safe no-op.
 *
 * @note O(1). Element destructors are not invoked; release owned resources
 *       before clearing.
 */
void heap_clear(heap_t* h);

/**
 * @brief Returns the number of stored elements.
 *
 * @param h Heap to inspect.
 * @return Element count, or zero when @p h is NULL.
 */
size_t heap_size(const heap_t* h);

/**
 * @brief Returns the current storage capacity in elements.
 *
 * @param h Heap to inspect.
 * @return Capacity, or zero when @p h is NULL.
 */
size_t heap_capacity(const heap_t* h);

/**
 * @brief Reports whether the heap contains no elements.
 *
 * @param h Heap to inspect.
 * @return true when @p h is NULL or empty; false otherwise.
 */
bool heap_is_empty(const heap_t* h);

/**
 * @brief Returns a read-only view of the underlying heap array.
 *
 * The array satisfies the heap ordering property but is not fully sorted;
 * index 0 is the highest-priority element. The pointer is valid until the
 * next mutating operation or heap_destroy().
 *
 * @param h Heap to inspect.
 * @return Pointer to the first element, or NULL when @p h is NULL or empty.
 */
const void* heap_data(const heap_t* h);

#if defined(__cplusplus)
}
#endif

#endif /* SOLIDC_HEAP_H */
