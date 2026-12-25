/**
 * @file map.h
 * @brief Generic hash map implementation with customizable hashing and load balancing.
 */

#ifndef SOLIDC_MAP_H
#define SOLIDC_MAP_H

#include "./cmp.h"

#include <float.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

// Allow user to customize initial map size and load factor threshold
#ifndef INITIAL_MAP_SIZE
#define INITIAL_MAP_SIZE (size_t)16
#endif

#ifndef LOAD_FACTOR_THRESHOLD
#define LOAD_FACTOR_THRESHOLD (double)0.75
#endif

// Define alignment for cache line optimization
#define CACHE_LINE_SIZE 64

// Cross-platform prefetch macros
#if defined(__GNUC__) || defined(__clang__)
#define PREFETCH_READ(addr)  __builtin_prefetch((addr), 0, 3)
#define PREFETCH_WRITE(addr) __builtin_prefetch((addr), 1, 3)
#elif defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))
#include <intrin.h>
#define PREFETCH_READ(addr)  _mm_prefetch((char*)(addr), _MM_HINT_T0)
#define PREFETCH_WRITE(addr) _mm_prefetch((char*)(addr), _MM_HINT_T0)
#elif defined(__has_builtin)
#if __has_builtin(__builtin_prefetch)
#define PREFETCH_READ(addr)  __builtin_prefetch((addr), 0, 3)
#define PREFETCH_WRITE(addr) __builtin_prefetch((addr), 1, 3)
#else
#define PREFETCH_READ(addr)  ((void)0)
#define PREFETCH_WRITE(addr) ((void)0)
#endif
#else
#define PREFETCH_READ(addr)  ((void)0)
#define PREFETCH_WRITE(addr) ((void)0)
#endif

typedef size_t (*HashFunction)(const void* key, size_t size);
typedef bool (*KeyCmpFunction)(const void* key1, const void* key2);
typedef void (*KeyFreeFunction)(void* key);
typedef void (*ValueFreeFunction)(void* value);

/** Known built-in key comparator kinds used to inline the comparison. */
enum MapKeyCompareKind {
    MAP_KEY_COMPARE_DEFAULT = 0, /**< Use the key_compare function pointer. */
    MAP_KEY_COMPARE_INT = 1,     /**< key_compare_int() semantics. */
    MAP_KEY_COMPARE_FLOAT = 2,   /**< key_compare_float() semantics. */
    MAP_KEY_COMPARE_DOUBLE = 3,  /**< key_compare_double() semantics. */
    MAP_KEY_COMPARE_STR = 4,     /**< key_compare_char_ptr() semantics. */
};

typedef struct {
    size_t initial_capacity;       // Initial size of the map. If zero, the default size
                                   // is used.
    KeyCmpFunction key_compare;    // Required: Key comparison function
    KeyFreeFunction key_free;      // Optional: Key cleanup function. Default is free from libc.
    ValueFreeFunction value_free;  // Optional: Value cleanup function. Default is
                                   // free from libc.
    float max_load_factor;         // Optional: When to resize (default 0.75)
    HashFunction hash_func;        // Optional: Custom hash function
    uint8_t key_compare_kind;      // Optional: one of MapKeyCompareKind (0 = generic)
} MapConfig;

#define MapConfigInt \
    (&(MapConfig){.key_compare = key_compare_int, .key_compare_kind = MAP_KEY_COMPARE_INT})
#define MapConfigFloat \
    (&(MapConfig){.key_compare = key_compare_float, .key_compare_kind = MAP_KEY_COMPARE_FLOAT})
#define MapConfigDouble \
    (&(MapConfig){.key_compare = key_compare_double, .key_compare_kind = MAP_KEY_COMPARE_DOUBLE})
#define MapConfigStr \
    (&(MapConfig){.key_compare = key_compare_char_ptr, .key_compare_kind = MAP_KEY_COMPARE_STR})

// Generic map implementation using xxhash as the hash function.
typedef struct hash_map HashMap;

/**
 * @brief Creates a new hash map.
 *
 * @param config Map configuration. @c key_compare is required; the remaining
 *        fields are optional and fall back to their documented defaults.
 * @return A new map, or NULL on invalid configuration or allocation failure.
 *
 * @note Destroy with map_destroy(). Keys and values are stored by pointer;
 *       see the ownership contract on map_set().
 */
HashMap* map_create(const MapConfig* config);

/**
 * @brief Destroys a map and releases its internal storage.
 *
 * If @c key_free/value_free callbacks were configured they are invoked for
 * every stored entry; otherwise the caller retains ownership.
 *
 * @param m Map to destroy. NULL is a safe no-op.
 */
void map_destroy(HashMap* m);

