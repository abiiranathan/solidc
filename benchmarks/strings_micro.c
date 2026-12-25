#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

/*
 * strings_micro.c — throughput benchmarks for the string modules:
 * cstr, str (header-only), strsim, str_to_num and unicode.
 *
 * Every line reports ns/op (lower is better).  Workloads use deterministic
 * inputs so before/after runs are directly comparable.
 */

#include "../include/cstr.h"
#include "../include/str.h"
#include "../include/str_to_num.h"
#include "../include/strsim.h"
#include "../include/unicode.h"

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

static void bench_cstr(void) {
    puts("== cstr ==");
    const int N = 1000000;

    {
        cstr* s = cstr_init(64);
        TIME("append_char (1..2M)", N * 2, {
            for (int i = 0; i < N * 2; i++) cstr_append_char(s, (char)('a' + (i & 15)));
        });
        cstr_free(s);
    }
    {
        cstr* s = cstr_init(64);
        const char* chunk = "abcdefghijklmnop";
        TIME("append_len 16B", N, {
            for (int i = 0; i < N; i++) cstr_append_len(s, chunk, 16);
        });
        g_sink += s->length;
        cstr_free(s);
    }
    {
        char* text = malloc(512);
        for (int i = 0; i < 511; i++) text[i] = (char)('a' + (i % 26));
        text[480] = 'n';
        memcpy(text + 481, "eedle_x", 7);
        text[511] = '\0';
        char* hay = malloc(512);
        memcpy(hay, text, 512);
        cstr* s = cstr_init(512);
        cstr_append_len(s, hay, 511);
        TIME("cstr_find (needle@480)", N / 4, {
            for (int i = 0; i < N / 4; i++) g_sink += (uintptr_t)cstr_find(s, "needle_x");
        });
        cstr_free(s);
        free(text);
        free(hay);
    }
    {
        char* text = malloc(2048);
        int pos = 0;
        for (int i = 0; i < 64; i++) {
            memcpy(text + pos, "foo_bar_", 8);
            pos += 8;
        }
        pos += (int)snprintf(text + pos, 64, "tail");
        cstr* s = cstr_init(2048);
        cstr_append_len(s, text, (size_t)pos);
        TIME("cstr_replace_all", N / 10, {
            for (int i = 0; i < N / 10; i++) {
                cstr* r = cstr_replace_all(s, "foo", "quux");
                if (r) {
                    g_sink += r->length;
                    cstr_free(r);
                }
            }
        });
        cstr_free(s);
        free(text);
    }
    {
        cstr* s = cstr_init(4096);
        for (int i = 0; i < 4096; i++) cstr_append_char(s, (i & 1) ? 'A' : 'b');
        TIME("cstr_lower 4KB", N / 16, {
            for (int i = 0; i < N / 16; i++) {
                cstr_upper(s);
                cstr_lower(s);
            }
        });
        cstr_free(s);
    }
    {
        cstr* s = cstr_new("   hello world value   ");
        TIME("cstr_trim", N, {
            for (int i = 0; i < N; i++) {
                cstr* t = cstr_new_len("   hello world value   ", 23);
                cstr_trim(t);
                g_sink += t->length;
                cstr_free(t);
            }
        });
        cstr_free(s);
    }
}

static void bench_str(void) {
    puts("\n== str.h ==");
    const int N = 1000000;

    {
        char hay[512];
        for (int i = 0; i < 511; i++) hay[i] = (char)('a' + (i % 26));
        memcpy(hay + 480, "needle_x", 9);
        TIME("str_find (needle@480)", N / 4, {
            for (int i = 0; i < N / 4; i++) g_sink += (uintptr_t)str_find(hay, "needle_x");
        });
    }
    {
        char buf[64];
        const char* src = "   hello world value   ";
        TIME("str_trim", N, {
            for (int i = 0; i < N; i++) {
                memcpy(buf, src, 24);
                str_trim(buf);
                g_sink += (unsigned char)buf[0];
            }
        });
    }
    {
        char** parts = NULL;
        size_t count = 0;
        const char* line = "alpha,bravo,charlie,delta,echo,foxtrot,golf,hotel";
        TIME("str_split 8 parts", N / 10, {
            for (int i = 0; i < N / 10; i++) {
                parts = str_split(line, ",", &count);
                g_sink += count;
                str_free_split(parts);
            }
        });
    }
    {
        char* rep = "the quick brown fox jumps over the lazy dog the end";
        TIME("str_replace_all", N / 10, {
            for (int i = 0; i < N / 10; i++) {
                char* r = str_replace_all(rep, "the", "a");
                if (r) {
                    g_sink += strlen(r);
                    free(r);
                }
            }
        });
    }
}

