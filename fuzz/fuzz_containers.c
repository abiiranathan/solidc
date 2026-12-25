#include <arena.h>
#include <hashset.h>
#include <heap.h>
#include <map.h>
#include <swiss_map.h>
#include <trie.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cmp_int(const void* a, const void* b) {
    int x = *(const int*)a;
    int y = *(const int*)b;
    return (x > y) - (x < y);
}

static uint64_t custom_hash(const void* key, size_t n) {
    const unsigned char* p = (const unsigned char*)key;
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static void fuzz_maps(const uint8_t* data, size_t size) {
    enum { K = 32 };
    int keys[K];
    for (int i = 0; i < K; i++) keys[i] = i * 13 - 100;
    void* vals[K];
    uint64_t present = 0;

    HashMap* m = map_create(MapConfigInt);
    if (!m) return;
    size_t pos = 0;
    while (pos + 3 <= size) {
        uint8_t op = data[pos++] & 3;
        uint8_t ki = data[pos++] % K;
        uint16_t raw = (uint16_t)(data[pos] | ((size_t)pos + 1 < size ? data[pos + 1] << 8 : 0));
        pos++;
        void* v = (void*)(uintptr_t)(raw | 1u);
        switch (op) {
            case 0:
            case 1: {
                if (!map_set(m, &keys[ki], sizeof(int), v)) abort();
                vals[ki] = v;
                present |= 1ULL << ki;
                if (map_get(m, &keys[ki], sizeof(int)) != v) abort();
                break;
            }
            case 2: {
                bool had = (present >> ki) & 1u;
                if (map_remove(m, &keys[ki], sizeof(int)) != had) abort();
                present &= ~(1ULL << ki);
                if (map_get(m, &keys[ki], sizeof(int)) != NULL) abort();
                break;
            }
            default: {
                void* got = map_get(m, &keys[ki], sizeof(int));
                void* want = ((present >> ki) & 1u) ? vals[ki] : NULL;
                if (got != want) abort();
                break;
            }
        }
        if (map_length(m) != (size_t)__builtin_popcountll(present)) abort();
    }
    {
        map_iterator it = map_iter(m);
        void* k = NULL;
        void* v = NULL;
        size_t count = 0;
        while (map_next(&it, &k, &v)) count++;
        if (count != (size_t)__builtin_popcountll(present)) abort();
    }
    map_destroy(m);

    /* SwissMap with stable int keys. */
    present = 0;
    SwissMap* sm = swiss_create(SwissConfigInt);
    if (sm) {
        pos = 0;
        while (pos + 3 <= size) {
            uint8_t op = data[pos++] & 3;
            uint8_t ki = data[pos++] % K;
            uint16_t raw =
                (uint16_t)(data[pos] | ((size_t)pos + 1 < size ? data[pos + 1] << 8 : 0));
            pos++;
            void* v = (void*)(uintptr_t)(raw | 1u);
            switch (op) {
                case 0:
                case 1: {
                    if (!swiss_set(sm, &keys[ki], sizeof(int), v)) abort();
                    vals[ki] = v;
                    present |= 1ULL << ki;
                    if (swiss_get(sm, &keys[ki], sizeof(int)) != v) abort();
                    break;
                }
                case 2: {
                    bool had = (present >> ki) & 1u;
                    if (swiss_remove(sm, &keys[ki], sizeof(int)) != had) abort();
                    present &= ~(1ULL << ki);
                    if (swiss_get(sm, &keys[ki], sizeof(int)) != NULL) abort();
                    break;
                }
                default: {
                    void* got = swiss_get(sm, &keys[ki], sizeof(int));
                    void* want = ((present >> ki) & 1u) ? vals[ki] : NULL;
                    if (got != want) abort();
                    break;
                }
            }
            if (swiss_length(sm) != (size_t)__builtin_popcountll(present)) abort();
        }
        swiss_iterator it = swiss_iter(sm);
        void* k = NULL;
        void* v = NULL;
        size_t count = 0;
        while (swiss_next(&it, &k, &v)) count++;
        if (count != (size_t)__builtin_popcountll(present)) abort();
        swiss_destroy(sm);
    }

    /* SwissMap with variable key lengths (exercises lazy length side table). */
    {
        char kbuf[8][16];
        for (int i = 0; i < 8; i++) {
            size_t len = (size_t)(i + 1);
            for (size_t j = 0; j < len; j++) kbuf[i][j] = (char)('a' + i);
            kbuf[i][len] = '\0';
        }
        SwissMap* vm = swiss_create(SwissConfigStr);
        if (vm) {
            uint64_t vpresent = 0;
            for (size_t i = 0; i + 1 < size; i++) {
                uint8_t idx = data[i] % 8;
                size_t klen = strlen(kbuf[idx]);
                switch (data[i + 1] & 3) {
                    case 0:
                    case 1:
                        if (!swiss_set(vm, kbuf[idx], klen, (void*)(uintptr_t)(i + 1))) abort();
                        vpresent |= 1ULL << idx;
                        break;
                    case 2:
                        (void)swiss_remove(vm, kbuf[idx], klen);
                        vpresent &= ~(1ULL << idx);
                        break;
                    default:
                        break;
                }
                if (data[i + 1] & 0x80) {
                    for (int k = 0; k < 8; k++) {
                        void* got = swiss_get(vm, kbuf[k], strlen(kbuf[k]));
                        if (((vpresent >> k) & 1u) == 0 && got != NULL) abort();
                    }
                }
            }
            swiss_destroy(vm);
        }
    }

    /* HashSet default + custom hash. */
    hashset_t* hs = hashset_create(sizeof(int), 0, NULL, NULL);
    hashset_t* hc = hashset_create(sizeof(int), 0, custom_hash, NULL);
    if (hs && hc) {
        uint64_t hpresent = 0, cpresent = 0;
        pos = 0;
        while (pos + 2 <= size) {
            uint8_t op = data[pos++] & 3;
            uint8_t ki = data[pos++] % K;
            switch (op) {
                case 0:
                case 1:
                    if (!hashset_add(hs, &keys[ki])) abort();
                    if (!hashset_add(hc, &keys[ki])) abort();
                    hpresent |= 1ULL << ki;
                    cpresent |= 1ULL << ki;
                    break;
                case 2: {
                    bool had = (hpresent >> ki) & 1u;
                    if (hashset_remove(hs, &keys[ki]) != had) abort();
                    if (hashset_remove(hc, &keys[ki]) != had) abort();
                    hpresent &= ~(1ULL << ki);
                    cpresent &= ~(1ULL << ki);
                    break;
                }
                default: {
                    bool want = (hpresent >> ki) & 1u;
                    if (hashset_contains(hs, &keys[ki]) != want) abort();
                    if (hashset_contains(hc, &keys[ki]) != want) abort();
                    break;
                }
            }
            if (hashset_size(hs) != (size_t)__builtin_popcountll(hpresent)) abort();
            if (hashset_size(hc) != (size_t)__builtin_popcountll(cpresent)) abort();
        }
    }
    hashset_destroy(hs);
    hashset_destroy(hc);
}

static void fuzz_heap(const uint8_t* data, size_t size) {
    size_t n = size / sizeof(int);
    if (n > 256) n = 256;
    int* arr = (int*)malloc((n ? n : 1) * sizeof(int));
    if (!arr) return;
    for (size_t i = 0; i < n; i++) {
        int v;
        memcpy(&v, data + i * sizeof(int), sizeof(int));
        arr[i] = v;
    }

    heap_t* h = heap_create(sizeof(int), cmp_int);
    if (h) {
        for (size_t i = 0; i < n; i++) {
            if (!heap_push(h, &arr[i])) abort();
        }
        int prev = 0;
        bool first = true;
        for (size_t i = 0; i < n; i++) {
            int out = 0;
            if (!heap_pop(h, &out)) abort();
            if (!first && out < prev) abort();
            prev = out;
            first = false;
        }
        heap_destroy(h);
    }

    heap_t* maxh = heap_create_max(sizeof(int), cmp_int);
    if (maxh) {
        for (size_t i = 0; i < n; i++) {
            if (!heap_push(maxh, &arr[i])) abort();
        }
        int prev = 0;
        bool first = true;
        for (size_t i = 0; i < n; i++) {
            int out = 0;
            if (!heap_pop(maxh, &out)) abort();
            if (!first && out > prev) abort();
            prev = out;
            first = false;
        }
        heap_destroy(maxh);
    }

    if (size >= 4) {
        int needle;
        memcpy(&needle, data, sizeof(int));
        heap_t* hh = heap_create_from(sizeof(int), cmp_int, arr, n, false);
        if (!hh) {
            free(arr);
            return;
        }
        int out = 0;
        (void)heap_pushpop(hh, &needle, &out);
        size_t sz = heap_size(hh);
        for (size_t i = 0; i < sz; i++) {
            int tmp = 0;
            if (!heap_pop(hh, &tmp)) abort();
        }
        heap_destroy(hh);
    }
    free(arr);
}

static void fuzz_trie(const uint8_t* data, size_t size) {
    char words[16][12];
    size_t nwords = 0;
    size_t pos = 0;
    while (pos < size && nwords < 16) {
        char prefix = (char)('a' + (data[pos++] % 26));
        size_t len = 1;
        words[nwords][0] = prefix;
        size_t take = size - pos;
        if (take > 10) take = 10;
        for (size_t i = 0; i < take; i++) {
            unsigned char c = data[pos + i];
            words[nwords][len++] = (char)('a' + (c % 26));
        }
        pos += take;
        words[nwords][len] = '\0';
        nwords++;
        if (take == 0) break;
    }

    trie_t* t = trie_create();
    if (!t) return;
    for (size_t i = 0; i < nwords; i++) {
        if (!trie_insert(t, words[i])) abort();
        if (!trie_search(t, words[i])) abort();
        if (trie_get_frequency(t, words[i]) == 0) abort();
    }
    for (size_t i = 0; i < nwords; i++) {
        char prefix[2] = {words[i][0], '\0'};
        if (!trie_starts_with(t, prefix)) abort();
    }
    if (nwords > 0) {
        Arena* arena = arena_create(0);
        if (arena) {
            size_t out_count = 0;
            char prefix[2] = {words[0][0], '\0'};
            (void)trie_autocomplete(t, prefix, 8, &out_count, arena);
            arena_destroy(arena);
        }
        for (size_t i = 0; i < nwords; i += 2) {
            (void)trie_delete(t, words[i]);
        }
    }
    trie_destroy(t);
}

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size > 8192) return 0;
    fuzz_maps(data, size);
    fuzz_heap(data, size);
    fuzz_trie(data, size);
    return 0;
}
