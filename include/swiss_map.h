/**
 * @file swiss_map.h
 * @brief Swiss table hash map (SIMD group probing) — experimental sibling
 *        of HashMap in map.h, sharing its semantics and ownership contract.
 *
 * Design (abseil-style flat table, simplified):
 *   - Power-of-two capacity, always a multiple of 16.
 *   - One control byte per slot: 0x80 = empty, 0xFE = tombstone,
 *     otherwise bits 0..6 of the hash ("H2").  A 16-byte SIMD group
 *     scan tests 16 slots per probe step; an extra mirrored group at
 *     the end of the array removes wraparound branches.
 *   - H1 = hash >> 7 selects the starting group; groups are visited in
 *     a triangular stride so long probe chains still terminate.
 *   - Deletion leaves a tombstone; when tombstone pressure builds the
 *     table rehashes in place instead of growing.
 *
 * The public contract (pointer-stored keys, key_len consistency,
 * optional free callbacks) matches map.h exactly — see the ownership
 * note on map_set().
 */

#ifndef SOLIDC_SWISS_MAP_H
#define SOLIDC_SWISS_MAP_H

#include "./map.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct swiss_map SwissMap;

/** Configuration for swiss_create(). Mirrors MapConfig in map.h. */
typedef struct {
    size_t initial_capacity;      /**< Initial slot count; 0 selects a default. */
    KeyCmpFunction key_compare;   /**< Required: key equality callback. */
    KeyFreeFunction key_free;     /**< Optional: key destructor (NULL = caller owns). */
    ValueFreeFunction value_free; /**< Optional: value destructor (NULL = caller owns). */
    float max_load_factor;        /**< Optional, clamped to (0.1, 0.875]. */
    HashFunction hash_func;       /**< Optional, defaults to xxhash3/small-key identity. */
} SwissConfig;

/** @brief Ready-made configuration for integer keys. */
#define SwissConfigInt    (&(SwissConfig){.key_compare = key_compare_int})
/** @brief Ready-made configuration for float keys. */
#define SwissConfigFloat  (&(SwissConfig){.key_compare = key_compare_float})
/** @brief Ready-made configuration for double keys. */
#define SwissConfigDouble (&(SwissConfig){.key_compare = key_compare_double})
/** @brief Ready-made configuration for NUL-terminated string keys. */
#define SwissConfigStr    (&(SwissConfig){.key_compare = key_compare_char_ptr})

/**
 * @brief Creates a new Swiss-table map.
 *
 * @param config Configuration. @c key_compare is required.
 * @return A new map, or NULL on invalid configuration or allocation failure.
 * @note Destroy with swiss_destroy(). Keys/values are stored by pointer; the
 *       same ownership contract as map_set() applies.
 */
SwissMap* swiss_create(const SwissConfig* config);

/**
 * @brief Destroys a Swiss map and releases its storage.
 *
 * Runs configured key/value destructors for every live entry.
 *
 * @param m Map to destroy. NULL is a safe no-op.
 */
void swiss_destroy(SwissMap* m);

/**
 * @brief Inserts or updates a key-value pair.
 *
 * @param m Map to modify. Must not be NULL.
 * @param key Key pointer; must stay alive and immutable while stored.
 * @param key_len Bytes to hash/compare from @p key.
 * @param value Value pointer to associate with @p key.
 * @return true on success; false on NULL arguments or allocation failure.
 * @note See the ownership contract documented on map_set().
 */
bool swiss_set(SwissMap* m, void* key, size_t key_len, void* value);

/**
 * @brief Looks up a key without locking.
 *
 * @param m Map to search. Must not be NULL.
 * @param key Key pointer to compare.
 * @param key_len Bytes to hash/compare from @p key.
 * @return Stored value pointer, or NULL when absent.
 */
void* swiss_get(SwissMap* m, void* key, size_t key_len);

/**
 * @brief Removes a key without locking.
 *
 * @param m Map to modify. Must not be NULL.
 * @param key Key pointer to remove.
 * @param key_len Bytes to hash/compare from @p key.
 * @return true if the key was found and removed; false otherwise.
 */
bool swiss_remove(SwissMap* m, void* key, size_t key_len);

/** Iterator state for walking a Swiss map. Treat fields as private. */
typedef struct {
    SwissMap* map; /**< Map being iterated. */
    size_t index;  /**< Current internal slot. */
} swiss_iterator;

/**
 * @brief Creates an iterator positioned before the first entry.
 *
 * @param m Map to iterate. Must not be NULL.
 * @return An iterator suitable for repeated swiss_next() calls.
 */
swiss_iterator swiss_iter(SwissMap* m);

/**
 * @brief Advances to the next stored entry.
 *
 * @param it Iterator previously returned by swiss_iter().
 * @param key Optional output receiving the stored key pointer.
 * @param value Optional output receiving the stored value pointer.
 * @return true when an entry was produced; false at end of iteration or on
 *         invalid arguments.
 */
bool swiss_next(swiss_iterator* it, void** key, void** value);

/**
 * @brief Returns the number of live entries.
 *
 * @param m Map to inspect.
 * @return Entry count, or zero when @p m is NULL.
 */
size_t swiss_length(SwissMap* m);

/**
 * @brief Returns the current slot capacity.
 *
 * @param m Map to inspect.
 * @return Slot count, or zero when @p m is NULL.
 */
size_t swiss_capacity(SwissMap* m);

/**
 * @brief Thread-safe variant of swiss_set() that locks the whole operation.
 * @param m Map to modify.
 * @param key Key pointer.
 * @param key_len Bytes to hash/compare from @p key.
 * @param value Value pointer to associate with @p key.
 * @return true on success; false on invalid arguments or allocation failure.
 */
bool swiss_set_safe(SwissMap* m, void* key, size_t key_len, void* value);

/**
 * @brief Thread-safe variant of swiss_get() that locks the whole operation.
 * @param m Map to search.
 * @param key Key pointer to compare.
 * @param key_len Bytes to hash/compare from @p key.
 * @return Stored value pointer, or NULL when absent.
 */
void* swiss_get_safe(SwissMap* m, void* key, size_t key_len);

/**
 * @brief Thread-safe variant of swiss_remove() that locks the whole operation.
 * @param m Map to modify.
 * @param key Key pointer to remove.
 * @param key_len Bytes to hash/compare from @p key.
 * @return true if the key was found and removed; false otherwise.
 */
bool swiss_remove_safe(SwissMap* m, void* key, size_t key_len);

#if defined(__cplusplus)
}
#endif

#endif /* SOLIDC_SWISS_MAP_H */
