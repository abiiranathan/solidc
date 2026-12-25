#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

/*
 * containers_micro.c — throughput benchmarks for the inline/misc container
 * modules: hashset, trie, list, slist and channels.
 */

#include "../include/channels.h"
#include "../include/hashset.h"
#include "../include/list.h"
#include "../include/slist.h"
#include "../include/trie.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t ns_now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static volatile uintptr_t g_sink;

#define TIME(label, ops, code)                                              \
    do {                                                                    \
        uint64_t _t0 = ns_now();                                            \
        code;                                                               \
        uint64_t _dt = ns_now() - _t0;                                      \
        printf("%-34s %10.2f ns/op\n", label, (double)_dt / (double)(ops)); \
    } while (0)

static void bench_hashset(void) {
    puts("== hashset ==");
    const int N = 1000000;
    int* keys = malloc(sizeof(int) * (size_t)N);
    for (int i = 0; i < N; i++) keys[i] = i;
    hashset_t* set = hashset_create(sizeof(int), (size_t)N, NULL, NULL);
    TIME("add 1M ints", N, {
        for (int i = 0; i < N; i++) hashset_add(set, &keys[i]);
    });
    TIME("contains hit", N, {
        for (int i = 0; i < N; i++) g_sink += hashset_contains(set, &keys[i]);
    });
    int miss = N + 7;
    TIME("contains miss", N, {
        for (int i = 0; i < N; i++) {
            miss = N + i;
            g_sink += hashset_contains(set, &miss);
        }
    });
    TIME("remove half", N / 2, {
        for (int i = 0; i < N; i += 2) g_sink += hashset_remove(set, &keys[i]);
    });
    hashset_destroy(set);
    free(keys);
}

static void bench_trie(void) {
    puts("\n== trie ==");
    const int N = 100000;
    char** words = malloc(sizeof(char*) * (size_t)N);
    char* wordbuf = malloc((size_t)N * 16);
    for (int i = 0; i < N; i++) {
        words[i] = wordbuf + (size_t)i * 16;
        snprintf(words[i], 16, "word%06d", i);
    }
    trie_t* t = trie_create();
    TIME("insert 100k words", N, {
        for (int i = 0; i < N; i++) trie_insert(t, words[i]);
    });
    TIME("search hit 100k x10", N * 10, {
        for (int r = 0; r < 10; r++)
            for (int i = 0; i < N; i++) g_sink += trie_search(t, words[i]);
    });
    TIME("starts_with 100k x5", N * 5, {
        for (int r = 0; r < 5; r++)
            for (int i = 0; i < N; i++) g_sink += trie_starts_with(t, "word01");
    });
    trie_destroy(t);
    free(wordbuf);
    free(words);
}

static void bench_lists(void) {
    puts("\n== list / slist ==");
    const int N = 200000;
    int v = 42;

    list_t* l = list_new(sizeof(int));
    TIME("list push_back+pop_back", N * 2, {
        for (int i = 0; i < N; i++) {
            list_push_back(l, &v);
            list_pop_back(l);
        }
    });
    list_free(l);

    slist* sl = slist_new(sizeof(int));
    TIME("slist push_front+pop_front", N * 2, {
        for (int i = 0; i < N; i++) {
            slist_push_front(sl, &v);
            slist_pop_front(sl);
        }
    });
    slist_free(sl);
}

static void bench_channels(void) {
    puts("\n== channels ==");
    const int N = 1000000;
    Channel* c = chan_new(sizeof(int), 1024);
    int v = 7;
    int out = 0;
    TIME("chan_send+recv (single thread)", N * 2, {
        for (int i = 0; i < N; i++) {
            chan_send(c, &v);
            chan_recv(c, &out);
        }
    });
    TIME("chan_try_send empty", N, {
        for (int i = 0; i < N; i++) {
            chan_try_send(c, &v);
            chan_try_recv(c, &out);
        }
    });
    g_sink += (uintptr_t)out;
    chan_free(c);
}

int main(void) {
    bench_hashset();
    bench_trie();
    bench_lists();
    bench_channels();
    return 0;
}
