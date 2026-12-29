/**
 * @file math_ext_test.c
 * @brief Tests for the extended math, matrix, linear algebra, ML and geometry APIs.
 */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../include/linear_alg.h"
#include "../include/matrix.h"
#include "../include/vec.h"

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(name, cond)                                            \
    do {                                                             \
        if (cond) {                                                  \
            g_passed++;                                              \
        } else {                                                     \
            printf("[FAIL] %s (%s:%d)\n", name, __FILE__, __LINE__); \
            g_failed++;                                              \
            exit(1);                                                 \
        }                                                            \
    } while (0)

/**
 * @brief Bounds-checked test accessor for an FMat element.
 *
 * The test suite deliberately aborts on the first failed condition; this
 * helper also aborts with a diagnostic if a test accidentally indexes an
 * invalid/null matrix, preventing silent crashes and making test failures
 * easy to locate.
 *
 * @param m Matrix to read.
 * @param r Row index.
 * @param c Column index.
 * @return Element value at (r,c).
 */
static float test_get(const FMat* m, size_t r, size_t c) {
    if (!fmat_valid(m) || r >= m->rows || c >= m->cols) {
        printf("[FAIL] invalid matrix access\n");
        g_failed++;
        exit(1);
    }
    return m->data[(r * m->cols) + c];
}

/**
 * @brief Scalar approximate-equality predicate used by all tests.
 *
 * @param a   Expected/actual value.
 * @param b   Other value.
 * @param eps Inclusive absolute tolerance.
 * @return true if @c |a-b| <= eps.
 */
static bool nearf(float a, float b, float eps) { return fabsf(a - b) <= eps; }

/**
 * @brief Approximate component-wise comparison for stored Vec3 values.
 *
 * @param a   First vector.
 * @param b   Second vector.
 * @param eps Per-component absolute tolerance.
 * @return true if all three components are within tolerance.
 */
static bool vec3_near(Vec3 a, Vec3 b, float eps) {
    return (nearf(a.x, b.x, eps) && nearf(a.y, b.y, eps) && nearf(a.z, b.z, eps)) != 0;
}

/**
 * @brief Approximate component-wise comparison for stored Vec2 values.
 *
 * @param a   First vector.
 * @param b   Second vector.
 * @param eps Per-component absolute tolerance.
 * @return true if both components are within tolerance.
 */
static bool vec2_near(Vec2 a, Vec2 b, float eps) {
    return (nearf(a.x, b.x, eps) && nearf(a.y, b.y, eps)) != 0;
}

/**
 * @brief Approximate element-wise comparison for column-major Mat4 values.
 *
 * @param a   First matrix.
 * @param b   Second matrix.
 * @param eps Per-element absolute tolerance.
 * @return true if all 16 elements match within tolerance.
 */
static bool mat4_near(Mat4 a, Mat4 b, float eps) {
    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            if (!nearf(a.m[c][r], b.m[c][r], eps)) return false;
        }
    }
    return true;
}

/**
 * @brief Approximate element-wise comparison for column-major Mat3 values.
 *
 * @param a   First matrix.
 * @param b   Second matrix.
 * @param eps Per-element absolute tolerance.
 * @return true if all 9 elements match within tolerance.
 */
static bool mat3_near(Mat3 a, Mat3 b, float eps) {
    for (int c = 0; c < 3; c++) {
        for (int r = 0; r < 3; r++) {
            if (!nearf(a.m[c][r], b.m[c][r], eps)) return false;
        }
    }
    return true;
}

/**
 * @brief Approximate element-wise comparison for two valid FMats.
 *
 * Requires both matrices to be valid and same-shaped, then compares the flat
 * row-major arrays element-wise. Returns false on invalid/mismatched shapes.
 *
 * @param a   First matrix.
 * @param b   Second matrix.
 * @param eps Per-element absolute tolerance.
 * @return true if shapes match and all elements are within tolerance.
 */
static bool fmat_near(const FMat* a, const FMat* b, float eps) {
    if (!fmat_valid(a) || !fmat_valid(b) || a->rows != b->rows || a->cols != b->cols) return false;
    for (size_t i = 0; i < a->rows * a->cols; i++) {
        if (!nearf(a->data[i], b->data[i], eps)) return false;
    }
    return true;
}

/**
 * @brief Tests extended vector helpers (2D/3D/4D geometry and interpolation).
 *
 * Covers cross/polar/angle conversions, rotation around a pivot, madd,
 * smoothstep, spherical conversion, slerp including antipodal inputs, length
 * clamping, finite checks, equality, and Vec3/Vec4 conversions.
 */
