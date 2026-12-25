#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

/*
 * math_micro.c — throughput benchmarks for the SIMD/vector/matrix headers.
 */

#include "../include/linear_alg.h"
#include "../include/matrix.h"
#include "../include/simd.h"
#include "../include/vec.h"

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

static volatile double g_sink;

#define TIME(label, ops, code)                                              \
    do {                                                                    \
        uint64_t _t0 = ns_now();                                            \
        code;                                                               \
        uint64_t _dt = ns_now() - _t0;                                      \
        printf("%-34s %10.2f ns/op\n", label, (double)_dt / (double)(ops)); \
    } while (0)

static void bench_vec(void) {
    puts("== vec ==");
    const int N = 5000000;
    SimdVec3 a = vec3_load((Vec3){1.0f, 2.0f, 3.0f});
    SimdVec3 b = vec3_load((Vec3){4.0f, 5.0f, 6.0f});
    SimdVec3 acc = vec3_load((Vec3){0, 0, 0});
    TIME("vec3_dot", N, {
        float sum = 0;
        for (int i = 0; i < N; i++) sum += vec3_dot(a, b);
        g_sink += sum;
    });
    TIME("vec3_cross", N, {
        for (int i = 0; i < N; i++) {
            SimdVec3 c = vec3_cross(a, b);
            acc = vec3_add(acc, c);
        }
        Vec3 out = vec3_store(acc);
        g_sink += out.x + out.y + out.z;
    });
    TIME("vec3_normalize_fast", N / 4, {
        for (int i = 0; i < N / 4; i++) {
            SimdVec3 c = vec3_normalize_fast(a);
            a = vec3_add(a, vec3_mul(c, 0.0001f));
        }
        Vec3 out = vec3_store(a);
        g_sink += out.x;
    });
    TIME("vec4_dot", N, {
        SimdVec4 x = vec4_load((Vec4){1, 2, 3, 4});
        SimdVec4 y = vec4_load((Vec4){5, 6, 7, 8});
        float sum = 0;
        for (int i = 0; i < N; i++) sum += vec4_dot(x, y);
        g_sink += sum;
    });
}

static void bench_mat(void) {
    puts("\n== matrix ==");
    const int N = 1000000;
    Mat4 a = mat4_identity();
    Mat4 b = mat4_translate((Vec3){1.0f, 2.0f, 3.0f});
    TIME("mat4_mul", N, {
        for (int i = 0; i < N; i++) {
            Mat4 c = mat4_mul(a, b);
            a = c;
        }
        g_sink += a.m[0][0];
    });
    Vec4 v = {1, 2, 3, 1};
    TIME("mat4_mul_vec4", N, {
        for (int i = 0; i < N; i++) {
            Vec4 o = mat4_mul_vec4(a, v);
            v = o;
        }
        g_sink += v.x;
    });
}

static void bench_fmat(void) {
    puts("\n== fmat ==");
    const int DIM = 96;
    FMat a = fmat_create(DIM, DIM);
    FMat b = fmat_create(DIM, DIM);
    for (size_t r = 0; r < DIM; r++) {
        for (size_t c = 0; c < DIM; c++) {
            fmat_set(&a, r, c, (float)((r + c) & 7) * 0.1f);
            fmat_set(&b, r, c, (float)((r * 3 + c) & 7) * 0.1f);
        }
    }
    TIME("fmat_mul 96x96", 100, {
        for (int i = 0; i < 100; i++) {
            FMat c = fmat_mul(&a, &b);
            g_sink += fmat_get(&c, 0, 0);
            fmat_destroy(&c);
        }
    });
    fmat_destroy(&a);
    fmat_destroy(&b);

    const size_t NPTS = 4096;
    FMat pts = fmat_create(NPTS, 4);
    for (size_t r = 0; r < NPTS; r++) {
        fmat_set(&pts, r, 0, (float)(r & 7));
        fmat_set(&pts, r, 1, (float)((r >> 3) & 7));
        fmat_set(&pts, r, 2, 1.0f);
        fmat_set(&pts, r, 3, 1.0f);
    }
    Mat4 mv = mat4_identity();
    TIME("fmat_batch_transform 4096", 100, {
        for (int i = 0; i < 100; i++) {
            FMat out = fmat_batch_transform(&mv, &pts);
            g_sink += fmat_get(&out, 0, 0);
            fmat_destroy(&out);
        }
    });
    fmat_destroy(&pts);
}

static void bench_simd(void) {
    puts("\n== simd ==");
    char buf[4096];
    char orig[4096];
    for (int i = 0; i < 4096; i++) orig[i] = (char)('a' + (i % 26));
    const int N = 200000;
    TIME("simd_ascii_upper 4KB", N, {
        for (int i = 0; i < N; i++) {
            memcpy(buf, orig, sizeof(buf));
            simd_ascii_upper(buf, sizeof(buf));
        }
    });
    g_sink += buf[0];
}

int main(void) {
    bench_vec();
    bench_mat();
    bench_fmat();
    bench_simd();
    return 0;
}