/**
 * @brief Inserts or updates a key-value pair.
 *
 * This is idempotent. Returns true on success and false on failure.
 *
 * OWNERSHIP & LIFETIME CONTRACT (critical):
 *   - The map stores @p key BY POINTER.  The pointed-to key must remain
 *     valid and UNMODIFIED for as long as the entry lives, because both
 *     the hash on resize and every equality probe re-read its contents.
 *     Passing `&local_var` whose value changes between calls aliases all
 *     previously inserted entries (they share one address) and degrades
 *     the table into duplicate-key chains — measured 500x slowdown at
 *     N=200k in benchmarks.  Use stable storage (heap, static, or a
 *     container that outlives the map).
 *   - If key_free/value_free are configured they take ownership of the
 *     stored pointers; otherwise the caller retains ownership.
 *
 * @param m Map to modify. Must not be NULL.
 * @param key Key pointer; must stay alive and immutable while stored.
 * @param key_len Number of bytes to hash/compare from @p key. All keys in one
 *        map must use a consistent length for logically equal keys.
 * @param value Value pointer to associate with @p key.
 * @return true on success; false on NULL arguments or allocation failure.
 */
bool map_set(HashMap* m, void* key, size_t key_len, void* value);

/**
 * @brief Thread-safe variant of map_set() that locks the whole operation.
 *
 * @param m Map to modify. Must not be NULL.
 * @param key Key pointer; see the map_set() lifetime contract.
 * @param key_len Bytes to hash/compare from @p key.
 * @param value Value pointer to associate with @p key.
 * @return true on success; false on invalid arguments or allocation failure.
 */
bool map_set_safe(HashMap* m, void* key, size_t key_len, void* value);

/**
 * @brief Looks up a key without locking.
 *
 * @param m Map to search. Must not be NULL.
 * @param key Key pointer to compare.
 * @param key_len Bytes to hash/compare from @p key.
 * @return The stored value pointer, or NULL when the key is absent.
 *
 * @note Not safe to race with map_set()/map_remove() on the same map.
 */
void* map_get(HashMap* m, void* key, size_t key_len);

/**
 * @brief Thread-safe variant of map_get() that locks the whole operation.
 *
 * @param m Map to search. Must not be NULL.
 * @param key Key pointer to compare.
 * @param key_len Bytes to hash/compare from @p key.
 * @return The stored value pointer, or NULL when the key is absent.
 */
void* map_get_safe(HashMap* m, void* key, size_t key_len);

/**
 * @brief Removes a key without locking.
 *
 * @param m Map to modify. Must not be NULL.
 * @param key Key pointer to remove.
 * @param key_len Bytes to hash/compare from @p key.
 * @return true if the key was found and removed; false otherwise.
 *
 * @note If configured, key_free/value_free run for the removed entry.
 */
bool map_remove(HashMap* m, void* key, size_t key_len);

/**
 * @brief Thread-safe variant of map_remove() that locks the whole operation.
 *
 * @param m Map to modify. Must not be NULL.
 * @param key Key pointer to remove.
 * @param key_len Bytes to hash/compare from @p key.
 * @return true if the key was found and removed; false otherwise.
 */
bool map_remove_safe(HashMap* m, void* key, size_t key_len);

/** Iterator state for walking a map. Treat fields as private. */
typedef struct {
    HashMap* map; /**< Map being iterated. */
    size_t index; /**< Current internal slot. */
} map_iterator;

/**
 * @brief Creates an iterator positioned before the first entry.
 *
 * @param m Map to iterate. Must not be NULL.
 * @return An iterator suitable for repeated map_next() calls.
 */
map_iterator map_iter(HashMap* m);

/**
 * @brief Advances to the next stored entry.
 *
 * @param it Iterator previously returned by map_iter().
 * @param key Optional output receiving the stored key pointer.
 * @param value Optional output receiving the stored value pointer.
 * @return true when an entry was produced; false at end of iteration or on
 *         invalid arguments.
 */
bool map_next(map_iterator* it, void** key, void** value);

/**
 * @brief Returns the number of key-value pairs in the map.
 *
 * @param m Map to inspect.
 * @return Entry count, or zero when @p m is NULL.
 */
size_t map_length(HashMap* m);

/**
 * @brief Returns the current slot capacity of the map.
 *
 * @param m Map to inspect.
 * @return Slot count, or zero when @p m is NULL.
 */
size_t map_capacity(HashMap* m);

static inline bool key_compare_int(const void* a, const void* b) {
    return a && b && *(const int*)a == *(const int*)b;
}

static inline bool key_compare_char_ptr(const void* a, const void* b) {
    return a && b && strcmp((const char*)a, (const char*)b) == 0;
}

static inline bool key_compare_float(const void* a, const void* b) {
    return a && b &&
           cmp_float(*(const float*)a, *(const float*)b,
                     (cmp_config_t){.mode = CMP_RELATIVE, .epsilon = FLT_EPSILON, .ulps = 4});
}

static inline bool key_compare_double(const void* a, const void* b) {
    return a && b &&
           cmp_double(*(const double*)a, *(const double*)b,
                      (cmp_config_t){.mode = CMP_RELATIVE, .epsilon = DBL_EPSILON, .ulps = 4});
}

#if defined(__cplusplus)
}
#endif

#endif /* SOLIDC_MAP_H */