static void test_vec_ext(void) {
    CHECK("vec2 cross",
          nearf(vec2_cross(vec2_load((Vec2){1, 0}), vec2_load((Vec2){0, 1})), 1.0f, 1e-6f));
    Vec2 a = vec2_store(vec2_from_angle(SOLIDC_HALF_PI));
    CHECK("vec2 from angle", vec2_near(a, (Vec2){0, 1}, 1e-6f));
    CHECK("vec2 angle", nearf(vec2_angle(vec2_load((Vec2){0, 1})), SOLIDC_HALF_PI, 1e-6f));
    Vec2 pol = vec2_store(vec2_from_polar(2.0f, SOLIDC_HALF_PI));
    CHECK("vec2 polar", vec2_near(pol, (Vec2){0, 2}, 1e-6f));
    Vec2 r = vec2_store(
        vec2_rotate_around(vec2_load((Vec2){2, 1}), vec2_load((Vec2){1, 1}), SOLIDC_HALF_PI));
    CHECK("vec2 rotate around", vec2_near(r, (Vec2){1, 2}, 1e-5f));
    Vec2 m = vec2_store(
        vec2_madd(vec2_load((Vec2){2, 3}), vec2_load((Vec2){4, 5}), vec2_load((Vec2){1, 1})));
    CHECK("vec2 madd", vec2_near(m, (Vec2){9, 16}, 1e-6f));
    CHECK("vec2 equals", vec2_equals((Vec2){1, 2}, (Vec2){1.01f, 2}, 0.02f));
    CHECK("vec2 lerp clamped",
          vec2_near(vec2_store(vec2_lerp_clamped(vec2_load((Vec2){0, 0}), vec2_load((Vec2){10, 20}),
                                                 2.0f)),
                    (Vec2){10, 20}, 1e-6f));
    CHECK("vec2 finite",
          vec2_is_finite(vec2_load((Vec2){1, 2})) && !vec2_is_finite(vec2_load((Vec2){NAN, 0})));

    SimdVec3 rz =
        vec3_rotate_axis(vec3_load((Vec3){1, 0, 0}), vec3_load((Vec3){0, 0, 1}), SOLIDC_HALF_PI);
    CHECK("vec3 rotate axis", vec3_near(vec3_store(rz), (Vec3){0, 1, 0}, 1e-5f));
    SimdVec3 sl = vec3_slerp(vec3_load((Vec3){1, 0, 0}), vec3_load((Vec3){0, 1, 0}), 0.5f);
    CHECK("vec3 slerp", vec3_near(vec3_store(sl), (Vec3){sqrtf(0.5f), sqrtf(0.5f), 0}, 1e-5f));
    SimdVec3 anti = vec3_slerp(vec3_load((Vec3){1, 0, 0}), vec3_load((Vec3){-1, 0, 0}), 0.5f);
    CHECK("vec3 slerp antipodal unit", nearf(vec3_length(anti), 1.0f, 1e-4f));

    Vec3 sph = vec3_from_spherical(0.7f, 0.3f);
    CHECK("vec3 spherical unit", nearf(vec3_length(vec3_load(sph)), 1.0f, 1e-6f));
    float az = 0;
    float el = 0;
    vec3_to_spherical(vec3_load(sph), &az, &el);
    CHECK("vec3 spherical roundtrip", nearf(az, 0.7f, 1e-5f) && nearf(el, 0.3f, 1e-5f));

    SimdVec3 cl = vec3_clamp_length(vec3_load((Vec3){3, 4, 0}), 2.5f);
    CHECK("vec3 clamp length", vec3_near(vec3_store(cl), (Vec3){1.5f, 2.0f, 0}, 1e-5f));
    SimdVec3 ss = vec3_smoothstep(vec3_load((Vec3){0, 0, 0}), vec3_load((Vec3){2, 4, 6}), 0.5f);
    CHECK("vec3 smoothstep", vec3_near(vec3_store(ss), (Vec3){1, 2, 3}, 1e-5f));
    SimdVec3 md = vec3_madd(vec3_load((Vec3){1, 2, 3}), vec3_load((Vec3){2, 2, 2}),
                            vec3_load((Vec3){1, 1, 1}));
    CHECK("vec3 madd", vec3_near(vec3_store(md), (Vec3){3, 5, 7}, 1e-5f));
    CHECK("vec3 finite", vec3_is_finite(vec3_load((Vec3){1, 2, 3})));

    SimdVec4 m4 = vec4_madd(vec4_load((Vec4){1, 2, 3, 4}), vec4_load((Vec4){2, 2, 2, 2}),
                            vec4_load((Vec4){1, 1, 1, 1}));
    Vec4 got4 = vec4_store(m4);
    CHECK("vec4 madd", nearf(got4.x, 3, 1e-6f) && nearf(got4.w, 9, 1e-6f));
    Vec4 hv = vec4_from_vec3((Vec3){1, 2, 3}, 1.0f);
    Vec3 back = vec3_from_vec4(hv);
    CHECK("vec4/vec3 conversions", nearf(hv.w, 1.0f, 0) && vec3_near(back, (Vec3){1, 2, 3}, 0));
    CHECK("vec4 finite", vec4_is_finite(vec4_load((Vec4){1, 2, 3, 4})));
}

/**
 * @brief Tests Mat3/Mat4 utility, 2D affine, projection, and inverse helpers.
 *
 * Covers diag/trace/arithmetic/frobenius, Mat3<->Mat4 conversions, 2D
 * translate/rotate/scale/shear composition, axis-angle consistency with
 * Mat4, frustum vs perspective equivalence, reversed-Z projections, and fast
 * rigid/affine inverses.
 */
static void test_matrix_ext(void) {
    Mat3 d = mat3_from_diag((Vec3){2, 3, 4});
    CHECK("mat3 diag/trace", nearf(mat3_trace(d), 9.0f, 1e-6f));
    Mat3 z = mat3_zero();
    CHECK("mat3 zero", nearf(z.m[1][1], 0.0f, 0));
    Mat3 sub = mat3_sub(d, mat3_identity());
    CHECK("mat3 sub/neg",
          nearf(sub.m[0][0], 1.0f, 1e-6f) && nearf(mat3_neg(d).m[1][1], -3.0f, 1e-6f));
    CHECK("mat3 scalar div", nearf(mat3_scalar_div(d, 2.0f).m[2][2], 2.0f, 1e-6f));
    CHECK("mat3 frobenius", nearf(mat3_frobenius(mat3_identity()), sqrtf(3.0f), 1e-5f));

    // 2D transform chain: translate(10,20) * rotate(90) * scale(2,3)
    Mat3 M = mat3_mul(mat3_translate_2d((Vec2){10, 20}),
                      mat3_mul(mat3_rotate_2d(SOLIDC_HALF_PI), mat3_scale_2d((Vec2){2, 3})));
    Vec2 p = mat3_transform_point_2d(M, (Vec2){1, 1});
    CHECK("mat3 2D point transform", vec2_near(p, (Vec2){7, 22}, 1e-4f));
    Vec2 pd = mat3_transform_direction_2d(M, (Vec2){1, 1});
    CHECK("mat3 2D direction transform", vec2_near(pd, (Vec2){-3, 2}, 1e-4f));
    Mat3 sh = mat3_shear_2d(1.0f, 0.0f);
    Vec2 sp = mat3_transform_point_2d(sh, (Vec2){1, 2});
    CHECK("mat3 shear", vec2_near(sp, (Vec2){3, 2}, 1e-5f));

    Mat3 rz3 = mat3_from_axis_angle((Vec3){0, 0, 1}, SOLIDC_HALF_PI);
    Mat3 rz4 = mat3_from_mat4(mat4_rotate_z(SOLIDC_HALF_PI));
    CHECK("mat3 axis-angle matches mat4", mat3_near(rz3, rz4, 1e-5f));
    Mat4 emb = mat4_from_mat3(d);
    CHECK("mat3/mat4 embed", nearf(emb.m[0][0], 2, 1e-6f) && nearf(emb.m[3][3], 1.0f, 0));

    Mat4 fd = mat4_from_diag((Vec4){1, 2, 3, 4});
    CHECK("mat4 diag/trace", nearf(mat4_trace(fd), 10.0f, 1e-6f));
    CHECK("mat4 neg/zero",
          nearf(mat4_neg(fd).m[2][2], -3.0f, 1e-6f) && nearf(mat4_zero().m[3][3], 0.0f, 0));

    // Frustum near plane maps to NDC z=-1; right edge maps to x=1.
    Mat4 fr = mat4_frustum(-1, 1, -1, 1, 1, 10);
    Vec4 near_clip = mat4_mul_vec4(fr, (Vec4){1, 1, -1, 1});
    CHECK("mat4 frustum near/right", nearf(near_clip.x / near_clip.w, 1.0f, 1e-5f) &&
                                         nearf(near_clip.z / near_clip.w, -1.0f, 1e-5f));
    Mat4 persp = mat4_perspective(SOLIDC_HALF_PI, 1.0f, 1.0f, 10.0f);
    CHECK("mat4 frustum equals perspective", mat4_near(fr, persp, 1e-4f));

    Mat4 rzp = mat4_reverse_z_perspective(SOLIDC_HALF_PI, 1.0f, 1.0f, 10.0f);
    Vec3 zn = mat4_transform_point(rzp, (Vec3){0, 0, -1.0f});
    Vec3 zf = mat4_transform_point(rzp, (Vec3){0, 0, -10.0f});
    CHECK("mat4 reverse-z perspective", nearf(zn.z, 1.0f, 1e-5f) && nearf(zf.z, 0.0f, 1e-5f));
    Mat4 rzo = mat4_reverse_z_ortho(-1, 1, -1, 1, 1, 10);
    Vec4 on = mat4_mul_vec4(rzo, (Vec4){0, 0, -1, 1});
    Vec4 of = mat4_mul_vec4(rzo, (Vec4){0, 0, -10, 1});
    CHECK("mat4 reverse-z ortho", nearf(on.z, 1.0f, 1e-5f) && nearf(of.z, 0.0f, 1e-5f));

    Mat4 model = mat4_mul(mat4_translate((Vec3){3, -2, 5}),
                          mat4_from_quat(quat_from_axis_angle((Vec3){1, 2, 3}, 0.8f)));
    Mat4 inv_rigid = mat4_inverse_rigid(model);
    CHECK("mat4 inverse rigid", mat4_near(mat4_mul(model, inv_rigid), mat4_identity(), 1e-4f));

    Mat4 affine = mat4_compose((Vec3){3, -2, 5}, quat_from_axis_angle((Vec3){0, 1, 0}, 0.4f),
                               (Vec3){2, 3, 0.5f});
    Mat4 inv_aff = mat4_inverse_affine(affine);
    CHECK("mat4 inverse affine", mat4_near(mat4_mul(affine, inv_aff), mat4_identity(), 1e-4f));
}