static void bench_strsim(void) {
    puts("\n== strsim ==");
    const char* a = "kitten_sitting_on_a_mat_with_extra_padding";
    const char* b = "sitting_kitten_on_the_mat_with_extra_pad";
    const char* long_a =
        "The quick brown fox jumps over the lazy dog. 0123456789 abcdefghijklmnopqrstuvwxyz";
    const char* long_b =
        "The quick brown cat jumps over the lazy dog. 0123456789 abcdefghijklmnopqrstuvwxyz";

    size_t dist = 0;
    double sim = 0;
    TIME("levenshtein ~43B", 1000000, {
        for (int i = 0; i < 1000000; i++) strsim_levenshtein(a, b, &dist);
    });
    g_sink += dist;
    TIME("jaro_winkler ~82B", 500000, {
        for (int i = 0; i < 500000; i++) strsim_jaro_winkler(long_a, long_b, &sim);
    });
    g_sink += (uintptr_t)(sim * 1000);
    TIME("cosine ~82B", 500000, {
        for (int i = 0; i < 500000; i++) strsim_cosine(long_a, long_b, &sim);
    });
    g_sink += (uintptr_t)(sim * 1000);
    TIME("jaccard_bigram ~82B", 500000, {
        for (int i = 0; i < 500000; i++) strsim_jaccard_bigram(long_a, long_b, &sim);
    });
    g_sink += (uintptr_t)(sim * 1000);
    const char* sa = "abcdefghij0123456789kitten";
    const char* sb = "abcdefghij0123456789sitting";
    TIME("damerau_levenshtein 26B", 100000, {
        for (int i = 0; i < 100000; i++) strsim_damerau_levenshtein(sa, sb, &dist);
    });
    g_sink += dist;
}

static void bench_str_to_num(void) {
    puts("\n== str_to_num ==");
    const int N = 2000000;
    int64_t v64 = 0;
    int32_t v32 = 0;
    double dv = 0;
    bool bv = false;

    TIME("str_to_i64", N, {
        for (int i = 0; i < N; i++) str_to_i64("1234567890123", &v64);
    });
    TIME("str_to_i32", N, {
        for (int i = 0; i < N; i++) str_to_i32("2147483647", &v32);
    });
    TIME("str_to_double", N / 2, {
        for (int i = 0; i < N / 2; i++) str_to_double("3.14159265358979", &dv);
    });
    TIME("str_to_bool", N, {
        for (int i = 0; i < N; i++) str_to_bool("true", &bv);
    });
    g_sink += (uintptr_t)(v64 + v32 + (int)dv + bv);
}

static void bench_unicode(void) {
    puts("\n== unicode ==");
    const int N = 500000;
    char ascii[257];
    for (int i = 0; i < 256; i++) ascii[i] = (char)('a' + (i % 26));
    ascii[256] = '\0';
    char mixed[512];
    int pos = 0;
    for (int i = 0; i < 32; i++) {
        pos += snprintf(mixed + pos, sizeof(mixed) - (size_t)pos, "h\xC3\xA9llo-");
    }
    mixed[pos] = '\0';

    size_t sink = 0;
    TIME("utf8_count_codepoints 256B", N, {
        for (int i = 0; i < N; i++) sink += utf8_count_codepoints(ascii);
    });
    TIME("utf8_count_codepoints utf8", N, {
        for (int i = 0; i < N; i++) sink += utf8_count_codepoints(mixed);
    });
    TIME("is_valid_utf8 256B ascii", N, {
        for (int i = 0; i < N; i++) sink += is_valid_utf8(ascii);
    });
    TIME("is_valid_utf8 mixed utf8", N, {
        for (int i = 0; i < N; i++) sink += is_valid_utf8(mixed);
    });
    char lowerbuf[512];
    memcpy(lowerbuf, mixed, sizeof(lowerbuf));
    TIME("utf8_toupper+lower mixed", N / 4, {
        for (int i = 0; i < N / 4; i++) {
            utf8_toupper(lowerbuf);
            utf8_tolower(lowerbuf);
        }
    });
    g_sink += sink + (unsigned char)lowerbuf[0];
}

int main(void) {
    bench_cstr();
    bench_str();
    bench_strsim();
    bench_str_to_num();
    bench_unicode();
    return 0;
}