/**
 * @brief Tests extended quaternion helpers.
 *
 * Covers Mat3 roundtrip, Euler extraction including gimbal lock, axis-angle
 * extraction, angular distance, general inverse, two-vector rotation including
 * antipodal handling, finite/unit checks, and exp/log inversion.
 */
static void test_quat_ext(void) {
    Quat q = quat_from_axis_angle((Vec3){1, 2, -1}, 0.9f);
    Mat3 m = mat3_from_quat(q);
    Quat q2 = quat_from_mat3(m);
    CHECK("quat from mat3 roundtrip", mat3_near(mat3_from_quat(q2), m, 1e-4f) ||
                                          mat3_near(mat3_from_quat(quat_neg(q2)), m, 1e-4f));

    float rolls[3] = {0.3f, -0.5f, 1.0f};
    float pitches[3] = {0.4f, 0.8f, -0.3f};
    float yaws[3] = {-0.7f, 0.2f, 1.2f};
    bool euler_ok = true;
    for (int i = 0; i < 3; i++) {
        Quat eq = quat_from_euler(rolls[i], pitches[i], yaws[i]);
        float r;
        float p;
        float y;
        quat_to_euler(eq, &r, &p, &y);
        Quat re = quat_from_euler(r, p, y);
        if (!mat4_near(mat4_from_quat(eq), mat4_from_quat(re), 1e-4f)) euler_ok = false;
    }
    CHECK("quat euler roundtrip", euler_ok);
    // Gimbal lock (pitch = +90 deg) should stay finite and reconstruct rotation.
    Quat gl = quat_from_euler(0.2f, SOLIDC_HALF_PI, 0.4f);
    float gr;
    float gp;
    float gy;
    quat_to_euler(gl, &gr, &gp, &gy);
    CHECK("quat euler gimbal",
          mat4_near(mat4_from_quat(gl), mat4_from_quat(quat_from_euler(gr, gp, gy)), 1e-4f));

    Vec3 axis;
    float angle;
    quat_to_axis_angle(quat_from_axis_angle((Vec3){0, 0, 1}, 0.7f), &axis, &angle);
    CHECK("quat to axis angle",
          vec3_near(axis, (Vec3){0, 0, 1}, 1e-4f) && nearf(angle, 0.7f, 1e-4f));
    CHECK("quat angle between",
          nearf(quat_angle_between(quat_identity(),
                                   quat_from_axis_angle((Vec3){0, 0, 1}, SOLIDC_HALF_PI)),
                SOLIDC_HALF_PI, 1e-4f));
    Quat nonunit = {.x = 1.0f, .y = 2.0f, .z = -1.0f, .w = 3.0f};
    Quat prod = quat_mul(nonunit, quat_inverse(nonunit));
    CHECK("quat inverse", nearf(prod.x, 0, 1e-5f) && nearf(prod.y, 0, 1e-5f) &&
                              nearf(prod.z, 0, 1e-5f) && nearf(prod.w, 1.0f, 1e-5f));

    Quat two = quat_from_two_vectors((Vec3){1, 0, 0}, (Vec3){0, 1, 0});
    Vec3 rotated = vec3_store(quat_rotate_vec3(two, vec3_load((Vec3){1, 0, 0})));
    CHECK("quat from two vectors", vec3_near(rotated, (Vec3){0, 1, 0}, 1e-5f));
    Quat opposite = quat_from_two_vectors((Vec3){1, 0, 0}, (Vec3){-1, 0, 0});
    Vec3 ropp = vec3_store(quat_rotate_vec3(opposite, vec3_load((Vec3){1, 0, 0})));
    CHECK("quat from opposite vectors", vec3_near(ropp, (Vec3){-1, 0, 0}, 1e-5f));

    CHECK("quat unit/finite", quat_is_unit(q, 1e-4f) && quat_is_finite(q));
    Quat p = {.x = 0, .y = 0, .z = 0, .w = 0.5f};
    Quat e = quat_exp(p);
    Quat l = quat_log(e);
    CHECK("quat exp/log", nearf(l.x, p.x, 1e-5f) && nearf(l.y, p.y, 1e-5f) &&
                              nearf(l.z, p.z, 1e-5f) && nearf(l.w, p.w, 1e-5f));
    Quat qlog = quat_log(q);
    Quat qexp = quat_exp(qlog);
    CHECK("quat log/exp rotation", mat4_near(mat4_from_quat(q), mat4_from_quat(qexp), 1e-4f));
}

/**
 * @brief Tests FMat shape, reduction, data, scaler, and element-wise helpers.
 *
 * Exercises submatrix/row/col/concatenation, fixed-matrix conversion, global
 * reductions and norms, variance/std, scaler fit/transform/inverse roundtrip,
 * L2 row normalization, paired shuffling, one-hot/accuracy, and the full set
 * of element-wise arithmetic/transcendental operations.
 */
static void test_fmat_core_ext(void) {
    FMat a = fmat_from_array(3, 2, (float[]){1, 2, 3, 4, 5, 6});
    FMat sub = fmat_submatrix(&a, 1, 0, 2, 2);
    CHECK("fmat submatrix",
          fmat_valid(&sub) && test_get(&sub, 0, 0) == 3 && test_get(&sub, 1, 1) == 6);
    FMat row = fmat_row(&a, 2);
    FMat col = fmat_col(&a, 1);
    CHECK("fmat row/col", test_get(&row, 0, 0) == 5 && test_get(&col, 2, 0) == 6);

    FMat b = fmat_from_array(2, 2, (float[]){7, 8, 9, 10});
    FMat c = fmat_from_array(2, 2, (float[]){11, 12, 13, 14});
    FMat cr = fmat_concat_rows(&b, &c);
    FMat cc = fmat_concat_cols(&b, &c);
    CHECK("fmat concat rows", cr.rows == 4 && cr.cols == 2 && test_get(&cr, 3, 1) == 14);
    CHECK("fmat concat cols", cc.rows == 2 && cc.cols == 4 && test_get(&cc, 1, 2) == 13);

    Mat4 m4 = mat4_translate((Vec3){1, 2, 3});
    FMat fm4 = fmat_from_mat4(&m4);
    Mat4 back4;
    CHECK("fmat mat4 roundtrip", fmat_to_mat4(&fm4, &back4) && mat4_near(m4, back4, 1e-6f));
    Mat3 m3 = mat3_from_axis_angle((Vec3){0, 0, 1}, 0.3f);
    FMat fm3 = fmat_from_mat3(&m3);
    CHECK("fmat mat3 conversion", test_get(&fm3, 0, 1) == m3.m[1][0]);

    CHECK("fmat dot", nearf(fmat_dot(&b, &c), (7 * 11) + (8 * 12) + (9 * 13) + (10 * 14), 1e-4f));
    CHECK("fmat reductions",
          nearf(fmat_sum_all(&a), 21.0f, 1e-5f) && nearf(fmat_mean_all(&a), 3.5f, 1e-5f) &&
              nearf(fmat_max_all(&a), 6.0f, 1e-5f) && nearf(fmat_min_all(&a), 1.0f, 1e-5f) &&
              fmat_argmax_all(&a) == 5 && fmat_argmin_all(&a) == 0);
    CHECK("fmat norms", nearf(fmat_norm_frobenius(&b), sqrtf(294.0f), 1e-4f) &&
                            nearf(fmat_norm_l1(&b), 34.0f, 1e-5f) &&
                            nearf(fmat_norm_inf(&b), 10.0f, 1e-5f));
    FMat sq = fmat_from_array(2, 2, (float[]){2, 0, 0, 4});
    CHECK("fmat trace", nearf(fmat_trace(&sq), 6.0f, 1e-5f));
    FMat var = fmat_var_cols(&a);
    FMat stdv = fmat_std_cols(&a);
    CHECK("fmat var/std", nearf(test_get(&var, 0, 0), 8.0f / 3.0f, 1e-4f) &&
                              nearf(test_get(&stdv, 0, 1), sqrtf(8.0f / 3.0f), 1e-4f));

    // Scaler roundtrip
    FMat X = fmat_from_array(4, 2, (float[]){1, 10, 2, 10, 3, 10, 4, 10});
    FMatScaler sc;
    CHECK("scaler fit", fmat_scaler_fit(&X, &sc));
    CHECK("scaler constant column std=1", nearf(test_get(&sc.std, 0, 1), 1.0f, 1e-6f));
    FMat Z = fmat_scaler_transform(&sc, &X);
    FMat Xback = fmat_scaler_inverse_transform(&sc, &Z);
    CHECK("scaler transform roundtrip", fmat_near(&X, &Xback, 1e-4f));
    fmat_scaler_destroy(&sc);
    fmat_destroy(&X);
    fmat_destroy(&Z);
    fmat_destroy(&Xback);
    fmat_destroy(&var);
    fmat_destroy(&stdv);

    // L2 normalization
    FMat l2 = fmat_from_array(2, 2, (float[]){3, 4, 0, 0});
    fmat_l2_normalize_rows_ip(&l2, 1e-8f);
    CHECK("fmat l2 normalize", nearf(test_get(&l2, 0, 0), 0.6f, 1e-5f) &&
                                   nearf(test_get(&l2, 0, 1), 0.8f, 1e-5f) &&
                                   nearf(test_get(&l2, 1, 0), 0.0f, 1e-6f));

    // Shuffle keeps row/label pairing
    FMat labels = fmat_from_array(3, 1, (float[]){1, 2, 3});
    FMat ids = fmat_from_array(3, 1, (float[]){1, 2, 3});
    FMatRng rng;
    fmat_rng_seed(&rng, 77);
    CHECK("fmat shuffle", fmat_shuffle_rows(&ids, &labels, &rng));
    bool paired = true;
    for (size_t r = 0; r < 3; r++) {
        if (test_get(&ids, r, 0) != test_get(&labels, r, 0)) paired = false;
    }
    CHECK("fmat shuffle pairing", paired);

    size_t cls[4] = {0, 2, 1, 2};
    FMat oh = fmat_one_hot(4, 3, cls);
    CHECK("fmat one hot", oh.rows == 4 && oh.cols == 3 && test_get(&oh, 1, 2) == 1 &&
                              test_get(&oh, 0, 0) == 1 && test_get(&oh, 3, 0) == 0);
    FMat pred = fmat_from_array(
        4, 3, (float[]){0.9f, 0.05f, 0.05f, 0.1f, 0.1f, 0.8f, 0.1f, 0.8f, 0.1f, 0.6f, 0.2f, 0.2f});
    CHECK("fmat accuracy", nearf(fmat_accuracy(&pred, &oh), 0.75f, 1e-6f));

    // Element-wise utilities
    FMat e = fmat_from_array(2, 2, (float[]){-2, 1, 0, 4});
    FMat enorm = fmat_neg(&e);
    FMat eabs = fmat_abs(&e);
    FMat eclamp = fmat_clamp(&e, -1.0f, 2.0f);
    CHECK("fmat neg", nearf(test_get(&enorm, 0, 0), 2.0f, 0));
    FMat e2 = fmat_from_array(2, 2, (float[]){2, 0, 2, 4});
    FMat d = fmat_div(&e2, &e2);
    CHECK("fmat div zero guard", nearf(test_get(&d, 1, 0), 1.0f, 0) &&
                                     nearf(test_get(&d, 0, 1), 0.0f, 0) &&
                                     nearf(test_get(&d, 0, 0), 1.0f, 0));
    FMat y = fmat_from_array(2, 2, (float[]){1, 1, 1, 1});
    CHECK("fmat axpy", fmat_axpy_ip(&y, 2.0f, &e2) && nearf(test_get(&y, 0, 0), 5.0f, 0));
    FMat lerp = fmat_lerp(&e2, &y, 0.5f);
    CHECK("fmat lerp", nearf(test_get(&lerp, 0, 0), 3.5f, 1e-6f));
    CHECK("fmat abs/clamp",
          nearf(test_get(&eabs, 0, 0), 2.0f, 0) && nearf(test_get(&eclamp, 0, 0), -1.0f, 0));
    FMat ex = fmat_exp(&e2);
    FMat lg = fmat_log(&ex);
    CHECK("fmat exp/log", fmat_near(&e2, &lg, 1e-4f));
    FMat sqrtm = fmat_sqrt(&e2);
    FMat powm = fmat_pow(&sqrtm, 2.0f);
    CHECK("fmat sqrt/pow", fmat_near(&e2, &powm, 1e-4f));
    FMat mx = fmat_maximum(&e, &e2);
    FMat mn = fmat_minimum(&e, &e2);
    CHECK("fmat maximum/minimum",
          nearf(test_get(&mx, 0, 0), 2.0f, 0) && nearf(test_get(&mn, 0, 0), -2.0f, 0));
    FMat nanm = fmat_from_array(1, 1, (float[]){NAN});
    CHECK("fmat finite", fmat_is_finite(&e2) && !fmat_is_finite(&nanm));

    fmat_destroy(&a);
    fmat_destroy(&sub);
    fmat_destroy(&row);
    fmat_destroy(&col);
    fmat_destroy(&b);
    fmat_destroy(&c);
    fmat_destroy(&cr);
    fmat_destroy(&cc);
    fmat_destroy(&fm4);
    fmat_destroy(&fm3);
    fmat_destroy(&sq);
    fmat_destroy(&l2);
    fmat_destroy(&labels);
    fmat_destroy(&ids);
    fmat_destroy(&oh);
    fmat_destroy(&pred);
    fmat_destroy(&e);
    fmat_destroy(&enorm);
    fmat_destroy(&eabs);
    fmat_destroy(&eclamp);
    fmat_destroy(&e2);
    fmat_destroy(&d);
    fmat_destroy(&y);
    fmat_destroy(&lerp);
    fmat_destroy(&ex);
    fmat_destroy(&lg);
    fmat_destroy(&sqrtm);
    fmat_destroy(&powm);
    fmat_destroy(&mx);
    fmat_destroy(&mn);
    fmat_destroy(&nanm);
}

/**
 * @brief Tests general dense linear algebra on FMat.
 *
 * Covers LU factorization (P*A=L*U), solve with multiple RHS, determinant,
 * inverse, singular rejection, Cholesky factor/solve/SPD checks, tall/wide QR
 * reconstruction and orthonormality, symmetric Jacobi eigen-decomposition,
 * SVD-based rank/pinv/condition helpers, Gram, covariance, and outer product.
 */
static void test_fmat_linalg_ext(void) {
    FMat A = fmat_from_array(3, 3, (float[]){4, 3, 2, 3, 4, 1, 2, 1, 5});
    FMat L;
    FMat U;
    FMat P;
    CHECK("fmat lu", fmat_lu(&A, &L, &U, &P));
    FMat PA = fmat_mul(&P, &A);
    FMat LU = fmat_mul(&L, &U);
    CHECK("fmat PA=LU", fmat_near(&PA, &LU, 1e-4f));
    CHECK("fmat det", nearf(fmat_determinant(&A), 27.0f, 1e-3f));
    FMat Ainv;
    CHECK("fmat inverse", fmat_inverse(&A, &Ainv));
    FMat I = fmat_identity(3);
    FMat prod = fmat_mul(&A, &Ainv);
    CHECK("fmat A*Ainv=I", fmat_near(&prod, &I, 1e-4f));

    FMat B = fmat_from_array(3, 2, (float[]){1, 0, 0, 1, 1, 1});
    FMat X;
    CHECK("fmat solve", fmat_solve(&A, &B, &X));
    FMat AX = fmat_mul(&A, &X);
    CHECK("fmat solve residual", fmat_near(&AX, &B, 1e-4f));

    FMat singular = fmat_from_array(2, 2, (float[]){1, 2, 2, 4});
    FMat bogus;
    CHECK("fmat singular rejected", !fmat_inverse(&singular, &bogus));
    CHECK("fmat singular det zero", nearf(fmat_determinant(&singular), 0.0f, 1e-6f));

    FMat SPD = fmat_from_array(3, 3, (float[]){4, 1, 1, 1, 3, 0, 1, 0, 2});
    FMat chol;
    CHECK("fmat cholesky", fmat_cholesky(&SPD, &chol));
    FMat Lt = fmat_transpose(&chol);
    FMat LLt = fmat_mul(&chol, &Lt);
    CHECK("fmat L*Lt=A", fmat_near(&LLt, &SPD, 1e-4f));
    FMat csol;
    CHECK("fmat cholesky solve", fmat_cholesky_solve(&chol, &B, &csol));
    FMat spd_res = fmat_mul(&SPD, &csol);
    CHECK("fmat cholesky solve residual", fmat_near(&spd_res, &B, 1e-4f));
    CHECK("fmat spd check",
          fmat_is_positive_definite(&SPD) && !fmat_is_positive_definite(&singular));
    FMat neg2 = fmat_from_array(2, 2, (float[]){1, 2, 2, 1});
    FMat cholbad;
    CHECK("fmat cholesky rejects indefinite", !fmat_cholesky(&neg2, &cholbad));

    // Tall QR
    FMat tall =
        fmat_from_array(5, 3, (float[]){1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 13, 17, 19, 23, 29});
    FMat Q;
    FMat R;
    CHECK("fmat qr tall", fmat_qr(&tall, &Q, &R));
    FMat Qt = fmat_transpose(&Q);
    FMat QtQ = fmat_mul(&Qt, &Q);
    FMat I3 = fmat_identity(3);
    CHECK("fmat qr Q orthonormal", fmat_near(&QtQ, &I3, 1e-4f));
    FMat QR = fmat_mul(&Q, &R);
    CHECK("fmat qr reconstruct", fmat_near(&QR, &tall, 1e-3f));
    // Wide QR
    FMat wide = fmat_from_array(3, 4, (float[]){1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 15});
    FMat Qw;
    FMat Rw;
    CHECK("fmat qr wide", fmat_qr(&wide, &Qw, &Rw));
    FMat QRw = fmat_mul(&Qw, &Rw);
    CHECK("fmat qr wide reconstruct", fmat_near(&QRw, &wide, 1e-3f));
    FMat QwT = fmat_transpose(&Qw);
    FMat QwTQw = fmat_mul(&QwT, &Qw);
    FMat I3b = fmat_identity(3);
    CHECK("fmat qr wide orthonormal", fmat_near(&QwTQw, &I3b, 1e-4f));

    // Symmetric eigen
    FMat S = fmat_from_array(3, 3, (float[]){2, -1, 0, -1, 2, -1, 0, -1, 2});
    FMat vals;
    FMat vecs;
    CHECK("fmat eigh", fmat_eigen_symmetric(&S, &vals, &vecs));
    CHECK("fmat eigh sorted", test_get(&vals, 0, 0) >= test_get(&vals, 1, 0) &&
                                  test_get(&vals, 1, 0) >= test_get(&vals, 2, 0));
    FMat VecsT = fmat_transpose(&vecs);
    FMat VtV = fmat_mul(&VecsT, &vecs);
    FMat Ie = fmat_identity(3);
    CHECK("fmat eigh vectors orthonormal", fmat_near(&VtV, &Ie, 1e-4f));
    FMat AV = fmat_mul(&S, &vecs);
    FMat VD = fmat_copy(&vecs);
    for (size_t c = 0; c < 3; c++) {
        for (size_t r = 0; r < 3; r++) {
            fmat_set(&VD, r, c, test_get(&VD, r, c) * test_get(&vals, c, 0));
        }
    }
    CHECK("fmat eigh A*V=V*D", fmat_near(&AV, &VD, 1e-4f));

    // SVD-derived helpers
    FMat lowrank = fmat_from_array(3, 3, (float[]){1, 2, 3, 2, 4, 6, 3, 6, 9});
    CHECK("fmat rank", fmat_rank(&lowrank, 1e-4f) == 1);
    FMat pinv;
    CHECK("fmat pinv_tol", fmat_pinv_tol(&lowrank, 1e-4f, &pinv));
    FMat pp = fmat_mul(&lowrank, &pinv);
    FMat ppp = fmat_mul(&pp, &lowrank);
    CHECK("fmat pinv_tol property A*A+*A=A", fmat_near(&ppp, &lowrank, 1e-3f));
    fmat_destroy(&pp);
    fmat_destroy(&ppp);
    CHECK("fmat condition number", fmat_condition_number(&I3) < 1.001f);
    FMat gram = fmat_gram(&B);
    CHECK("fmat gram", gram.rows == 2 && gram.cols == 2);
    FMat cov = fmat_covariance(&tall);
    CHECK("fmat covariance", cov.rows == 3 && cov.cols == 3);
    FMat av = fmat_from_array(2, 1, (float[]){1, 2});
    FMat bv = fmat_from_array(2, 1, (float[]){3, 4});
    FMat outer = fmat_outer(&av, &bv);
    CHECK("fmat outer", test_get(&outer, 1, 1) == 8.0f && test_get(&outer, 0, 1) == 4.0f);

    FMat all[] = {L,       U,        P,     PA,      LU,   Ainv, prod, I,    B,       X,
                  AX,      singular, bogus, SPD,     chol, Lt,   LLt,  csol, spd_res, neg2,
                  cholbad, tall,     Q,     R,       Qt,   QtQ,  I3,   QR,   wide,    Qw,
                  Rw,      QRw,      QwT,   QwTQw,   I3b,  S,    vals, vecs, VecsT,   VtV,
                  Ie,      AV,       VD,    lowrank, pinv, gram, cov,  av,   bv,      outer};
    for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); i++) fmat_destroy(&all[i]);
    fmat_destroy(&A);
}

/**
 * @brief Tests ML primitives: activations, losses, optimizers, conv/pooling.
 *
 * Verifies activation functions and finite-difference gradients, log-softmax,
 * in-place softmax, MAE/Huber/BCE/logit CE/sparse CE and logit gradients,
 * SGD, gradient norm clipping, Adam convergence, conv2d via im2col, col2im
 * adjoint identity, and max-pool forward/backward routing.
 */
static void test_fmat_ml_ext(void) {
    FMat m = fmat_from_array(2, 2, (float[]){-2, 1, 0, 4});
    FMat lr = fmat_leaky_relu(&m, 0.1f);
    FMat lr_expected = fmat_from_array(2, 2, (float[]){-0.2f, 1.0f, 0.0f, 4.0f});
    CHECK("leaky relu", fmat_near(&lr, &lr_expected, 1e-6f));
    FMat gelu = fmat_gelu(&m);
    FMat gelu_expected = fmat_from_array(
        2, 2, (float[]){fml_gelu_f(-2.0f), fml_gelu_f(1.0f), 0.0f, fml_gelu_f(4.0f)});
    CHECK("gelu", fmat_near(&gelu, &gelu_expected, 1e-5f));
    FMat sw = fmat_swish(&m);
    FMat sw_expected = fmat_from_array(
        2, 2, (float[]){fml_swish_f(-2.0f), fml_swish_f(1.0f), 0.0f, fml_swish_f(4.0f)});
    CHECK("swish", fmat_near(&sw, &sw_expected, 1e-5f));
    FMat sp = fmat_softplus(&m);
    FMat sp_expected = fmat_from_array(2, 2,
                                       (float[]){fml_softplus_f(-2.0f), fml_softplus_f(1.0f),
                                                 fml_softplus_f(0.0f), fml_softplus_f(4.0f)});
    CHECK("softplus", fmat_near(&sp, &sp_expected, 1e-5f));
    FMat elu = fmat_elu(&m, 1.0f);
    FMat elu_expected = fmat_from_array(2, 2, (float[]){expf(-2.0f) - 1.0f, 1.0f, 0.0f, 4.0f});
    CHECK("elu", fmat_near(&elu, &elu_expected, 1e-5f));
    const float h = 1e-3f;
    CHECK("activation gradients",
          nearf(fml_gelu_grad_f(0.5f), (fml_gelu_f(0.5f + h) - fml_gelu_f(0.5f - h)) / (2.0f * h),
                1e-3f) &&
              nearf(fml_swish_grad_f(1.0f),
                    (fml_swish_f(1.0f + h) - fml_swish_f(1.0f - h)) / (2.0f * h), 1e-3f) &&
              nearf(fml_sigmoid_grad_f(0.0f), 0.25f, 1e-6f) &&
              nearf(fml_relu_grad_f(-1.0f), 0.0f, 0));

    FMat logits = fmat_from_array(2, 3, (float[]){1, 2, 3, 100, 100, 100});
    FMat probs = fmat_softmax_rows(&logits);
    FMat logp = fmat_log_softmax_rows(&logits);
    FMat expected_logp = fmat_log(&probs);
    CHECK("log softmax", fmat_near(&logp, &expected_logp, 1e-4f));
    FMat probs_ip = fmat_copy(&logits);
    CHECK("softmax ip", fmat_softmax_rows_ip(&probs_ip) && fmat_near(&probs, &probs_ip, 1e-5f));

    FMat labels = fmat_from_array(2, 3, (float[]){0, 0, 1, 1.0f / 3, 1.0f / 3, 1.0f / 3});
    // Row 0 probs are softmax([1,2,3]), row 1 uniform.
    FMat onehot = fmat_from_array(2, 3, (float[]){0, 0, 1, 1.0f / 3, 1.0f / 3, 1.0f / 3});
    FMat diff = fmat_sub(&probs, &onehot);
    fmat_abs_ip(&diff);
    CHECK("mae", nearf(fmat_mae(&probs, &onehot), fmat_mean_all(&diff), 1e-5f));
    // Huber with delta=1: squared for small errors, linear for large.
    FMat huber_zero = fmat_from_array(1, 2, (float[]){0.0f, 0.0f});
    FMat huber_pred = fmat_from_array(1, 2, (float[]){0.5f, -0.5f});
    CHECK("huber quadratic", nearf(fmat_huber(&huber_zero, &huber_pred, 1.0f), 0.125f, 1e-5f));
    fmat_destroy(&huber_zero);
    fmat_destroy(&huber_pred);
    fmat_destroy(&diff);
    FMat bce = fmat_from_array(1, 2, (float[]){0.5f, 0.5f});
    FMat bl = fmat_from_array(1, 2, (float[]){1.0f, 0.0f});
    CHECK("binary cross entropy", nearf(fmat_binary_cross_entropy(&bce, &bl), logf(2.0f), 1e-5f));
    float ce_soft = fmat_cross_entropy(&probs, &labels);
    float ce_logits = fmat_cross_entropy_logits(&logits, &labels);
    CHECK("cross entropy logits", nearf(ce_soft, ce_logits, 1e-4f));
    size_t sl[2] = {2, 0};
    FMat labels_oh = fmat_one_hot(2, 3, sl);
    CHECK("sparse cross entropy", nearf(fmat_cross_entropy_sparse(&logits, sl),
                                        fmat_cross_entropy_logits(&logits, &labels_oh), 1e-5f));
    FMat ce_grad;
    CHECK("cross entropy logits grad",
          fmat_cross_entropy_logits_grad(&logits, &labels_oh, &ce_grad));
    FMat ce_probs = fmat_softmax_rows(&logits);
    FMat expect_grad = fmat_sub(&ce_probs, &labels_oh);
    fmat_scale_ip(&expect_grad, 0.5f);
    CHECK("cross entropy logits grad values", fmat_near(&ce_grad, &expect_grad, 1e-5f));
    fmat_destroy(&ce_probs);
    fmat_destroy(&expect_grad);
    fmat_destroy(&ce_grad);

    // Optimizers
    FMat param = fmat_from_array(2, 2, (float[]){1, 2, 3, 4});
    FMat grad = fmat_from_array(2, 2, (float[]){1, 1, 1, 1});
    CHECK("sgd step", fmat_sgd_step(&param, &grad, 0.1f, 0.5f));
    CHECK("sgd values", nearf(test_get(&param, 0, 0), 1.0f - (0.1f * (1.0f + 0.5f)), 1e-5f));
    CHECK("clip grad norm", nearf(fmat_clip_grad_norm(&grad, 1.0f), 2.0f, 1e-5f) &&
                                nearf(fmat_norm_frobenius(&grad), 1.0f, 1e-5f));

    FMat p1 = fmat_from_array(1, 1, (float[]){5.0f});
    FMat g1 = fmat_from_array(1, 1, (float[]){0.0f});
    FMatAdam adam;
    CHECK("adam init", fmat_adam_init(&adam, 1, 1));
    for (int i = 0; i < 200; i++) {
        fmat_set(&g1, 0, 0, test_get(&p1, 0, 0) - 1.0f);  // minimize (p - 1)^2 / 2
        fmat_adam_step(&adam, &p1, &g1, 0.1f);
    }
    CHECK("adam converges", nearf(test_get(&p1, 0, 0), 1.0f, 0.05f));
    CHECK("adam step count", adam.t == 200);
    fmat_adam_destroy(&adam);

    // Convolution primitives
    FMat img = fmat_create(9, 1);  // 1x3x3 single channel
    fmat_set(&img, 4, 0, 1.0f);    // center impulse
    FMat k = fmat_create(9, 1);    // 3x3 x 1 channel -> 1 output channel
    fmat_set(&k, 4, 0, 1.0f);      // identity kernel
    FMat conv = fmat_conv2d(&img, &k, 3, 3, 3, 3, 1, 1);
    CHECK("conv2d identity impulse", conv.rows == 9 && nearf(test_get(&conv, 4, 0), 1.0f, 1e-6f) &&
                                         nearf(test_get(&conv, 0, 0), 0.0f, 1e-6f));

    FMat cols = fmat_im2col(&img, 3, 3, 3, 3, 1, 1);
    CHECK("im2col shape", cols.rows == 9 && cols.cols == 9);
    FMat rand_cols = fmat_create(cols.rows, cols.cols);
    for (size_t i = 0; i < rand_cols.rows * rand_cols.cols; i++) {
        rand_cols.data[i] = sinf((float)i * 0.37f);
    }
    FMat adj = fmat_col2im(&rand_cols, 3, 3, 1, 3, 3, 1, 1);
    CHECK("col2im inner product adjoint",
          nearf(fmat_dot(&cols, &rand_cols), fmat_dot(&img, &adj), 1e-4f));

    FMat pool_in =
        fmat_from_array(16, 1, (float[]){1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16});
    size_t ph = 0;
    size_t pw = 0;
    FMat pooled = fmat_maxpool2d(&pool_in, 4, 4, 2, 2, 2, 2, &ph, &pw);
    CHECK("maxpool shape/values", ph == 2 && pw == 2 && test_get(&pooled, 0, 0) == 6.0f &&
                                      test_get(&pooled, 1, 0) == 8.0f &&
                                      test_get(&pooled, 3, 0) == 16.0f);
    FMat pgrad = fmat_from_array(4, 1, (float[]){1, 2, 3, 4});
    FMat pback = fmat_maxpool2d_backward(&pool_in, &pgrad, 4, 4, 2, 2, 2, 2);
    CHECK("maxpool backward",
          pback.rows == 16 && pback.cols == 1 && nearf(test_get(&pback, 5, 0), 1.0f, 0) &&
              nearf(test_get(&pback, 15, 0), 4.0f, 0) && nearf(fmat_sum_all(&pback), 10.0f, 1e-5f));

    fmat_destroy(&m);
    fmat_destroy(&lr);
    fmat_destroy(&lr_expected);
    fmat_destroy(&gelu);
    fmat_destroy(&gelu_expected);
    fmat_destroy(&sw);
    fmat_destroy(&sw_expected);
    fmat_destroy(&sp);
    fmat_destroy(&sp_expected);
    fmat_destroy(&elu);
    fmat_destroy(&elu_expected);
    fmat_destroy(&logits);
    fmat_destroy(&probs);
    fmat_destroy(&logp);
    fmat_destroy(&expected_logp);
    fmat_destroy(&probs_ip);
    fmat_destroy(&labels);
    fmat_destroy(&onehot);
    fmat_destroy(&bce);
    fmat_destroy(&bl);
    fmat_destroy(&labels_oh);
    fmat_destroy(&param);
    fmat_destroy(&grad);
    fmat_destroy(&p1);
    fmat_destroy(&g1);
    fmat_destroy(&img);
    fmat_destroy(&k);
    fmat_destroy(&conv);
    fmat_destroy(&cols);
    fmat_destroy(&rand_cols);
    fmat_destroy(&adj);
    fmat_destroy(&pool_in);
    fmat_destroy(&pooled);
    fmat_destroy(&pgrad);
    fmat_destroy(&pback);
}

/**
 * @brief Tests ray and intersection geometry helpers.
 *
 * Covers ray_at, ray/plane, ray/sphere (hit and miss), ray/AABB (hit/miss),
 * Moller-Trumbore ray/triangle with barycentric outputs, and world-space
 * screen picking rays through a perspective camera.
 */
static void test_geometry_ext(void) {
    Ray r = {(Vec3){0, 0, 5}, (Vec3){0, 0, -1}};
    Vec3 p = ray_at(r, 3.0f);
    CHECK("ray_at", vec3_near(p, (Vec3){0, 0, 2}, 1e-6f));

    float t = 0;
    CHECK("ray plane",
          ray_plane_intersect(r, (Vec3){0, 0, 0}, (Vec3){0, 0, 1}, &t) && nearf(t, 5.0f, 1e-5f));

    float tn = 0;
    float tf = 0;
    CHECK("ray sphere hit", ray_sphere_intersect(r, (Vec3){0, 0, 0}, 1.0f, &tn, &tf) &&
                                nearf(tn, 4.0f, 1e-5f) && nearf(tf, 6.0f, 1e-5f));
    CHECK("ray sphere miss", !ray_sphere_intersect(r, (Vec3){2, 0, 0}, 0.5f, &tn, &tf));

    AABB box = {{-1, -1, -1}, {1, 1, 1}};
    CHECK("ray aabb hit",
          ray_aabb_intersect(r, box, &tn, &tf) && nearf(tn, 4.0f, 1e-5f) && nearf(tf, 6.0f, 1e-5f));
    CHECK("ray aabb miss", !ray_aabb_intersect(r, (AABB){{2, 2, 2}, {3, 3, 3}}, &tn, &tf));

    float tu = 0;
    float tv = 0;
    CHECK("ray triangle hit", ray_triangle_intersect(r, (Vec3){-1, -1, 0}, (Vec3){1, -1, 0},
                                                     (Vec3){0, 1, 0}, &t, &tu, &tv) &&
                                  nearf(t, 5.0f, 1e-5f) && nearf(tu, 0.25f, 1e-4f) &&
                                  nearf(tv, 0.5f, 1e-4f));
    CHECK("ray triangle miss", !ray_triangle_intersect(r, (Vec3){2, 2, 0}, (Vec3){3, 2, 0},
                                                       (Vec3){2, 3, 0}, &t, &tu, &tv));

    Mat4 view = mat4_look_at(vec3_load((Vec3){0, 0, 5}), vec3_load((Vec3){0, 0, 0}),
                             vec3_load((Vec3){0, 1, 0}));
    Mat4 proj = mat4_perspective(60.0f * SOLIDC_DEG2RAD, 4.0f / 3.0f, 0.1f, 100.0f);
    Mat4 vp = mat4_mul(proj, view);
    Ray sr = mat4_screen_ray(mat4_inverse(vp), 400.0f, 300.0f, 800.0f, 600.0f);
    CHECK("screen ray center forward", nearf(sr.direction.x, 0, 1e-4f) &&
                                           nearf(sr.direction.y, 0, 1e-4f) &&
                                           nearf(sr.direction.z, -1.0f, 1e-4f));
}

/**
 * @brief Runs all extended math test suites and reports pass/fail counts.
 *
 * @return 0 if all checks pass; 1 on any failure (CHECK exits early on fail).
 */
int main(void) {
    test_vec_ext();
    test_matrix_ext();
    test_quat_ext();
    test_fmat_core_ext();
    test_fmat_linalg_ext();
    test_fmat_ml_ext();
    test_geometry_ext();
    printf("math_ext_test: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
