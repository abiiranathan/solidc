/**
 * @file linear_alg.h
 * @brief Linear algebra operations and utilities.
 */

#ifndef LINEAR_ALG_H
#define LINEAR_ALG_H

#ifdef __cplusplus
extern "C" {
#endif

#include "matrix.h"
#include "vec.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/**
 * Orthonormal basis consisting of three mutually perpendicular unit vectors.
 * Forms a right-handed coordinate system.
 */
typedef struct {
    Vec3 v0; /**< Right vector. */
    Vec3 v1; /**< Up vector. */
    Vec3 v2; /**< Forward vector. */
} OrthonormalBasis;

/**
 * Constructs an orthonormal basis from two input vectors using Gram-Schmidt orthogonalization.
 */
static inline OrthonormalBasis orthonormalize(Vec3 v0, Vec3 v1) {
    SimdVec3 sv0 = vec3_load(v0);
    SimdVec3 sv1 = vec3_load(v1);

    sv0 = vec3_normalize(sv0);

    float dot = vec3_dot(sv0, sv1);
    sv1 = vec3_sub(sv1, vec3_mul(sv0, dot));
    sv1 = vec3_normalize(sv1);

    SimdVec3 sv2 = vec3_cross(sv0, sv1);

    return (OrthonormalBasis){vec3_store(sv0), vec3_store(sv1), vec3_store(sv2)};
}

/**
 * Result of eigenvalue decomposition for a 3x3 matrix.
 */
typedef struct {
    Vec3 eigenvalues;  /**< Eigenvalues (x, y, z). */
    Mat3 eigenvectors; /**< Eigenvectors stored as columns. */
} EigenDecomposition;

/**
 * Computes eigenvalues/vectors of a symmetric 3x3 matrix using Jacobi iteration.
 */
static inline EigenDecomposition mat3_eigen_symmetric(Mat3 A) {
    EigenDecomposition result;
    Mat3 V = mat3_identity();

    const int MAX_ITERS = 32;
    const float EPSILON = 1e-10f;

    for (int iter = 0; iter < MAX_ITERS; ++iter) {
        int p = 0;
        int q = 1;
        float max = fabsf(A.m[0][1]);

        if (fabsf(A.m[0][2]) > max) {
            p = 0;
            q = 2;
            max = fabsf(A.m[0][2]);
        }
        if (fabsf(A.m[1][2]) > max) {
            p = 1;
            q = 2;
            max = fabsf(A.m[1][2]);
        }

        if (max < EPSILON) break;

        float app = A.m[p][p];
        float aqq = A.m[q][q];
        float apq = A.m[p][q];

        float phi = 0.5f * atanf((2.0f * apq) / (aqq - app + 1e-20f));
        float c = cosf(phi);
        float s = sinf(phi);

        for (int r = 0; r < 3; ++r) {
            float arp = A.m[r][p];
            float arq = A.m[r][q];
            A.m[r][p] = (c * arp) - (s * arq);
            A.m[r][q] = (s * arp) + (c * arq);
        }

        for (int r = 0; r < 3; ++r) {
            float arp = A.m[p][r];
            float arq = A.m[q][r];
            A.m[p][r] = (c * arp) - (s * arq);
            A.m[q][r] = (s * arp) + (c * arq);
        }

        A.m[p][p] = (c * c * app) - (2 * s * c * apq) + (s * s * aqq);
        A.m[q][q] = (s * s * app) + (2 * s * c * apq) + (c * c * aqq);
        A.m[p][q] = A.m[q][p] = 0.0f;

        for (int r = 0; r < 3; ++r) {
            float vrp = V.m[r][p];
            float vrq = V.m[r][q];
            V.m[r][p] = (c * vrp) - (s * vrq);
            V.m[r][q] = (s * vrp) + (c * vrq);
        }
    }

    result.eigenvalues = (Vec3){A.m[0][0], A.m[1][1], A.m[2][2]};
    result.eigenvectors = V;
    return result;
}

/**
 * Computes Singular Value Decomposition (SVD) of a 3x3 matrix.
 */
static inline void mat3_svd(Mat3 A, Mat3* U, Vec3* S, Mat3* V) {
    Mat3 ATA = {0};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            ATA.m[i][j] = 0.0f;
            for (int k = 0; k < 3; ++k) {
                ATA.m[i][j] += A.m[i][k] * A.m[j][k];
            }
        }
    }

    EigenDecomposition ed = mat3_eigen_symmetric(ATA);
    *V = ed.eigenvectors;

    int order[3] = {0, 1, 2};
    float vals[3] = {ed.eigenvalues.x, ed.eigenvalues.y, ed.eigenvalues.z};

    for (int i = 0; i < 2; ++i) {
        for (int j = i + 1; j < 3; ++j) {
            if (vals[order[i]] < vals[order[j]]) {
                int tmp = order[i];
                order[i] = order[j];
                order[j] = tmp;
            }
        }
    }

    Vec3 sorted_eigen = {vals[order[0]], vals[order[1]], vals[order[2]]};

    Mat3 V_sorted = {0};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            V_sorted.m[i][j] = V->m[order[i]][j];
        }
    }
    *V = V_sorted;

    S->x = sqrtf(fmaxf(0.0f, sorted_eigen.x));
    S->y = sqrtf(fmaxf(0.0f, sorted_eigen.y));
    S->z = sqrtf(fmaxf(0.0f, sorted_eigen.z));

    SimdVec3 colA[3] = {vec3_load((Vec3){A.m[0][0], A.m[0][1], A.m[0][2]}),
                        vec3_load((Vec3){A.m[1][0], A.m[1][1], A.m[1][2]}),
                        vec3_load((Vec3){A.m[2][0], A.m[2][1], A.m[2][2]})};

    const float sigmas[3] = {S->x, S->y, S->z};
    for (int i = 0; i < 3; ++i) {
        float sigma = sigmas[i];
        if (sigma > 1e-6f) {
            Vec3 v_col = {V->m[i][0], V->m[i][1], V->m[i][2]};
            SimdVec3 Av = vec3_add(vec3_add(vec3_mul(colA[0], v_col.x), vec3_mul(colA[1], v_col.y)),
                                   vec3_mul(colA[2], v_col.z));
            SimdVec3 u_col = vec3_mul(Av, 1.0f / sigma);
            Vec3 res = vec3_store(u_col);
            U->m[i][0] = res.x;
            U->m[i][1] = res.y;
            U->m[i][2] = res.z;
        } else {
            U->m[i][0] = U->m[i][1] = U->m[i][2] = 0.0f;
        }
    }

    if (S->y > 1e-6f && S->z < 1e-6f) {
        SimdVec3 u0 = vec3_load((Vec3){U->m[0][0], U->m[0][1], U->m[0][2]});
        SimdVec3 u1 = vec3_load((Vec3){U->m[1][0], U->m[1][1], U->m[1][2]});
        SimdVec3 u2 = vec3_cross(u0, u1);
        Vec3 res = vec3_store(u2);
        U->m[2][0] = res.x;
        U->m[2][1] = res.y;
        U->m[2][2] = res.z;
    }

    if (mat3_determinant(*U) < 0.0f) {
        U->m[2][0] = -U->m[2][0];
        U->m[2][1] = -U->m[2][1];
        U->m[2][2] = -U->m[2][2];
    }
}

/**
 * Computes QR decomposition of a 4x4 matrix using SIMD Gram-Schmidt.
 * A = Q * R
 */
static inline void mat4_qr(Mat4 A, Mat4* Q, Mat4* R) {
    SimdVec4 v[4];
    SimdVec4 q[4];
    for (int i = 0; i < 4; ++i) {
        v[i].v = A.cols[i];
    }

    for (int i = 0; i < 4; ++i) {
        q[i] = v[i];
        for (int j = 0; j < i; ++j) {
            float r = vec4_dot(q[j], v[i]);
            // Write to Upper Triangle (Col i, Row j)
            // Assuming Mat4 m[col][row], this is m[i][j]
            R->m[i][j] = r;
            q[i] = vec4_sub(q[i], vec4_mul(q[j], r));
        }

        float norm = vec4_length(q[i]);
        if (norm < 1e-6f) norm = 1e-6f;

        R->m[i][i] = norm;
        q[i] = vec4_mul(q[i], 1.0f / norm);

        // Zero the Lower Triangle (Col j, Row i where i > j)
        for (int j = 0; j < i; ++j) {
            R->m[j][i] = 0.0f;
        }
    }

    for (int i = 0; i < 4; ++i) {
        Q->cols[i] = q[i].v;
    }
}

/**
 * Computes the dominant eigenpair of a 4x4 matrix using SIMD power iteration.
 */
static inline void mat4_power_iteration(Mat4 A, Vec4* eigenvector, float* eigenvalue, int max_iter,
                                        float tol) {
    SimdVec4 v = vec4_load((Vec4){1.0f, 0.0f, 0.0f, 0.0f});
    SimdVec4 Av;
    float lambda_old = 0.0f;

    for (int iter = 0; iter < max_iter; ++iter) {
        Vec4 v_scalar = vec4_store(v);
        Vec4 Av_scalar = mat4_mul_vec4(A, v_scalar);
        Av = vec4_load(Av_scalar);

        *eigenvalue = vec4_dot(Av, v);
        Av = vec4_normalize(Av);

        if (fabsf(*eigenvalue - lambda_old) < tol) {
            break;
        }
        lambda_old = *eigenvalue;
        v = Av;
    }

    *eigenvector = vec4_store(v);
}

static inline float mat4_norm_frobenius(Mat4 A) {
    SimdVec4 c0 = {.v = A.cols[0]};
    SimdVec4 c1 = {.v = A.cols[1]};
    SimdVec4 c2 = {.v = A.cols[2]};
    SimdVec4 c3 = {.v = A.cols[3]};

    float sum = 0.0f;
    sum += vec4_dot(c0, c0);
    sum += vec4_dot(c1, c1);
    sum += vec4_dot(c2, c2);
    sum += vec4_dot(c3, c3);

    return sqrtf(sum);
}

static inline bool mat3_is_positive_definite(Mat3 A) {
    if (A.m[0][0] <= 0.0f) return false;
    float det2 = (A.m[0][0] * A.m[1][1]) - (A.m[1][0] * A.m[0][1]);
    if (det2 <= 0.0f) return false;
    if (mat3_determinant(A) <= 0.0f) return false;
    return true;
}

static inline float mat4_condition_number(Mat4 A) {
    float norm_A = mat4_norm_frobenius(A);
    Mat4 A_inv = mat4_inverse(A);
    float norm_A_inv = mat4_norm_frobenius(A_inv);
    return norm_A * norm_A_inv;
}

// --- LU Decomposition & Solving ---

static inline bool mat4_lu(Mat4 A, Mat4* L, Mat4* U, Mat4* P) {
    const float tolerance = 1e-6f;
    *U = A;
    *L = mat4_identity();
    *P = mat4_identity();

    for (int k = 0; k < 4; ++k) {
        int pivot_row = k;
        float max_val = fabsf(U->m[k][k]);
        for (int i = k + 1; i < 4; ++i) {
            float val = fabsf(U->m[k][i]);
            if (val > max_val) {
                max_val = val;
                pivot_row = i;
            }
        }

        if (max_val < tolerance) return false;

        if (pivot_row != k) {
            for (int j = 0; j < 4; ++j) {
                float tmp;
                tmp = U->m[j][k];
                U->m[j][k] = U->m[j][pivot_row];
                U->m[j][pivot_row] = tmp;
                tmp = P->m[j][k];
                P->m[j][k] = P->m[j][pivot_row];
                P->m[j][pivot_row] = tmp;
                if (j < k) {
                    tmp = L->m[j][k];
                    L->m[j][k] = L->m[j][pivot_row];
                    L->m[j][pivot_row] = tmp;
                }
            }
        }

        for (int i = k + 1; i < 4; ++i) {
            float factor = U->m[k][i] / U->m[k][k];
            L->m[k][i] = factor;
            for (int j = k; j < 4; ++j) {
                U->m[j][i] -= factor * U->m[j][k];
            }
        }
    }
    return true;
}

static inline Vec4 forward_substitution_mat4(Mat4 L, Vec4 b) {
    Vec4 x;
    x.x = b.x / L.m[0][0];
    x.y = (b.y - (L.m[0][1] * x.x)) / L.m[1][1];
    x.z = (b.z - ((L.m[0][2] * x.x) + (L.m[1][2] * x.y))) / L.m[2][2];
    x.w = (b.w - ((L.m[0][3] * x.x) + (L.m[1][3] * x.y) + (L.m[2][3] * x.z))) / L.m[3][3];
    return x;
}

static inline Vec4 backward_substitution_mat4(Mat4 U, Vec4 b) {
    Vec4 x;
    x.w = b.w / U.m[3][3];
    x.z = (b.z - (U.m[3][2] * x.w)) / U.m[2][2];
    x.y = (b.y - ((U.m[2][1] * x.z) + (U.m[3][1] * x.w))) / U.m[1][1];
    x.x = (b.x - ((U.m[1][0] * x.y) + (U.m[2][0] * x.z) + (U.m[3][0] * x.w))) / U.m[0][0];
    return x;
}

static inline Vec4 mat4_solve(Mat4 A, Vec4 b) {
    Mat4 L;
    Mat4 U;
    Mat4 P;
    if (!mat4_lu(A, &L, &U, &P)) {
        return (Vec4){0};
    }
    Vec4 Pb;
    Pb.x = (P.m[0][0] * b.x) + (P.m[1][0] * b.y) + (P.m[2][0] * b.z) + (P.m[3][0] * b.w);
    Pb.y = (P.m[0][1] * b.x) + (P.m[1][1] * b.y) + (P.m[2][1] * b.z) + (P.m[3][1] * b.w);
    Pb.z = (P.m[0][2] * b.x) + (P.m[1][2] * b.y) + (P.m[2][2] * b.z) + (P.m[3][2] * b.w);
    Pb.w = (P.m[0][3] * b.x) + (P.m[1][3] * b.y) + (P.m[2][3] * b.z) + (P.m[3][3] * b.w);

    Vec4 y = forward_substitution_mat4(L, Pb);
    return backward_substitution_mat4(U, y);
}

static inline Vec3 mat3_solve(Mat3 A, Vec3 b) {
    Mat3 L;
    Mat3 U;
    Mat3 P;
    if (!mat3_lu(A, &L, &U, &P)) return (Vec3){0};

    Vec3 Pb;
    Pb.x = (P.m[0][0] * b.x) + (P.m[1][0] * b.y) + (P.m[2][0] * b.z);
    Pb.y = (P.m[0][1] * b.x) + (P.m[1][1] * b.y) + (P.m[2][1] * b.z);
    Pb.z = (P.m[0][2] * b.x) + (P.m[1][2] * b.y) + (P.m[2][2] * b.z);

    Vec3 y = forward_substitution_mat3(L, Pb);
    return backward_substitution_mat3(U, y);
}

/* ==================================================
   Graphics Extensions
   ================================================== */

/**
 * @brief Decomposes a TRS model matrix into scale, rotation, and translation.
 *
 * Inverse of mat4_compose(). The matrix is assumed to have the form T*R*S
 * (no skew/shear), which is what scene graphs produce.
 *
 * @param[in]  m           Model matrix to decompose.
 * @param[out] out_scale   Absolute scale per axis. Negative X indicates a
 *                         mirrored transform (negative determinant).
 * @param[out] out_rotation Unit rotation quaternion.
 * @param[out] out_translation World position.
 */
static inline void mat4_decompose(Mat4 m, Vec3* out_scale, Quat* out_rotation,
                                  Vec3* out_translation) {
    SimdVec3 c0 = {.v = m.cols[0]};
    SimdVec3 c1 = {.v = m.cols[1]};
    SimdVec3 c2 = {.v = m.cols[2]};
    SimdVec3 c3 = {.v = m.cols[3]};

    *out_translation = vec3_store(c3);

    // Scale is the length of each rotated basis column.
    float sx = vec3_length(c0);
    float sy = vec3_length(c1);
    float sz = vec3_length(c2);

    // Mirror detection via the sign of the upper-3x3 determinant.
    Mat3 rot_only;
    if (sx > 1e-12f && sy > 1e-12f && sz > 1e-12f) {
        rot_only = (Mat3){{{c0.x / sx, c0.y / sx, c0.z / sx},
                           {c1.x / sy, c1.y / sy, c1.z / sy},
                           {c2.x / sz, c2.y / sz, c2.z / sz}}};
        if (mat3_determinant(rot_only) < 0.0f) {
            sx = -sx;
            // Re-normalize column 0 with the corrected sign.
            rot_only.m[0][0] = -rot_only.m[0][0];
            rot_only.m[0][1] = -rot_only.m[0][1];
            rot_only.m[0][2] = -rot_only.m[0][2];
        }
    } else {
        rot_only = mat3_identity();
    }

    *out_scale = (Vec3){sx, sy, sz};

    Mat4 rot4 = mat4_identity();
    for (int c = 0; c < 3; c++) {
        for (int r = 0; r < 3; r++) {
            rot4.m[c][r] = rot_only.m[c][r];
        }
    }
    *out_rotation = quat_from_mat4(rot4);
}

/**
 * @brief Builds a tangent-space orthonormal basis around a surface normal.
 *
 * Returns two unit vectors perpendicular to @p normal (and to each other),
 * suitable for tangent/bitangent frames in normal mapping, TBN matrices,
 * and hemisphere sampling.
 *
 * @param normal Surface normal (normalized internally; zero-safe).
 * @return OrthonormalBasis with v0 = tangent, v1 = bitangent, v2 = normal.
 */
static inline OrthonormalBasis basis_from_normal(Vec3 normal) {
    SimdVec3 n = vec3_load(normal);
    float len_sq = vec3_length_sq(n);
    if (len_sq < 1e-12f) {
        return (OrthonormalBasis){(Vec3){1, 0, 0}, (Vec3){0, 1, 0}, (Vec3){0, 0, 1}};
    }
    n = vec3_mul(n, 1.0f / sqrtf(len_sq));

    // Pick the world axis the normal is LEAST parallel to so the cross
    // product is well-conditioned.
    SimdVec3 helper = (fabsf(n.x) < 0.9f) ? vec3_load((Vec3){1, 0, 0}) : vec3_load((Vec3){0, 1, 0});

    SimdVec3 tangent = vec3_normalize(vec3_cross(helper, n));
    SimdVec3 bitangent = vec3_cross(n, tangent);

    return (OrthonormalBasis){vec3_store(tangent), vec3_store(bitangent), vec3_store(n)};
}

/* ==================================================
   General Dense Matrix (row-major) & SVD
   ================================================== */

/**
 * @struct FMat
 * @brief Dynamically allocated dense float matrix in row-major order.
 *
 * Complements the fixed-size Mat3/Mat4 types when dimensions are only
 * known at runtime. Storage is a single malloc'd block; free it with
 * fmat_destroy(). All fmat_* functions are NOT thread-safe on the same
 * instance (like most container types here).
 */
typedef struct {
    size_t rows;
    size_t cols;
    float* data; /**< Row-major element block, rows * cols floats. */
} FMat;

/**
 * @brief Creates a zero-initialized rows x cols matrix.
 * @return The matrix; check .data == NULL to detect allocation failure.
 */
static inline FMat fmat_create(size_t rows, size_t cols) {
    FMat m = {rows, cols, NULL};
    if (rows > 0 && cols > 0) {
        m.data = (float*)calloc(rows * cols, sizeof(float));
    }
    return m;
}

/** @brief Frees the matrix's storage and resets it to an empty state. Safe on empty matrices. */
static inline void fmat_destroy(FMat* m) {
    if (m) {
        free(m->data);
        m->data = NULL;
        m->rows = 0;
        m->cols = 0;
    }
}

/** @brief True if the matrix holds allocated storage. */
static inline bool fmat_valid(const FMat* m) {
    return (m && m->rows > 0 && m->cols > 0 && m->data != NULL) != 0;
}

/**
 * @brief Element access (row, col), zero-indexed.
 * @warning No bounds checking — caller must ensure r < rows, c < cols.
 */
static inline float fmat_get(const FMat* m, size_t r, size_t c) {
    return m->data[(r * m->cols) + c];
}

/** @brief Element write (row, col), zero-indexed. */
static inline void fmat_set(FMat* m, size_t r, size_t c, float v) {
    m->data[(r * m->cols) + c] = v;
}

/**
 * @brief Creates a new matrix initialized from a row-major value array.
 * @param values Must contain at least rows * cols floats.
 */
static inline FMat fmat_from_array(size_t rows, size_t cols, const float* values) {
    FMat m = fmat_create(rows, cols);
    if (m.data && values) {
        for (size_t i = 0; i < rows * cols; i++) m.data[i] = values[i];
    }
    return m;
}

/** @brief Deep copy of a matrix. Returns an invalid matrix if src is invalid or allocation fails.
 */
static inline FMat fmat_copy(const FMat* src) {
    if (!fmat_valid(src)) {
        FMat empty = {0, 0, NULL};
        return empty;
    }
    return fmat_from_array(src->rows, src->cols, src->data);
}

/** @brief n x n identity matrix. */
static inline FMat fmat_identity(size_t n) {
    FMat m = fmat_create(n, n);
    for (size_t i = 0; i < n; i++) {
        fmat_set(&m, i, i, 1.0f);
    }
    return m;
}

/** @brief Transpose of a matrix. Returns an invalid matrix if input is invalid. */
static inline FMat fmat_transpose(const FMat* m) {
    FMat t = {0, 0, NULL};
    if (!fmat_valid(m)) return t;
    t = fmat_create(m->cols, m->rows);
    if (!t.data) return t;
    for (size_t r = 0; r < m->rows; r++) {
        for (size_t c = 0; c < m->cols; c++) {
            fmat_set(&t, c, r, fmat_get(m, r, c));
        }
    }
    return t;
}

/**
 * @brief Matrix product a * b.
 * @return New matrix, or an invalid matrix ({NULL}) on dimension mismatch
 *         or allocation failure.
 */
static inline FMat fmat_mul(const FMat* a, const FMat* b) {
    FMat out = {0, 0, NULL};
    if (!fmat_valid(a) || !fmat_valid(b) || a->cols != b->rows) return out;
    out = fmat_create(a->rows, b->cols);
    if (!out.data) return out;
    const size_t M = a->rows;
    const size_t K = a->cols;
    const size_t N = b->cols;
    const float* __restrict ad = a->data;
    const float* __restrict bd = b->data;
    float* __restrict od = out.data;
    for (size_t r = 0; r < M; r++) {
        const float* __restrict arow = ad + (r * K);
        float* __restrict orow = od + (r * N);
        for (size_t k = 0; k < K; k++) {
            const float aik = arow[k];
            if (aik == 0.0f) continue;
            const float* __restrict brow = bd + (k * N);
            for (size_t c = 0; c < N; c++) {
                orow[c] += aik * brow[c];
            }
        }
    }
    return out;
}

/**
 * @brief Copies a fixed-size Mat4 into a dynamically allocated FMat.
 * Useful for feeding Mat4 transforms into fmat_* batch operations.
 */
static inline FMat fmat_from_mat4(const Mat4* m) {
    FMat out = {0, 0, NULL};
    if (!m) return out;
    out = fmat_create(4, 4);
    if (!out.data) return out;
    // Mat4 stores column-major (m[col][row]); FMat is row-major, so the
    // copy transposes indices to keep both representing the same matrix.
    for (size_t c = 0; c < 4; c++) {
        for (size_t r = 0; r < 4; r++) {
            fmat_set(&out, r, c, m->m[c][r]);
        }
    }
    return out;
}

/**
 * @brief Transforms N homogeneous 4-component points by a 4x4 matrix.
 *
 * This is the batched vertex-transform workhorse of a software graphics
 * pipeline: instead of per-point function calls, the whole vertex buffer
 * goes through one GEMM. Points are rows [x y z w] of an N x 4 matrix.
 *
 * @param m     4 x 4 transform (e.g., model-view-projection).
 * @param points N x 4 row-major homogeneous points.
 * @return New N x 4 matrix of transformed points, or an invalid matrix
 *         ({NULL}) on bad input or allocation failure.
 */
static inline FMat fmat_batch_transform(const Mat4* m, const FMat* points) {
    if (!m || !fmat_valid(points) || points->cols != 4) {
        FMat empty = {0, 0, NULL};
        return empty;
    }
    /* Direct per-point SIMD transform: for each row-vector p,
     * p' = p * M matches mat4_mul_vec4(m, p).  Avoids the two extra
     * allocations and transpose passes of the generic GEMM route. */
    const size_t n = points->rows;
    FMat out = fmat_create(n, 4);
    if (!out.data) return out;
    Mat4 mat = *m;
    const float* __restrict src = points->data;
    float* __restrict dst = out.data;
    for (size_t i = 0; i < n; i++) {
        const float* p = src + (i * 4);
        float x = p[0];
        float y = p[1];
        float z = p[2];
        float w = p[3];
        simd_vec_t res = simd_mul(mat.cols[0], simd_set1(x));
        res = simd_add(res, simd_mul(mat.cols[1], simd_set1(y)));
        res = simd_add(res, simd_mul(mat.cols[2], simd_set1(z)));
        res = simd_add(res, simd_mul(mat.cols[3], simd_set1(w)));
        simd_store(dst + (i * 4), res);
    }
    return out;
}

/* --- One-sided Jacobi SVD internals ------------------------------------- */

enum { FMAT_SVD_MAX_SWEEPS = 60 };

/** Computes the dot product of columns i and j of a p x q row-major matrix. */
static inline float fmat_svd_col_dot(const float* data, size_t q, size_t p, size_t i, size_t j) {
    float sum = 0.0f;
    for (size_t r = 0; r < p; r++) {
        sum += data[(r * q) + i] * data[(r * q) + j];
    }
    return sum;
}

/** Rotates columns i and j of both matrices by the Givens rotation [c, s; -s, c]. */
static inline void fmat_svd_rotate_cols(float* restrict b, float* restrict v, size_t q, size_t p,
                                        size_t i, size_t j, float c, float s) {
    for (size_t r = 0; r < p; r++) {
        const float bi = b[(r * q) + i];
        const float bj = b[(r * q) + j];
        b[(r * q) + i] = (c * bi) - (s * bj);
        b[(r * q) + j] = (s * bi) + (c * bj);
    }
    for (size_t r = 0; r < q; r++) {
        // v is q x q: column rotations touch full columns.
        const float vi = v[(r * q) + i];
        const float vj = v[(r * q) + j];
        v[(r * q) + i] = (c * vi) - (s * vj);
        v[(r * q) + j] = (s * vi) + (c * vj);
    }
}

/**
 * @brief Singular Value Decomposition of an arbitrary M x N matrix.
 *
 * Computes the thin SVD A = U * diag(S) * V^T using one-sided Jacobi
 * orthogonalization, which is backward stable, accurate to ~machine
 * epsilon relative to the largest singular value, and handles rank
 * deficiency gracefully.
 *
 * Output shapes (thin SVD, k = min(m, n)):
 *   - U: m x k with orthonormal columns (left singular vectors)
 *   - S: k x 1 singular values in descending order
 *   - V: n x k with orthonormal columns (right singular vectors)
 *
 * For rank-deficient inputs, columns of U whose singular value is below
 * max_sigma * 1e-6 (or zero sigma entirely) are zeroed instead of being
 * arbitrary completions of the basis.
 *
 * @param[in]  A Input matrix (must be valid).
 * @param[out] U_out Receives the m x k left factor.
 * @param[out] S_out Receives the k x 1 singular-value vector.
 * @param[out] V_out Receives the n x n right factor.
 * @return true on success; false on invalid input, allocation failure,
 *         or failure to converge within FMAT_SVD_MAX_SWEEPS sweeps.
 *
 * @note Complexity is O(sweeps * m * n * min(m,n)); fine for moderate
 *       sizes but not a substitute for LAPACK on very large matrices.
 *
 * @example
 *   FMat a = fmat_from_array(2, 2, (float[]){4, 0, 3, -5});
 *   FMat u, s, v;
 *   fmat_svd(&a, &u, &s, &v);      // a = u diag(s) v^T
 *   ...
 *   fmat_destroy(&a); fmat_destroy(&u); fmat_destroy(&s); fmat_destroy(&v);
 */
static inline bool fmat_svd(const FMat* A, FMat* U_out, FMat* S_out, FMat* V_out) {
    if (U_out) *U_out = (FMat){0, 0, NULL};
    if (S_out) *S_out = (FMat){0, 0, NULL};
    if (V_out) *V_out = (FMat){0, 0, NULL};
    if (!fmat_valid(A) || !U_out || !S_out || !V_out) return false;

    const size_t m = A->rows;
    const size_t n = A->cols;
    const size_t k = (m < n) ? m : n;

    /*
     * One-sided Jacobi needs tall-or-square input. For wide matrices,
     * decompose A^T instead: A^T = Ub S Vb^T  =>  A = Vb S Ub^T.
     */
    const bool transposed = (m < n);
    const size_t p = transposed ? n : m;  // working row count (>= q)
    const size_t q = k;                   // working column count

    FMat B = {0, 0, NULL};     // working copy of A (or A^T), p x q
    FMat Vacc = {0, 0, NULL};  // accumulated right rotations, q x q
    FMat work_U = {0, 0, NULL};
    FMat work_S = {0, 0, NULL};
    FMat work_V = {0, 0, NULL};
    FMat Uf = {0, 0, NULL};
    FMat Sf = {0, 0, NULL};
    FMat Vf = {0, 0, NULL};  // sorted factors
    size_t* order = (size_t*)malloc(q * sizeof(size_t));

    bool ok = false;
    do {
        if (!order) break;
        if (transposed) {
            FMat At = fmat_transpose(A);
            if (!fmat_valid(&At)) break;
            B = At;  // ownership moves to B
        } else {
            B = fmat_copy(A);
            if (!fmat_valid(&B)) break;
        }

        Vacc = fmat_identity(q);
        if (!fmat_valid(&Vacc)) break;

        /* Jacobi sweeps: rotate column pairs until all are mutually
         * orthogonal (off-diagonal entries of B^T B vanish). */
        const float ortho_tol = 1e-7f;
        bool converged = false;
        for (unsigned sweep = 0; sweep < FMAT_SVD_MAX_SWEEPS && !converged; sweep++) {
            converged = true;
            for (size_t i = 0; i + 1 < q; i++) {
                for (size_t j = i + 1; j < q; j++) {
                    const float alpha = fmat_svd_col_dot(B.data, q, p, i, i);
                    const float beta = fmat_svd_col_dot(B.data, q, p, j, j);
                    const float gamma = fmat_svd_col_dot(B.data, q, p, i, j);

                    // Zero (or denormal-tiny) columns are already orthogonal
                    // to everything; rotating them would stall convergence.
                    if (alpha < 1e-20f || beta < 1e-20f) continue;
                    if (fabsf(gamma) <= ortho_tol * sqrtf(alpha * beta)) continue;

                    converged = false;
                    // Rotation angle that zeroes gamma (Rutishauser).
                    const float zeta = (beta - alpha) / (2.0f * gamma);
                    const float t = ((zeta >= 0.0f) ? 1.0f : -1.0f) /
                                    (fabsf(zeta) + sqrtf(1.0f + (zeta * zeta)));
                    const float c = 1.0f / sqrtf(1.0f + (t * t));
                    const float s = c * t;
                    fmat_svd_rotate_cols(B.data, Vacc.data, q, p, i, j, c, s);
                }
            }
        }
        if (!converged) break;

        /* Extract singular values and normalize the working columns into U. */
        work_U = fmat_create(p, q);
        work_S = fmat_create(q, 1);
        work_V = fmat_copy(&Vacc);
        if (!fmat_valid(&work_U) || !fmat_valid(&work_S) || !fmat_valid(&work_V)) break;

        float sigma_max = 0.0f;
        for (size_t j = 0; j < q; j++) {
            float sum = 0.0f;
            for (size_t r = 0; r < p; r++) {
                const float val = B.data[(r * q) + j];
                sum += val * val;
                work_U.data[(r * q) + j] = val;
            }
            const float sigma = sqrtf(sum);
            work_S.data[j] = sigma;
            if (sigma > sigma_max) sigma_max = sigma;
        }

        // Normalize; near-zero directions get zeroed rather than arbitrary fill.
        const float rank_eps = sigma_max * 1e-6f;
        for (size_t j = 0; j < q; j++) {
            const float sigma = work_S.data[j];
            if (sigma <= rank_eps) {
                // Row-major storage: a column is strided, so zero element-wise.
                for (size_t r = 0; r < p; r++) {
                    work_U.data[(r * q) + j] = 0.0f;
                }
                continue;
            }
            const float inv = 1.0f / sigma;
            for (size_t r = 0; r < p; r++) {
                work_U.data[(r * q) + j] *= inv;
            }
        }

        /* Sort singular values (and matching vectors) in descending order. */
        for (size_t j = 0; j < q; j++) order[j] = j;
        for (size_t i = 0; i + 1 < q; i++) {
            size_t best = i;
            for (size_t j = i + 1; j < q; j++) {
                if (work_S.data[order[j]] > work_S.data[order[best]]) best = j;
            }
            if (best != i) {
                const size_t tswap = order[i];
                order[i] = order[best];
                order[best] = tswap;
            }
        }

        // Permute into final thin factors.
        Uf = fmat_create(p, q);
        Sf = fmat_create(q, 1);
        Vf = fmat_create(q, q);
        if (!fmat_valid(&Uf) || !fmat_valid(&Sf) || !fmat_valid(&Vf)) {
            break;
        }
        for (size_t jc = 0; jc < q; jc++) {
            const size_t src = order[jc];
            Sf.data[jc] = work_S.data[src];
            for (size_t r = 0; r < p; r++) {
                Uf.data[(r * q) + jc] = work_U.data[(r * q) + src];
            }
            for (size_t r = 0; r < q; r++) {
                Vf.data[(r * q) + jc] = work_V.data[(r * q) + src];
            }
        }

        if (transposed) {
            // A^T = Ub S Vb^T  =>  A = Vb S Ub^T.
            // Matching against A = U S V^T: U = Vb, V^T = Ub^T => V = Ub.
            *U_out = Vf;
            Vf = (FMat){0, 0, NULL};  // moved
            *S_out = Sf;
            Sf = (FMat){0, 0, NULL};  // moved
            *V_out = Uf;
            Uf = (FMat){0, 0, NULL};  // moved
        } else {
            *U_out = Uf;
            Uf = (FMat){0, 0, NULL};  // moved
            *S_out = Sf;
            Sf = (FMat){0, 0, NULL};  // moved
            *V_out = Vf;
            Vf = (FMat){0, 0, NULL};  // moved
        }
        ok = true;
    } while (0);

    /* Single unconditional cleanup. Every successful transfer zeroed its
     * source struct, so destroying the locals here can never double-free. */
    free(order);
    fmat_destroy(&B);
    fmat_destroy(&Vacc);
    fmat_destroy(&work_U);
    fmat_destroy(&work_S);
    fmat_destroy(&work_V);
    fmat_destroy(&Uf);
    fmat_destroy(&Sf);
    fmat_destroy(&Vf);
    return ok;
}

/* ==================================================
   ML Primitives: RNG, init, elementwise ops, activations,
   losses, backprop products, pseudo-inverse, PCA
   ================================================== */

/**
 * @struct FMatRng
 * @brief Tiny seeded PRNG state for reproducible weight initialization.
 *
 * Uses xoshiro-style bit mixing; statistically adequate for weight init
 * and synthetic datasets, not for cryptography or serious simulation.
 */
typedef struct {
    uint64_t state;
} FMatRng;

/** @brief Seeds the generator. Same seed => same sequence on every platform. */
static inline void fmat_rng_seed(FMatRng* rng, uint64_t seed) {
    rng->state = seed ? seed : 0x9E3779B97F4A7C15ull;
}

/** @brief Uniform float in [0, 1). */
static inline float fmat_rng_uniform(FMatRng* rng) {
    uint64_t z = (rng->state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30u)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27u)) * 0x94D049BB133111EBull;
    z ^= z >> 31u;
    return (float)(z >> 40u) / (float)(1u << 24u);
}

/**
 * @brief Standard normal sample via Box-Muller transform.
 * @note Consumes two uniforms per call.
 */
static inline float fmat_rng_normal(FMatRng* rng) {
    float u1 = fmat_rng_uniform(rng);
    if (u1 < 1e-12f) u1 = 1e-12f;  // log(0) guard
    const float u2 = fmat_rng_uniform(rng);
    return sqrtf(-2.0f * logf(u1)) * cosf(6.28318530717958647692f * u2);
}

/** @brief Fills every element with @p value. */
static inline bool fmat_fill(FMat* m, float value) {
    if (!fmat_valid(m)) return false;
    for (size_t i = 0; i < m->rows * m->cols; i++) m->data[i] = value;
    return true;
}

/** @brief Multiplies every element by @p s (in place). */
static inline bool fmat_scale_ip(FMat* m, float s) {
    if (!fmat_valid(m)) return false;
    for (size_t i = 0; i < m->rows * m->cols; i++) m->data[i] *= s;
    return true;
}

/** @brief Out-of-place scalar multiply. */
static inline FMat fmat_scale(const FMat* m, float s) {
    FMat r = fmat_copy(m);
    fmat_scale_ip(&r, s);
    return r;
}

/** @brief Element-wise sum a + b (in place into a). Shapes must match. */
static inline bool fmat_add_ip(FMat* a, const FMat* b) {
    if (!fmat_valid(a) || !fmat_valid(b) || a->rows != b->rows || a->cols != b->cols) return false;
    for (size_t i = 0; i < a->rows * a->cols; i++) a->data[i] += b->data[i];
    return true;
}

/** @brief Element-wise difference a - b (in place into a). Shapes must match. */
static inline bool fmat_sub_ip(FMat* a, const FMat* b) {
    if (!fmat_valid(a) || !fmat_valid(b) || a->rows != b->rows || a->cols != b->cols) return false;
    for (size_t i = 0; i < a->rows * a->cols; i++) a->data[i] -= b->data[i];
    return true;
}

/** @brief Out-of-place element-wise sum. */
static inline FMat fmat_add(const FMat* a, const FMat* b) {
    FMat r = fmat_copy(a);
    fmat_add_ip(&r, b);
    return r;
}

/** @brief Out-of-place element-wise difference. */
static inline FMat fmat_sub(const FMat* a, const FMat* b) {
    FMat r = fmat_copy(a);
    fmat_sub_ip(&r, b);
    return r;
}

/** @brief Out-of-place Hadamard (element-wise) product. Shapes must match. */
static inline FMat fmat_hadamard(const FMat* a, const FMat* b) {
    if (!fmat_valid(a) || !fmat_valid(b) || a->rows != b->rows || a->cols != b->cols) {
        FMat empty = {0, 0, NULL};
        return empty;
    }
    FMat r = fmat_create(a->rows, a->cols);
    for (size_t i = 0; i < a->rows * a->cols; i++) r.data[i] = a->data[i] * b->data[i];
    return r;
}

/**
 * @brief Broadcasts a 1 x cols row vector across every matrix row (in place).
 *
 * The canonical "add the bias" operation: Z += b where b is a layer's
 * bias vector replicated over the batch dimension.
 */
static inline bool fmat_add_row_vector(FMat* m, const FMat* row) {
    if (!fmat_valid(m) || !fmat_valid(row) || row->rows != 1 || row->cols != m->cols) return false;
    for (size_t r = 0; r < m->rows; r++) {
        for (size_t c = 0; c < m->cols; c++) {
            m->data[(r * m->cols) + c] += row->data[c];
        }
    }
    return true;
}

/** @brief Applies fn to every element, returning a new matrix. */
static inline FMat fmat_apply(const FMat* m, float (*fn)(float)) {
    FMat r = {0, 0, NULL};
    if (!fmat_valid(m) || !fn) return r;
    r = fmat_create(m->rows, m->cols);
    if (!r.data) return r;
    for (size_t i = 0; i < m->rows * m->cols; i++) r.data[i] = fn(m->data[i]);
    return r;
}

/**
 * @brief He (Kaiming) initialization: N(0, 2 / fan_in).
 * The standard init for ReLU-family networks.
 */
static inline bool fmat_he_init(FMat* m, size_t fan_in, FMatRng* rng) {
    if (!fmat_valid(m) || fan_in == 0 || !rng) return false;
    const float stddev = sqrtf(2.0f / (float)fan_in);
    for (size_t i = 0; i < m->rows * m->cols; i++) m->data[i] = fmat_rng_normal(rng) * stddev;
    return true;
}

/**
 * @brief Xavier/Glorot initialization: N(0, 2 / (fan_in + fan_out)).
 * The standard init for tanh/sigmoid-family networks.
 */
static inline bool fmat_xavier_init(FMat* m, size_t fan_in, size_t fan_out, FMatRng* rng) {
    if (!fmat_valid(m) || fan_in == 0 || fan_out == 0 || !rng) return false;
    const float stddev = sqrtf(2.0f / (float)(fan_in + fan_out));
    for (size_t i = 0; i < m->rows * m->cols; i++) m->data[i] = fmat_rng_normal(rng) * stddev;
    return true;
}

/* --- Reductions ---------------------------------------------------------- */

/** @brief Column sums as a fresh 1 x cols matrix. */
static inline FMat fmat_sum_cols(const FMat* m) {
    FMat r = {0, 0, NULL};
    if (!fmat_valid(m)) return r;
    r = fmat_create(1, m->cols);
    for (size_t row = 0; row < m->rows; row++) {
        for (size_t c = 0; c < m->cols; c++) {
            r.data[c] += m->data[(row * m->cols) + c];
        }
    }
    return r;
}

/** @brief Row sums as a fresh rows x 1 matrix. */
static inline FMat fmat_sum_rows(const FMat* m) {
    FMat r = {0, 0, NULL};
    if (!fmat_valid(m)) return r;
    r = fmat_create(m->rows, 1);
    for (size_t row = 0; row < m->rows; row++) {
        float sum = 0.0f;
        for (size_t c = 0; c < m->cols; c++) sum += m->data[(row * m->cols) + c];
        r.data[row] = sum;
    }
    return r;
}

/** @brief Column means as a fresh 1 x cols matrix. */
static inline FMat fmat_mean_cols(const FMat* m) {
    FMat r = fmat_sum_cols(m);
    if (r.data && m->rows > 0) {
        const float inv = 1.0f / (float)m->rows;
        for (size_t c = 0; c < r.cols; c++) r.data[c] *= inv;
    }
    return r;
}

/**
 * @brief Index of the maximum element of each row, returned as rows x 1 floats.
 * Typical use: converting softmax probabilities to predicted class ids.
 */
static inline FMat fmat_argmax_rows(const FMat* m) {
    FMat r = {0, 0, NULL};
    if (!fmat_valid(m)) return r;
    r = fmat_create(m->rows, 1);
    for (size_t row = 0; row < m->rows; row++) {
        size_t best = 0;
        float best_val = m->data[row * m->cols];
        for (size_t c = 1; c < m->cols; c++) {
            if (m->data[(row * m->cols) + c] > best_val) {
                best_val = m->data[(row * m->cols) + c];
                best = c;
            }
        }
        r.data[row] = (float)best;
    }
    return r;
}

/* --- Activations --------------------------------------------------------- */

static inline float fml_relu_f(float x) { return x > 0.0f ? x : 0.0f; }
static inline float fml_sigmoid_f(float x) { return 1.0f / (1.0f + expf(-x)); }
static inline float fml_tanh_f(float x) { return tanhf(x); }

/** @brief ReLU applied element-wise (out-of-place). */
static inline FMat fmat_relu(const FMat* m) { return fmat_apply(m, fml_relu_f); }

/** @brief ReLU applied in place. */
static inline bool fmat_relu_ip(FMat* m) {
    if (!fmat_valid(m)) return false;
    for (size_t i = 0; i < m->rows * m->cols; i++) {
        if (m->data[i] < 0.0f) m->data[i] = 0.0f;
    }
    return true;
}

/** @brief Logistic sigmoid applied element-wise (out-of-place). */
static inline FMat fmat_sigmoid(const FMat* m) { return fmat_apply(m, fml_sigmoid_f); }

/** @brief Logistic sigmoid applied in place. */
static inline bool fmat_sigmoid_ip(FMat* m) {
    if (!fmat_valid(m)) return false;
    for (size_t i = 0; i < m->rows * m->cols; i++) m->data[i] = fml_sigmoid_f(m->data[i]);
    return true;
}

/** @brief Hyperbolic tangent applied element-wise (out-of-place). */
static inline FMat fmat_tanh(const FMat* m) { return fmat_apply(m, fml_tanh_f); }

/** @brief Hyperbolic tangent applied in place. */
static inline bool fmat_tanh_ip(FMat* m) {
    if (!fmat_valid(m)) return false;
    for (size_t i = 0; i < m->rows * m->cols; i++) m->data[i] = tanhf(m->data[i]);
    return true;
}

/**
 * @brief Numerically stable row-wise softmax.
 *
 * Each row becomes a probability distribution (entries >= 0, row sum 1).
 * Subtracts the row max before exponentiating so large inputs cannot
 * overflow; this makes the result invariant to constant row shifts.
 */
static inline FMat fmat_softmax_rows(const FMat* m) {
    FMat r = {0, 0, NULL};
    if (!fmat_valid(m)) return r;
    r = fmat_create(m->rows, m->cols);
    if (!r.data) return r;
    for (size_t row = 0; row < m->rows; row++) {
        const float* src = &m->data[row * m->cols];
        float* dst = &r.data[row * m->cols];
        float max_val = src[0];
        for (size_t c = 1; c < m->cols; c++) {
            if (src[c] > max_val) max_val = src[c];
        }
        float sum = 0.0f;
        for (size_t c = 0; c < m->cols; c++) {
            dst[c] = expf(src[c] - max_val);
            sum += dst[c];
        }
        const float inv = (sum > 0.0f) ? 1.0f / sum : 0.0f;
        for (size_t c = 0; c < m->cols; c++) dst[c] *= inv;
    }
    return r;
}

/* --- Losses ---------------------------------------------------------------- */

/**
 * @brief Mean squared error over all elements: sum((a-b)^2) / count.
 * Returns -1.0f on shape mismatch or invalid input.
 */
static inline float fmat_mse(const FMat* a, const FMat* b) {
    if (!fmat_valid(a) || !fmat_valid(b) || a->rows != b->rows || a->cols != b->cols) return -1.0f;
    float sum = 0.0f;
    for (size_t i = 0; i < a->rows * a->cols; i++) {
        const float d = a->data[i] - b->data[i];
        sum += d * d;
    }
    return sum / (float)(a->rows * a->cols);
}

/**
 * @brief Mean categorical cross-entropy between softmax outputs and one-hot labels.
 *
 * Both matrices are samples x classes. Probabilities are clamped away
 * from zero to keep the log finite. Returns -1.0f on invalid input.
 */
static inline float fmat_cross_entropy(const FMat* probs, const FMat* onehot) {
    if (!fmat_valid(probs) || !fmat_valid(onehot) || probs->rows != onehot->rows ||
        probs->cols != onehot->cols) {
        return -1.0f;
    }
    const float eps = 1e-12f;
    float sum = 0.0f;
    for (size_t i = 0; i < probs->rows * probs->cols; i++) {
        float p = probs->data[i];
        if (p < eps) p = eps;
        sum -= onehot->data[i] * logf(p);
    }
    return sum / (float)probs->rows;
}

/* --- Backprop-friendly products -------------------------------------------- */

/**
 * @brief Computes A^T * B without materializing the transpose.
 * A is m x n, B is m x p => result n x p. The gradient workhorse:
 * dW = X^T dZ falls exactly into this pattern.
 */
static inline FMat fmat_mul_ta(const FMat* a, const FMat* b) {
    FMat out = {0, 0, NULL};
    if (!fmat_valid(a) || !fmat_valid(b) || a->rows != b->rows) return out;
    out = fmat_create(a->cols, b->cols);
    if (!out.data) return out;
    for (size_t k = 0; k < a->rows; k++) {
        for (size_t i = 0; i < a->cols; i++) {
            const float aik = a->data[(k * a->cols) + i];
            if (aik == 0.0f) continue;
            for (size_t j = 0; j < b->cols; j++) {
                out.data[(i * b->cols) + j] += aik * b->data[(k * b->cols) + j];
            }
        }
    }
    return out;
}

/**
 * @brief Computes A * B^T without materializing the transpose.
 * A is m x n, B is p x n => result m x p. Used for propagating deltas:
 * dH = dZ * W^T.
 */
static inline FMat fmat_mul_tb(const FMat* a, const FMat* b) {
    FMat out = {0, 0, NULL};
    if (!fmat_valid(a) || !fmat_valid(b) || a->cols != b->cols) return out;
    out = fmat_create(a->rows, b->rows);
    if (!out.data) return out;
    for (size_t i = 0; i < a->rows; i++) {
        for (size_t j = 0; j < b->rows; j++) {
            float sum = 0.0f;
            for (size_t k = 0; k < a->cols; k++) {
                sum += a->data[(i * a->cols) + k] * b->data[(j * b->cols) + k];
            }
            out.data[(i * b->rows) + j] = sum;
        }
    }
    return out;
}

/* --- Pseudo-inverse & least squares ----------------------------------------- */

/**
 * @brief Moore-Penrose pseudo-inverse via SVD with a custom relative cutoff.
 *
 * Computes the thin SVD @f$ A = U\Sigma V^T @f$, then forms
 * @f$ A^+ = V\Sigma^+ U^T @f$ where each retained singular value is inverted
 * (@c 1/sigma) and values at or below @c max_sigma*rel_tol are treated as
 * zero. The implementation scales the columns of @c V by the inverted
 * singular values into a temporary matrix @c W, then reuses the
 * transposed-product path @c fmat_mul_tb(&W,&U) (which computes @c W*U^T)
 * to produce the n x m pseudo-inverse without materializing U^T.
 *
 * @param[in] A m x n matrix.
 * @param[in] rel_tol Relative singular-value cutoff (values <= 0 use 1e-6).
 * @param[out] out Receives the n x m pseudo-inverse.
 * @return true on success; false on invalid input/SVD failure/allocation error.
 */
static inline bool fmat_pinv_tol(const FMat* A, float rel_tol, FMat* out) {
    if (out) *out = (FMat){0, 0, NULL};
    if (!fmat_valid(A) || !out) return false;
    if (!(rel_tol > 0.0f)) rel_tol = 1e-6f;

    FMat u = {0, 0, NULL};
    FMat s = {0, 0, NULL};
    FMat v = {0, 0, NULL};
    if (!fmat_svd(A, &u, &s, &v)) return false;

    const size_t kk = s.rows;
    const float sigma_max = fmat_get(&s, 0, 0);
    const float cutoff = sigma_max * rel_tol;

    // W = V * diag(1/sigma): scale each column of V by the inverted sigma.
    FMat w = fmat_copy(&v);
    bool ok = false;
    do {
        if (!w.data) break;
        for (size_t j = 0; j < kk; j++) {
            const float sigma = fmat_get(&s, j, 0);
            if (sigma <= cutoff) continue;
            const float inv = 1.0f / sigma;
            for (size_t r = 0; r < w.rows; r++) {
                fmat_set(&w, r, j, fmat_get(&w, r, j) * inv);
            }
        }
        // A^+ = W * U^T (n x k times k-scaled -> n x m).
        *out = fmat_mul_tb(&w, &u);
        ok = (out->data != NULL);
    } while (0);

    fmat_destroy(&u);
    fmat_destroy(&s);
    fmat_destroy(&v);
    fmat_destroy(&w);
    return ok;
}

/**
 * @brief Moore-Penrose pseudo-inverse via SVD: A^+ = V diag(s^-1) U^T.
 *
 * Singular values below max_sigma * 1e-6 are treated as zero, which
 * regularizes ill-conditioned/rank-deficient systems.
 *
 * @param[in] A m x n matrix.
 * @param[out] out Receives the n x m pseudo-inverse.
 * @return true on success.
 */
static inline bool fmat_pinv(const FMat* A, FMat* out) { return fmat_pinv_tol(A, 1e-6f, out); }

/**
 * @brief Solves min_x ||A x - b||_2 via the pseudo-inverse.
 * Works for square, overdetermined, and rank-deficient systems.
 *
 * @param[in] A m x n design matrix.
 * @param[in] b m x 1 targets.
 * @param[out] out Receives the n x 1 solution.
 */
static inline bool fmat_lstsq(const FMat* A, const FMat* b, FMat* out) {
    if (out) *out = (FMat){0, 0, NULL};
    if (!fmat_valid(A) || !fmat_valid(b) || b->cols != 1 || A->rows != b->rows || !out)
        return false;

    FMat apinv = {0, 0, NULL};
    if (!fmat_pinv(A, &apinv)) return false;
    *out = fmat_mul(&apinv, b);
    fmat_destroy(&apinv);
    return (out->data != NULL);
}

/* --- Principal Component Analysis -------------------------------------------- */

/**
 * @struct PCAResult
 * @brief Fitted PCA model: principal axes plus dataset statistics.
 */
typedef struct {
    FMat components;      /**< n_components x n_features, orthonormal rows. */
    FMat mean;            /**< 1 x n_features column means of the training data. */
    FMat explained_ratio; /**< n_components x 1 fraction of variance captured. */
} PCAResult;

/** @brief Releases all storage owned by a PCA model. Safe to call twice. */
static inline void pca_result_destroy(PCAResult* pca) {
    if (!pca) return;
    fmat_destroy(&pca->components);
    fmat_destroy(&pca->mean);
    fmat_destroy(&pca->explained_ratio);
}

/**
 * @brief Fits PCA on a samples x features matrix using the library's SVD.
 *
 * Data is centered internally; the top @p n_components principal axes are
 * the leading right-singular vectors of the centered data. Requires
 * n_components <= min(samples, features).
 *
 * @param[in] X Samples stored as rows.
 * @param[in] n_components Number of axes to keep.
 * @param[out] out Receives the fitted model.
 * @return true on success.
 */
static inline bool fmat_pca(const FMat* X, size_t n_components, PCAResult* out) {
    if (out) {
        out->components = (FMat){0, 0, NULL};
        out->mean = (FMat){0, 0, NULL};
        out->explained_ratio = (FMat){0, 0, NULL};
    }
    if (!fmat_valid(X) || !out || n_components == 0) return false;

    const size_t m = X->rows;
    const size_t n = X->cols;
    const size_t kmax = (m < n) ? m : n;
    if (n_components > kmax) return false;

    bool ok = false;
    FMat xc = fmat_copy(X);
    FMat u = {0, 0, NULL};
    FMat s = {0, 0, NULL};
    FMat v = {0, 0, NULL};
    FMat means = {0, 0, NULL};
    do {
        // Center the data.
        means = fmat_mean_cols(X);
        if (!means.data) break;
        for (size_t r = 0; r < m; r++) {
            for (size_t c = 0; c < n; c++) {
                xc.data[(r * n) + c] -= means.data[c];
            }
        }

        if (!fmat_svd(&xc, &u, &s, &v)) break;

        out->components = fmat_create(n_components, n);
        out->mean = means;
        means = (FMat){0, 0, NULL};  // moved
        out->explained_ratio = fmat_create(n_components, 1);
        if (!out->components.data || !out->explained_ratio.data) break;

        // Total captured variance across all available directions.
        float total_var = 0.0f;
        for (size_t j = 0; j < s.rows; j++) {
            const float var = fmat_get(&s, j, 0) * fmat_get(&s, j, 0) / (float)(m > 1 ? m - 1 : 1);
            total_var += var;
        }
        for (size_t j = 0; j < n_components; j++) {
            // Row j of components = column j of V.
            for (size_t c = 0; c < n; c++) {
                fmat_set(&out->components, j, c, fmat_get(&v, c, j));
            }
            const float var = fmat_get(&s, j, 0) * fmat_get(&s, j, 0) / (float)(m > 1 ? m - 1 : 1);
            fmat_set(&out->explained_ratio, j, 0, total_var > 0.0f ? var / total_var : 0.0f);
        }
        ok = true;
    } while (0);

    fmat_destroy(&xc);
    fmat_destroy(&u);
    fmat_destroy(&s);
    fmat_destroy(&v);
    fmat_destroy(&means);
    if (!ok) pca_result_destroy(out);
    return ok;
}

/**
 * @brief Projects samples onto the retained principal axes.
 *
 * Equivalent to (X - mean) * components^T, producing samples x n_components
 * coordinates suitable for visualization or downstream models.
 */
static inline FMat fmat_pca_transform(const PCAResult* pca, const FMat* X) {
    FMat r = {0, 0, NULL};
    if (!pca || !pca->components.data || !pca->mean.data || !fmat_valid(X)) return r;
    if (X->cols != pca->mean.cols) return r;

    FMat xc = fmat_copy(X);
    if (!xc.data) return r;
    for (size_t row = 0; row < xc.rows; row++) {
        for (size_t c = 0; c < xc.cols; c++) {
            xc.data[(row * xc.cols) + c] -= pca->mean.data[c];
        }
    }
    FMat ct = fmat_transpose(&pca->components);
    r = fmat_mul(&xc, &ct);
    fmat_destroy(&xc);
    fmat_destroy(&ct);
    return r;
}

/* ==================================================
   FMat Extended Utilities: shape, reductions, data
   ================================================== */

/**
 * @brief Copies a rectangular sub-block of a matrix into a new allocation.
 *
 * The block starts at top-left corner (@p row0, @p col0) and spans @p rows
 * rows by @p cols columns. Bounds are validated against the source before
 * allocating, using subtraction-based checks to avoid integer overflow. The
 * copy is row-major and independent of the source (deep copy).
 *
 * @param m     Source matrix.
 * @param row0  First source row (zero-based).
 * @param col0  First source column (zero-based).
 * @param rows  Number of rows to copy (> 0).
 * @param cols  Number of columns to copy (> 0).
 * @return New rows x cols matrix; invalid ({0,0,NULL}) on bad bounds,
 *         zero dimensions, or allocation failure.
 */
static inline FMat fmat_submatrix(const FMat* m, size_t row0, size_t col0, size_t rows,
                                  size_t cols) {
    FMat out = {0, 0, NULL};
    if (!fmat_valid(m) || rows == 0 || cols == 0) return out;
    if (row0 > m->rows || col0 > m->cols || rows > m->rows - row0 || cols > m->cols - col0)
        return out;
    out = fmat_create(rows, cols);
    if (!out.data) return out;
    for (size_t r = 0; r < rows; r++) {
        for (size_t c = 0; c < cols; c++) {
            out.data[(r * cols) + c] = m->data[((row0 + r) * m->cols) + col0 + c];
        }
    }
    return out;
}

/**
 * @brief Copies one row of a matrix into a fresh 1 x cols matrix.
 *
 * Thin wrapper around fmat_submatrix() with @c row0=row, @c col0=0,
 * @c rows=1. Useful for feeding a single sample row into vector-like
 * operations or extracting bias/feature vectors for inspection.
 *
 * @param m   Source matrix.
 * @param row Zero-based row index.
 * @return 1 x cols copy, or invalid matrix if out of bounds/alloc fails.
 */
static inline FMat fmat_row(const FMat* m, size_t row) {
    return fmat_submatrix(m, row, 0, 1, m && fmat_valid(m) ? m->cols : 0);
}

/**
 * @brief Copies one column of a matrix into a fresh rows x 1 column matrix.
 *
 * Unlike fmat_row(), this performs a strided gather because FMat stores rows
 * contiguously: element @c r is read from @c m->data[r*m->cols + col] and
 * written sequentially into the result. Useful for converting feature
 * columns or label vectors into column-vector form for linear algebra.
 *
 * @param m   Source matrix.
 * @param col Zero-based column index.
 * @return rows x 1 copy, or invalid matrix if out of bounds/alloc fails.
 */
static inline FMat fmat_col(const FMat* m, size_t col) {
    FMat out = {0, 0, NULL};
    if (!fmat_valid(m) || col >= m->cols) return out;
    out = fmat_create(m->rows, 1);
    if (!out.data) return out;
    for (size_t r = 0; r < m->rows; r++) out.data[r] = m->data[(r * m->cols) + col];
    return out;
}

/**
 * @brief Vertically stacks matrix @p a above matrix @p b.
 *
 * Both matrices must have the same number of columns. The result has
 * @c a->rows + b->rows rows; because both sources are contiguous row-major
 * blocks, the implementation copies each data array linearly into the new
 * storage (first all of @p a, then all of @p b).
 *
 * @param a Top matrix.
 * @param b Bottom matrix.
 * @return Stacked matrix, or invalid on column mismatch/alloc failure.
 */
static inline FMat fmat_concat_rows(const FMat* a, const FMat* b) {
    FMat out = {0, 0, NULL};
    if (!fmat_valid(a) || !fmat_valid(b) || a->cols != b->cols) return out;
    out = fmat_create(a->rows + b->rows, a->cols);
    if (!out.data) return out;
    const size_t an = a->rows * a->cols;
    const size_t bn = b->rows * b->cols;
    for (size_t i = 0; i < an; i++) out.data[i] = a->data[i];
    for (size_t i = 0; i < bn; i++) out.data[an + i] = b->data[i];
    return out;
}

/**
 * @brief Horizontally concatenates matrices @p a and @p b side by side.
 *
 * Requires equal row counts. Because row-major rows are not contiguous across
 * a column split, the implementation copies row-by-row: all @p a columns
 * followed by all @p b columns for row 0, then row 1, etc. This is the matrix
 * analogue of concatenating feature blocks or one-hot label columns.
 *
 * @param a Left matrix.
 * @param b Right matrix.
 * @return Combined matrix, or invalid on row mismatch/alloc failure.
 */
static inline FMat fmat_concat_cols(const FMat* a, const FMat* b) {
    FMat out = {0, 0, NULL};
    if (!fmat_valid(a) || !fmat_valid(b) || a->rows != b->rows) return out;
    out = fmat_create(a->rows, a->cols + b->cols);
    if (!out.data) return out;
    for (size_t r = 0; r < a->rows; r++) {
        for (size_t c = 0; c < a->cols; c++) {
            out.data[(r * out.cols) + c] = a->data[(r * a->cols) + c];
        }
        for (size_t c = 0; c < b->cols; c++) {
            out.data[(r * out.cols) + a->cols + c] = b->data[(r * b->cols) + c];
        }
    }
    return out;
}

/**
 * @brief Converts a fixed column-major Mat3 into a row-major 3x3 FMat.
 *
 * Mat3 stores element (row,col) as @c m.m[col][row], whereas FMat stores it
 * at @c data[row*3 + col]. The nested loops therefore transpose the index
 * order when copying so the numeric matrix is preserved rather than
 * mirrored across the diagonal.
 *
 * @param m Source fixed-size Mat3 (non-NULL).
 * @return New 3x3 FMat, or invalid matrix on NULL/alloc failure.
 */
static inline FMat fmat_from_mat3(const Mat3* m) {
    FMat out = {0, 0, NULL};
    if (!m) return out;
    out = fmat_create(3, 3);
    if (!out.data) return out;
    for (size_t r = 0; r < 3; r++) {
        for (size_t c = 0; c < 3; c++) fmat_set(&out, r, c, m->m[c][r]);
    }
    return out;
}

/**
 * @brief Copies a 4x4 row-major FMat into a fixed column-major Mat4.
 *
 * Reverses the index layout of fmat_from_mat4(): FMat element
 * @c (row,col) becomes @c out->m[col][row], preserving the mathematical
 * matrix while matching the segment-oriented Mat4 storage. Any previous
 * contents of @p out are overwritten.
 *
 * @param m   Source 4x4 FMat.
 * @param out Destination Mat4 (must be non-NULL).
 * @return true on success; false on invalid/shape mismatch.
 */
static inline bool fmat_to_mat4(const FMat* m, Mat4* out) {
    if (!fmat_valid(m) || !out || m->rows != 4 || m->cols != 4) return false;
    Mat4 r = mat4_identity();
    for (size_t row = 0; row < 4; row++) {
        for (size_t col = 0; col < 4; col++) r.m[col][row] = fmat_get(m, row, col);
    }
    *out = r;
    return true;
}

/**
 * @brief Flattened inner (Frobenius) product of two equal-shaped matrices.
 *
 * Sums @c a[i]*b[i] over all elements in row-major order, which equals
 * @f$ \langle A,B\rangle_F = \mathrm{tr}(A^T B) @f$. It is the adjoint-test
 * workhorse for checking GEMM/im2col/col2im gradients and measuring cosine
 * similarity between flattened tensors. Returns 0.0f on shape mismatch or
 * invalid input so callers should validate shapes when zero is ambiguous.
 *
 * @param a First matrix.
 * @param b Second matrix (same shape as @p a).
 * @return Scalar inner product (0.0f on invalid input).
 */
static inline float fmat_dot(const FMat* a, const FMat* b) {
    if (!fmat_valid(a) || !fmat_valid(b) || a->rows != b->rows || a->cols != b->cols) return 0.0f;
    float sum = 0.0f;
    const size_t n = a->rows * a->cols;
    for (size_t i = 0; i < n; i++) sum += a->data[i] * b->data[i];
    return sum;
}

/**
 * @brief Sum of every element in a matrix.
 *
 * Single linear pass over the contiguous row-major block. Returns 0.0f for
 * an invalid matrix. Used for total-loss accumulation, parameter sums, and
 * checking probability rows after softmax.
 *
 * @param m Input matrix.
 * @return Total sum (0.0f if invalid).
 */
static inline float fmat_sum_all(const FMat* m) {
    if (!fmat_valid(m)) return 0.0f;
    float sum = 0.0f;
    for (size_t i = 0; i < m->rows * m->cols; i++) sum += m->data[i];
    return sum;
}

/**
 * @brief Mean of every element in a matrix.
 *
 * Computes fmat_sum_all() divided by the total element count (rows*cols).
 * Returns 0.0f for invalid input. Common in mean-loss reporting and scalar
 * normalization.
 *
 * @param m Input matrix.
 * @return Arithmetic mean (0.0f if invalid).
 */
static inline float fmat_mean_all(const FMat* m) {
    if (!fmat_valid(m)) return 0.0f;
    return fmat_sum_all(m) / (float)(m->rows * m->cols);
}

/**
 * @brief Maximum element of a matrix (ignoring NaN comparison behavior).
 *
 * Initializes the running maximum to the first element, then scans the
 * remaining elements. Returns 0.0f for invalid input. Useful for softmax
 * stabilization diagnostics, activation ranges, and gradient checks.
 *
 * @param m Input matrix.
 * @return Largest element, or 0.0f if invalid.
 */
static inline float fmat_max_all(const FMat* m) {
    if (!fmat_valid(m)) return 0.0f;
    float best = m->data[0];
    for (size_t i = 1; i < m->rows * m->cols; i++) {
        if (m->data[i] > best) best = m->data[i];
    }
    return best;
}

/**
 * @brief Minimum element of a matrix.
 *
 * Same linear scan pattern as fmat_max_all(), tracking the smallest value.
 * Returns 0.0f for invalid input.
 *
 * @param m Input matrix.
 * @return Smallest element, or 0.0f if invalid.
 */
static inline float fmat_min_all(const FMat* m) {
    if (!fmat_valid(m)) return 0.0f;
    float best = m->data[0];
    for (size_t i = 1; i < m->rows * m->cols; i++) {
        if (m->data[i] < best) best = m->data[i];
    }
    return best;
}

/**
 * @brief Row-major linear index of the maximum matrix element.
 *
 * Scans the flat data array keeping the index of the first strictly larger
 * value (deterministic tie-breaking: earliest row-major element wins). The
 * returned index is in @c [0, rows*cols), or SIZE_MAX for invalid input.
 *
 * @param m Input matrix.
 * @return Flat row-major index of max element, or SIZE_MAX if invalid.
 */
static inline size_t fmat_argmax_all(const FMat* m) {
    if (!fmat_valid(m)) return SIZE_MAX;
    size_t best = 0;
    for (size_t i = 1; i < m->rows * m->cols; i++) {
        if (m->data[i] > m->data[best]) best = i;
    }
    return best;
}

/**
 * @brief Row-major linear index of the minimum matrix element.
 *
 * Scans the flat data array keeping the index of the first strictly smaller
 * value (deterministic tie-breaking). Returns SIZE_MAX for invalid input.
 *
 * @param m Input matrix.
 * @return Flat row-major index of min element, or SIZE_MAX if invalid.
 */
static inline size_t fmat_argmin_all(const FMat* m) {
    if (!fmat_valid(m)) return SIZE_MAX;
    size_t best = 0;
    for (size_t i = 1; i < m->rows * m->cols; i++) {
        if (m->data[i] < m->data[best]) best = i;
    }
    return best;
}

/**
 * @brief Frobenius norm @f$ \sqrt{\sum |x_i|^2} @f$ of a matrix.
 *
 * Accumulates squares in double precision before a final float square root
 * to reduce rounding error on large matrices; this is also used for L2
 * gradient clipping and condition-number diagnostics. Returns 0.0f for
 * invalid input.
 *
 * @param m Input matrix.
 * @return Non-negative Frobenius norm.
 */
static inline float fmat_norm_frobenius(const FMat* m) {
    if (!fmat_valid(m)) return 0.0f;
    double sum = 0.0;
    for (size_t i = 0; i < m->rows * m->cols; i++) sum += (double)m->data[i] * m->data[i];
    return (float)sqrt(sum);
}

/**
 * @brief Entry-wise L1 norm @f$ \sum |x_i| @f$ of a matrix.
 *
 * Sums absolute element magnitudes (using double accumulation) and returns
 * the total. Useful for sparsity metrics, L1 regularization diagnostics, and
 * verifying weight-decay behavior. Returns 0.0f for invalid input.
 *
 * @param m Input matrix.
 * @return Non-negative entry-wise L1 norm.
 */
static inline float fmat_norm_l1(const FMat* m) {
    if (!fmat_valid(m)) return 0.0f;
    double sum = 0.0;
    for (size_t i = 0; i < m->rows * m->cols; i++) sum += fabsf(m->data[i]);
    return (float)sum;
}

/**
 * @brief Entry-wise max-abs (infinity) norm @f$ \max |x_i| @f$.
 *
 * Tracks the largest absolute element across the row-major block. This is
 * the matrix analogue of the vector infinity norm and is used for checking
 * numerical magnitude, activation saturation, and tolerance scaling.
 * Returns 0.0f for invalid input.
 *
 * @param m Input matrix.
 * @return Non-negative max-abs norm.
 */
static inline float fmat_norm_inf(const FMat* m) {
    if (!fmat_valid(m)) return 0.0f;
    float best = 0.0f;
    for (size_t i = 0; i < m->rows * m->cols; i++) {
        const float v = fabsf(m->data[i]);
        if (v > best) best = v;
    }
    return best;
}

/**
 * @brief Trace (sum of main diagonal) of a square matrix.
 *
 * Walks @c r=0..n-1 reading @c (r,r) row-major. The trace is basis-invariant,
 * equals the sum of eigenvalues, and appears in derivative identities such
 * as @c d/dA tr(A^T B) = B. Returns 0.0f for invalid or non-square input.
 *
 * @param m Square input matrix.
 * @return Trace value (0.0f if invalid/non-square).
 */
static inline float fmat_trace(const FMat* m) {
    if (!fmat_valid(m) || m->rows != m->cols) return 0.0f;
    float sum = 0.0f;
    for (size_t i = 0; i < m->rows; i++) sum += fmat_get(m, i, i);
    return sum;
}

/**
 * @brief Population variance of each column, returned as a 1 x cols matrix.
 *
 * First computes the column means, then accumulates squared deviations in
 * double precision per column and divides by the number of rows N (biased /
 * population variance, matching common ML feature scaling). For N=1 the
 * variance is 0. Returns an invalid matrix on invalid input or allocation
 * failure.
 *
 * @param m Input samples x features matrix.
 * @return 1 x cols row of per-column variances.
 */
static inline FMat fmat_var_cols(const FMat* m) {
    FMat r = {0, 0, NULL};
    if (!fmat_valid(m)) return r;
    FMat mean = fmat_mean_cols(m);
    if (!mean.data) return r;
    r = fmat_create(1, m->cols);
    if (!r.data) {
        fmat_destroy(&mean);
        return r;
    }
    for (size_t c = 0; c < m->cols; c++) {
        double var = 0.0;
        for (size_t row = 0; row < m->rows; row++) {
            const double d = (double)fmat_get(m, row, c) - (double)mean.data[c];
            var += d * d;
        }
        r.data[c] = (float)(var / (double)m->rows);
    }
    fmat_destroy(&mean);
    return r;
}

/**
 * @brief Population standard deviation of each column (1 x cols matrix).
 *
 * Computes fmat_var_cols() and takes the element-wise square root, clamping
 * tiny negative values from rounding to zero. This is the scaling factor
 * stored by FMatScaler. Returns invalid matrix on invalid input/alloc fail.
 *
 * @param m Input samples x features matrix.
 * @return 1 x cols row of per-column standard deviations.
 */
static inline FMat fmat_std_cols(const FMat* m) {
    FMat r = fmat_var_cols(m);
    if (r.data) {
        for (size_t c = 0; c < r.cols; c++) r.data[c] = sqrtf(fmaxf(0.0f, r.data[c]));
    }
    return r;
}

/**
 * @struct FMatScaler
 * @brief Per-feature standardization model: @f$ z = (x-\mu)/\sigma @f$.
 *
 * Stores the two 1 x features parameter vectors learned by
 * fmat_scaler_fit(). The scaler intentionally does not own or reference the
 * data used to fit it, so it can be applied to validation/test sets and
 * inverted for denormalizing model outputs. Constant training columns get
 * @c std=1 so transformation subtracts the mean without dividing by zero.
 */
typedef struct {
    FMat mean; /**< 1 x features column means. */
    FMat std;  /**< 1 x features column std devs (1.0 for constant columns). */
} FMatScaler;

/**
 * @brief Releases storage owned by a scaler.
 *
 * Destroys both parameter matrices and leaves the struct in the empty state
 * produced by aggregate initialization (NULL data, zero dimensions). Safe to
 * call on NULL, empty, or already-destroyed structs.
 *
 * @param s Scaler to destroy (may be NULL).
 */
static inline void fmat_scaler_destroy(FMatScaler* s) {
    if (!s) return;
    fmat_destroy(&s->mean);
    fmat_destroy(&s->std);
}

/**
 * @brief Fits per-feature standardization parameters on a training matrix.
 *
 * Computes column means via fmat_mean_cols() and population standard
 * deviations via fmat_std_cols(). Any column whose standard deviation is
 * below 1e-8 (constant or near-constant feature) is replaced with 1.0 so
 * that transform() does not amplify floating-point noise by a huge factor.
 * Outputs are reset to empty before work and destroyed on partial failure.
 *
 * @param X   Training samples x features matrix.
 * @param out Receives the fitted mean/std matrices.
 * @return true on success; false on invalid input/allocation failure.
 */
static inline bool fmat_scaler_fit(const FMat* X, FMatScaler* out) {
    if (out) {
        out->mean = (FMat){0, 0, NULL};
        out->std = (FMat){0, 0, NULL};
    }
    if (!fmat_valid(X) || !out) return false;
    out->mean = fmat_mean_cols(X);
    out->std = fmat_std_cols(X);
    if (!out->mean.data || !out->std.data) {
        fmat_scaler_destroy(out);
        return false;
    }
    for (size_t c = 0; c < out->std.cols; c++) {
        if (out->std.data[c] < 1e-8f) out->std.data[c] = 1.0f;
    }
    return true;
}

/**
 * @brief Applies fitted per-feature standardization to @p X.
 *
 * Allocates a new matrix of the same shape and computes
 * @f$ z_{rc} = (x_{rc} - \mu_c) / \sigma_c @f$ for every sample row and
 * feature column. The fitted scaler must already be built by
 * fmat_scaler_fit(). Returns an invalid matrix if the scaler is empty, the
 * feature count does not match, or allocation fails.
 *
 * @param scaler Fitted scaler parameters.
 * @param X      samples x features matrix to normalize.
 * @return New samples x features normalized matrix.
 */
static inline FMat fmat_scaler_transform(const FMatScaler* scaler, const FMat* X) {
    FMat r = {0, 0, NULL};
    if (!scaler || !scaler->mean.data || !scaler->std.data || !fmat_valid(X)) return r;
    if (X->cols != scaler->mean.cols) return r;
    r = fmat_create(X->rows, X->cols);
    if (!r.data) return r;
    for (size_t row = 0; row < X->rows; row++) {
        for (size_t c = 0; c < X->cols; c++) {
            const float mean = scaler->mean.data[c];
            const float inv_std = 1.0f / scaler->std.data[c];
            r.data[(row * r.cols) + c] = (fmat_get(X, row, c) - mean) * inv_std;
        }
    }
    return r;
}

/**
 * @brief Reverses fmat_scaler_transform(): @f$ x = z \cdot \sigma + \mu @f$.
 *
 * Maps standardized values back into the original feature units using the
 * stored per-column mean and standard deviation. Requires the same feature
 * count as the fit; returns an invalid matrix on mismatch/allocation failure.
 * Useful for denormalizing predicted targets or visualizing reconstructed
 * data.
 *
 * @param scaler Fitted scaler parameters.
 * @param Z      standardized samples x features matrix.
 * @return New samples x features matrix in original units.
 */
static inline FMat fmat_scaler_inverse_transform(const FMatScaler* scaler, const FMat* Z) {
    FMat r = {0, 0, NULL};
    if (!scaler || !scaler->mean.data || !scaler->std.data || !fmat_valid(Z)) return r;
    if (Z->cols != scaler->mean.cols) return r;
    r = fmat_create(Z->rows, Z->cols);
    if (!r.data) return r;
    for (size_t row = 0; row < Z->rows; row++) {
        for (size_t c = 0; c < Z->cols; c++) {
            r.data[(row * r.cols) + c] =
                (fmat_get(Z, row, c) * scaler->std.data[c]) + scaler->mean.data[c];
        }
    }
    return r;
}

/**
 * @brief Scales every row to unit L2 norm in place.
 *
 * For each row, sums squared elements in double precision and, if the norm
 * exceeds @p eps (defaulting to 1e-12 when @p eps <= 0), multiplies the row
 * by @c 1/norm. Rows with norm <= eps are left untouched instead of being
 * divided by a near-zero length, so zero embeddings remain zero rather than
 * turning into NaN. Common in embedding normalization, cosine-similarity
 * preprocessing, and gradient normalization.
 *
 * @param m   Matrix whose rows are normalized in place.
 * @param eps Minimum row norm to scale (<= 0 selects 1e-12).
 * @return true on success; false if @p m is invalid.
 */
static inline bool fmat_l2_normalize_rows_ip(FMat* m, float eps) {
    if (!fmat_valid(m)) return false;
    const float e = eps > 0.0f ? eps : 1e-12f;
    for (size_t r = 0; r < m->rows; r++) {
        float* row = m->data + (r * m->cols);
        double sum = 0.0;
        for (size_t c = 0; c < m->cols; c++) sum += (double)row[c] * row[c];
        const float len = (float)sqrt(sum);
        if (len > e) {
            const float inv = 1.0f / len;
            for (size_t c = 0; c < m->cols; c++) row[c] *= inv;
        }
    }
    return true;
}

/**
 * @brief Out-of-place L2 row normalization.
 *
 * Allocates a copy via fmat_copy() and forwards to
 * fmat_l2_normalize_rows_ip(). Returns an invalid matrix if the input is
 * invalid or allocation fails. The source matrix is not modified.
 *
 * @param m   Source matrix.
 * @param eps Minimum row norm to scale (<= 0 selects 1e-12).
 * @return New matrix with normalized rows, or invalid on failure.
 */
static inline FMat fmat_l2_normalize_rows(const FMat* m, float eps) {
    FMat r = fmat_copy(m);
    fmat_l2_normalize_rows_ip(&r, eps);
    return r;
}

/**
 * @brief In-place Fisher-Yates row shuffle of data and optional labels.
 *
 * Iterates from the last row down to index 1, picks a uniform index
 * @c j in [0, i] using fmat_rng_uniform(), and swaps the complete rows in
 * both @p data and @p labels so sample/label pairing is preserved. The RNG
 * is seeded by the caller via fmat_rng_seed(), making shuffles reproducible.
 * Rows are shuffled as full-width records, so this works for any feature and
 * one-hot column count. A single-row matrix is a successful no-op.
 *
 * @param data   Data matrix whose rows are permuted.
 * @param labels Optional label matrix with the same row count (may be NULL).
 * @param rng    Seeded FMatRng state.
 * @return true on success; false on invalid input/label row mismatch.
 */
static inline bool fmat_shuffle_rows(FMat* data, FMat* labels, FMatRng* rng) {
    if (!fmat_valid(data) || !rng) return false;
    if (labels && (!fmat_valid(labels) || labels->rows != data->rows)) return false;
    if (data->rows < 2) return true;
    for (size_t i = data->rows - 1; i > 0; i--) {
        const size_t j = (size_t)(fmat_rng_uniform(rng) * (float)(i + 1));
        if (i == j) continue;
        for (size_t c = 0; c < data->cols; c++) {
            const float t = data->data[(i * data->cols) + c];
            data->data[(i * data->cols) + c] = data->data[(j * data->cols) + c];
            data->data[(j * data->cols) + c] = t;
        }
        if (labels) {
            for (size_t c = 0; c < labels->cols; c++) {
                const float t = labels->data[(i * labels->cols) + c];
                labels->data[(i * labels->cols) + c] = labels->data[(j * labels->cols) + c];
                labels->data[(j * labels->cols) + c] = t;
            }
        }
    }
    return true;
}

/**
 * @brief Builds a one-hot label matrix from integer class indices.
 *
 * Allocates a @p rows x @p classes zero matrix and sets
 * @c out.data[r*classes + labels[r]] = 1.0f for each sample. Used by
 * classification training loops and fmat_accuracy(). If any label is out of
 * range [0, classes), the partially built matrix is freed and an invalid
 * matrix is returned, so validation is atomic from the caller's view.
 *
 * @param rows    Number of samples/rows.
 * @param classes Number of classes/columns.
 * @param labels  Array of @p rows indices, each < classes.
 * @return New one-hot matrix, or invalid on bad arguments/alloc failure.
 */
static inline FMat fmat_one_hot(size_t rows, size_t classes, const size_t* labels) {
    FMat out = {0, 0, NULL};
    if (!labels || rows == 0 || classes == 0) return out;
    out = fmat_create(rows, classes);
    if (!out.data) return out;
    for (size_t r = 0; r < rows; r++) {
        if (labels[r] >= classes) {
            fmat_destroy(&out);
            return out;
        }
        fmat_set(&out, r, labels[r], 1.0f);
    }
    return out;
}

/**
 * @brief Classification accuracy from argmax of predictions vs one-hot labels.
 *
 * For each row, finds the column with the highest prediction value (first
 * maximum on ties) and the column with the highest one-hot value, and counts
 * matches. Because argmax is taken directly, predictions may be raw logits or
 * softmax probabilities; both produce identical accuracies when columns match
 * class order. Returns a fraction in [0, 1], or -1.0f for invalid input or
 * shape mismatch.
 *
 * @param predictions samples x classes score/probability matrix.
 * @param onehot      samples x classes one-hot ground-truth matrix.
 * @return Accuracy fraction, or -1.0f on invalid input.
 */
static inline float fmat_accuracy(const FMat* predictions, const FMat* onehot) {
    if (!fmat_valid(predictions) || !fmat_valid(onehot) || predictions->rows != onehot->rows ||
        predictions->cols != onehot->cols) {
        return -1.0f;
    }
    size_t correct = 0;
    for (size_t r = 0; r < predictions->rows; r++) {
        size_t bp = 0;
        size_t bt = 0;
        for (size_t c = 1; c < predictions->cols; c++) {
            if (fmat_get(predictions, r, c) > fmat_get(predictions, r, bp)) bp = c;
            if (fmat_get(onehot, r, c) > fmat_get(onehot, r, bt)) bt = c;
        }
        if (bp == bt) correct++;
    }
    return (float)correct / (float)predictions->rows;
}

/* ==================================================
   FMat Extended Utilities: element-wise operations
   ================================================== */

/**
 * @brief Negates every element of a matrix in place.
 *
 * Linear scan over the contiguous row-major block. Fails without modifying
 * the matrix if @p m is invalid.
 *
 * @param m Matrix to negate.
 * @return true on success; false if @p m is invalid.
 */
static inline bool fmat_neg_ip(FMat* m) {
    if (!fmat_valid(m)) return false;
    for (size_t i = 0; i < m->rows * m->cols; i++) m->data[i] = -m->data[i];
    return true;
}

/**
 * @brief Out-of-place negation of every element.
 *
 * Deep-copies the matrix and calls fmat_neg_ip() on the copy. Returns an
 * invalid matrix if the source is invalid or allocation fails.
 *
 * @param m Source matrix.
 * @return New negated matrix, or invalid on failure.
 */
static inline FMat fmat_neg(const FMat* m) {
    FMat r = fmat_copy(m);
    fmat_neg_ip(&r);
    return r;
}

/**
 * @brief Element-wise division @c a /= b in place, with zero guard.
 *
 * Requires identical shapes. For each element, if @c |b_i| < 1e-12 the result
 * is set to 0 instead of dividing by a near-zero denominator, preventing
 * NaN/Inf propagation in masking and normalization operations. Otherwise it
 * stores @c a_i / b_i. Both matrices remain valid and @p b is unmodified.
 *
 * @param a Numerator/destination matrix.
 * @param b Denominator matrix (same shape as @p a).
 * @return true on success; false on shape mismatch/invalid input.
 */
static inline bool fmat_div_ip(FMat* a, const FMat* b) {
    if (!fmat_valid(a) || !fmat_valid(b) || a->rows != b->rows || a->cols != b->cols) return false;
    for (size_t i = 0; i < a->rows * a->cols; i++) {
        const float d = b->data[i];
        a->data[i] = (fabsf(d) < 1e-12f) ? 0.0f : a->data[i] / d;
    }
    return true;
}

/**
 * @brief Out-of-place element-wise division @c a / b.
 *
 * Copies @p a and calls fmat_div_ip(&r, b), inheriting the same zero-guard
 * behavior (zero divisors produce zero). Returns an invalid matrix if inputs
 * are invalid, shapes differ, or allocation fails.
 *
 * @param a Numerator matrix.
 * @param b Denominator matrix.
 * @return New element-wise quotient, or invalid on failure.
 */
static inline FMat fmat_div(const FMat* a, const FMat* b) {
    FMat r = fmat_copy(a);
    fmat_div_ip(&r, b);
    return r;
}

/**
 * @brief AXPY operation in place: @c y += alpha * x.
 *
 * Classic BLAS axpy pattern over flattened row-major storage. Used for
 * gradient accumulation, momentum/SGD updates, and weighted residual
 * additions. Shapes must match exactly; on failure neither matrix is
 * modified and false is returned.
 *
 * @param y     Destination matrix updated in place.
 * @param alpha Scalar multiplier.
 * @param x     Source matrix (same shape as @p y).
 * @return true on success; false on shape mismatch/invalid input.
 */
static inline bool fmat_axpy_ip(FMat* y, float alpha, const FMat* x) {
    if (!fmat_valid(y) || !fmat_valid(x) || y->rows != x->rows || y->cols != x->cols) return false;
    for (size_t i = 0; i < y->rows * y->cols; i++) y->data[i] += alpha * x->data[i];
    return true;
}

/**
 * @brief Out-of-place linear interpolation between two matrices.
 *
 * For every element computes @c a_i + (b_i - a_i) * t equivalent to
 * @c (1-t)*a_i + t*b_i, which is slightly more accurate near t=0 when @p a
 * dominates. @p t is not clamped, so extrapolation is allowed. Shapes must
 * match; returns an invalid matrix on mismatch/invalid input/alloc failure.
 *
 * @param a Start matrix (t = 0).
 * @param b End matrix (t = 1).
 * @param t Interpolation factor (unclamped).
 * @return New interpolated matrix.
 */
static inline FMat fmat_lerp(const FMat* a, const FMat* b, float t) {
    FMat r = {0, 0, NULL};
    if (!fmat_valid(a) || !fmat_valid(b) || a->rows != b->rows || a->cols != b->cols) return r;
    r = fmat_create(a->rows, a->cols);
    if (!r.data) return r;
    for (size_t i = 0; i < r.rows * r.cols; i++) {
        r.data[i] = a->data[i] + ((b->data[i] - a->data[i]) * t);
    }
    return r;
}

/**
 * @brief Out-of-place element-wise absolute value.
 *
 * Copies the input and replaces each element with @c fabsf(value). Returns
 * an invalid matrix if input is invalid or allocation fails.
 *
 * @param m Source matrix.
 * @return New matrix of absolute values.
 */
static inline FMat fmat_abs(const FMat* m) {
    FMat r = fmat_copy(m);
    if (r.data) {
        for (size_t i = 0; i < r.rows * r.cols; i++) r.data[i] = fabsf(r.data[i]);
    }
    return r;
}

/**
 * @brief In-place element-wise absolute value.
 *
 * @param m Matrix to transform in place.
 * @return true on success; false if @p m is invalid.
 */
static inline bool fmat_abs_ip(FMat* m) {
    if (!fmat_valid(m)) return false;
    for (size_t i = 0; i < m->rows * m->cols; i++) m->data[i] = fabsf(m->data[i]);
    return true;
}

/**
 * @brief Clamps every element into the closed interval [lo, hi] in place.
 *
 * Rejects an inverted interval (@p lo > @p hi) and invalid matrices.
 * Elements below @p lo are raised to @p lo; elements above @p hi are
 * lowered to @p hi; values inside are untouched. Common for gradient/value
 * clipping and activation range limiting.
 *
 * @param m  Matrix to clamp in place.
 * @param lo Lower bound (inclusive).
 * @param hi Upper bound (inclusive, must be >= lo).
 * @return true on success; false on invalid input or lo > hi.
 */
static inline bool fmat_clamp_ip(FMat* m, float lo, float hi) {
    if (!fmat_valid(m) || lo > hi) return false;
    for (size_t i = 0; i < m->rows * m->cols; i++) {
        if (m->data[i] < lo) m->data[i] = lo;
        if (m->data[i] > hi) m->data[i] = hi;
    }
    return true;
}

/**
 * @brief Out-of-place clamp of every element into [lo, hi].
 *
 * Copies @p m and applies fmat_clamp_ip(). Returns invalid matrix if input
 * is invalid, interval is inverted, or allocation fails.
 *
 * @param m  Source matrix.
 * @param lo Lower bound (inclusive).
 * @param hi Upper bound (inclusive).
 * @return New clamped matrix.
 */
static inline FMat fmat_clamp(const FMat* m, float lo, float hi) {
    FMat r = fmat_copy(m);
    fmat_clamp_ip(&r, lo, hi);
    return r;
}

/**
 * @brief Element-wise exponential, out-of-place.
 *
 * Applies @c expf to every element through fmat_apply(). Useful for
 * probability conversions and exponential parameterizations. Note that
 * large positive inputs overflow to Inf; softmax/log-softmax functions
 * subtract maxima first for numerical stability.
 *
 * @param m Source matrix.
 * @return New matrix with element-wise exponentials.
 */
static inline FMat fmat_exp(const FMat* m) { return fmat_apply(m, expf); }

/**
 * @brief In-place element-wise exponential.
 *
 * @param m Matrix to exponentiate in place.
 * @return true on success; false if @p m is invalid.
 */
static inline bool fmat_exp_ip(FMat* m) {
    if (!fmat_valid(m)) return false;
    for (size_t i = 0; i < m->rows * m->cols; i++) m->data[i] = expf(m->data[i]);
    return true;
}

/**
 * @brief Element-wise natural logarithm, out-of-place with input clamp.
 *
 * Each input is clamped to at least @c 1e-12 before @c logf, so zero or
 * negative values produce the finite floor @c log(1e-12) rather than NaN/Inf
 * (matching common probability-loss guards). Returns invalid matrix on
 * invalid input/allocation failure.
 *
 * @param m Source matrix.
 * @return New matrix of clamped natural logarithms.
 */
static inline FMat fmat_log(const FMat* m) {
    FMat r = fmat_copy(m);
    if (r.data) {
        for (size_t i = 0; i < r.rows * r.cols; i++) r.data[i] = logf(fmaxf(r.data[i], 1e-12f));
    }
    return r;
}

/**
 * @brief Element-wise square root, out-of-place with negative clamp.
 *
 * Clamps each input to at least 0.0f before @c sqrtf, so tiny negative
 * rounding errors (for example from covariance matrices) return 0 instead
 * of NaN. Returns invalid matrix on invalid input/allocation failure.
 *
 * @param m Source matrix.
 * @return New matrix of non-negative square roots.
 */
static inline FMat fmat_sqrt(const FMat* m) {
    FMat r = fmat_copy(m);
    if (r.data) {
        for (size_t i = 0; i < r.rows * r.cols; i++) r.data[i] = sqrtf(fmaxf(r.data[i], 0.0f));
    }
    return r;
}

/**
 * @brief Element-wise power @f$ x^p @f$, out-of-place.
 *
 * Applies @c powf(x, p) to every element. Fractional powers of negative
 * inputs produce NaN per standard C math semantics; caller is responsible
 * for domain constraints. Returns invalid matrix on invalid input/alloc fail.
 *
 * @param m Source matrix.
 * @param p Constant exponent.
 * @return New matrix with element-wise powers.
 */
static inline FMat fmat_pow(const FMat* m, float p) {
    FMat r = fmat_copy(m);
    if (r.data) {
        for (size_t i = 0; i < r.rows * r.cols; i++) r.data[i] = powf(r.data[i], p);
    }
    return r;
}

/**
 * @brief Element-wise maximum of two same-shaped matrices.
 *
 * For each element selects the larger operand (ties keep @p a because the
 * comparison is strict @c >). Often used to implement ReLU-like masks,
 * positive-part decompositions, and robustness clipping.
 *
 * @param a First matrix.
 * @param b Second matrix (same shape).
 * @return New matrix of element-wise maxima, or invalid on mismatch/alloc.
 */
static inline FMat fmat_maximum(const FMat* a, const FMat* b) {
    FMat r = {0, 0, NULL};
    if (!fmat_valid(a) || !fmat_valid(b) || a->rows != b->rows || a->cols != b->cols) return r;
    r = fmat_create(a->rows, a->cols);
    if (!r.data) return r;
    for (size_t i = 0; i < r.rows * r.cols; i++) {
        r.data[i] = a->data[i] > b->data[i] ? a->data[i] : b->data[i];
    }
    return r;
}

/**
 * @brief Element-wise minimum of two same-shaped matrices.
 *
 * Mirror of fmat_maximum(): selects the smaller operand using strict @c <
 * comparison (ties keep @p a). Returns invalid on shape mismatch/invalid
 * input/allocation failure.
 *
 * @param a First matrix.
 * @param b Second matrix (same shape).
 * @return New matrix of element-wise minima, or invalid on mismatch/alloc.
 */
static inline FMat fmat_minimum(const FMat* a, const FMat* b) {
    FMat r = {0, 0, NULL};
    if (!fmat_valid(a) || !fmat_valid(b) || a->rows != b->rows || a->cols != b->cols) return r;
    r = fmat_create(a->rows, a->cols);
    if (!r.data) return r;
    for (size_t i = 0; i < r.rows * r.cols; i++) {
        r.data[i] = a->data[i] < b->data[i] ? a->data[i] : b->data[i];
    }
    return r;
}

/**
 * @brief Tests whether every matrix element is finite.
 *
 * Returns false for invalid matrices and for matrices containing any NaN or
 * +/-Inf, making it a cheap post-step divergence check in training loops or
 * geometric transforms.
 *
 * @param m Matrix to validate.
 * @return true if valid and all elements finite.
 */
static inline bool fmat_is_finite(const FMat* m) {
    if (!fmat_valid(m)) return false;
    for (size_t i = 0; i < m->rows * m->cols; i++) {
        if (!isfinite(m->data[i])) return false;
    }
    return true;
}

/* ==================================================
   FMat Extended Utilities: dense linear algebra
   ================================================== */

/**
 * @brief Internal helper: swaps two rows of a row-major matrix in place.
 *
 * Exchanges all @c m->cols floats between rows @p a and @p b with an
 * element-wise swap loop. Used by LU/determinant pivoting and internal
 * matrix routines; callers must pass valid row indices and a valid matrix.
 *
 * @param m Row-major matrix to modify.
 * @param a First row index.
 * @param b Second row index.
 */
static inline void fmat_swap_rows_internal(FMat* m, size_t a, size_t b) {
    if (a == b) return;
    for (size_t c = 0; c < m->cols; c++) {
        const float t = m->data[(a * m->cols) + c];
        m->data[(a * m->cols) + c] = m->data[(b * m->cols) + c];
        m->data[(b * m->cols) + c] = t;
    }
}

/**
 * @brief LU decomposition with partial pivoting: @f$ P A = L U @f$.
 *
 * Factors a square n x n matrix by Gaussian elimination with row pivoting.
 * The working copy of @p A is transformed in place:
 * - For each column @c k, searches rows @c k..n-1 for the largest absolute
 *   value in column @c k. If it is below @c 1e-12 the matrix is considered
 *   singular and the operation fails.
 * - If the pivot row differs from @c k, swaps those full rows in @c U and
 *   @c P, and swaps the already-computed prefix columns @c 0..k-1 in @c L
 *   (lower-triangular L rows must follow the same row permutation).
 * - Eliminates rows below the pivot, storing the multipliers in @c L and
 *   zeroing the eliminated column of @c U.
 *
 * Outputs:
 * - @p L_out: unit lower-triangular factor (diagonal 1).
 * - @p U_out: upper-triangular factor.
 * - @p P_out: permutation matrix such that @c P*A == L*U.
 *
 * All three outputs are freshly allocated and any previous contents are
 * overwritten with an empty matrix first. If factorization fails, all
 * outputs remain empty and internal storage is freed. Complexity is
 * @c O(n^3) time and @c O(n^2) temporary/output memory.
 *
 * @param[in]  A     Square matrix n x n.
 * @param[out] L_out Receives unit lower-triangular L.
 * @param[out] U_out Receives upper-triangular U.
 * @param[out] P_out Receives permutation matrix P.
 * @return true on success; false if singular, invalid, or out of memory.
 */
static inline bool fmat_lu(const FMat* A, FMat* L_out, FMat* U_out, FMat* P_out) {
    if (L_out) *L_out = (FMat){0, 0, NULL};
    if (U_out) *U_out = (FMat){0, 0, NULL};
    if (P_out) *P_out = (FMat){0, 0, NULL};
    if (!fmat_valid(A) || A->rows != A->cols || !L_out || !U_out || !P_out) return false;

    const size_t n = A->rows;
    FMat U = fmat_copy(A);
    FMat L = fmat_identity(n);
    FMat P = fmat_identity(n);
    bool ok = false;
    do {
        if (!fmat_valid(&U) || !fmat_valid(&L) || !fmat_valid(&P)) break;
        for (size_t k = 0; k < n; k++) {
            // Partial pivoting: find the largest magnitude entry in column k.
            size_t pivot = k;
            float max_abs = fabsf(fmat_get(&U, k, k));
            for (size_t i = k + 1; i < n; i++) {
                const float v = fabsf(fmat_get(&U, i, k));
                if (v > max_abs) {
                    max_abs = v;
                    pivot = i;
                }
            }
            if (max_abs < 1e-12f) break;
            if (pivot != k) {
                // Apply the row swap to U, P, and already-computed L columns.
                fmat_swap_rows_internal(&U, k, pivot);
                fmat_swap_rows_internal(&P, k, pivot);
                for (size_t j = 0; j < k; j++) {
                    const float t = fmat_get(&L, k, j);
                    fmat_set(&L, k, j, fmat_get(&L, pivot, j));
                    fmat_set(&L, pivot, j, t);
                }
            }
            const float diag = fmat_get(&U, k, k);
            for (size_t i = k + 1; i < n; i++) {
                // Eliminate column k below the pivot; multiplier goes into L.
                const float factor = fmat_get(&U, i, k) / diag;
                fmat_set(&L, i, k, factor);
                fmat_set(&U, i, k, 0.0f);
                for (size_t j = k + 1; j < n; j++) {
                    fmat_set(&U, i, j, fmat_get(&U, i, j) - (factor * fmat_get(&U, k, j)));
                }
            }
        }
        if (fmat_is_finite(&U) && fmat_is_finite(&L) && fmat_is_finite(&P)) {
            *L_out = L;
            L = (FMat){0, 0, NULL};
            *U_out = U;
            U = (FMat){0, 0, NULL};
            *P_out = P;
            P = (FMat){0, 0, NULL};
            ok = true;
        }
    } while (0);

    fmat_destroy(&U);
    fmat_destroy(&L);
    fmat_destroy(&P);
    return ok;
}

/**
 * @brief Solves @f$ L X = B @f$ for lower-triangular @p L by forward substitution.
 *
 * Handles multiple right-hand sides (columns of @p B). For each row @c i and
 * each RHS column @c c, accumulates @c B(i,c) minus the already-solved terms
 * @c sum_{j<i} L(i,j)*X(j,c). If @p unit_diagonal is true, L's diagonal is
 * treated as 1 and never read (which is how LU's L factor is stored);
 * otherwise the residual is divided by @c L(i,i). A diagonal magnitude below
 * @c 1e-12 aborts and returns an invalid matrix so singular systems are not
 * silently converted to Inf/NaN.
 *
 * Complexity: @c O(n^2 * k) flops; memory @c O(n*k) for the result.
 *
 * @param L             Lower-triangular n x n matrix.
 * @param B             Right-hand side n x k matrix.
 * @param unit_diagonal True if L has an implicit unit diagonal.
 * @return New n x k solution matrix, or invalid on singular/bad input/alloc.
 */
static inline FMat fmat_solve_lower(const FMat* L, const FMat* B, bool unit_diagonal) {
    FMat X = {0, 0, NULL};
    if (!fmat_valid(L) || !fmat_valid(B) || L->rows != L->cols || B->rows != L->rows) return X;
    const size_t n = L->rows;
    X = fmat_create(n, B->cols);
    if (!X.data) return X;
    for (size_t i = 0; i < n; i++) {
        for (size_t c = 0; c < B->cols; c++) {
            float sum = fmat_get(B, i, c);
            for (size_t j = 0; j < i; j++) sum -= fmat_get(L, i, j) * fmat_get(&X, j, c);
            if (!unit_diagonal) {
                const float d = fmat_get(L, i, i);
                if (fabsf(d) < 1e-12f) {
                    fmat_destroy(&X);
                    return X;
                }
                sum /= d;
            }
            fmat_set(&X, i, c, sum);
        }
    }
    return X;
}

/**
 * @brief Solves @f$ U X = B @f$ for upper-triangular @p U by backward substitution.
 *
 * Iterates rows from @c n-1 down to 0 (using an unsigned-safe
 * @c for(size_t ii=n; ii-- > 0;) loop) and for each right-hand side column c
 * subtracts the known upper-triangle contributions
 * @c sum_{j>ii} U(ii,j)*X(j,c) from @c B(ii,c), then divides by @c U(ii,ii).
 * A diagonal magnitude below @c 1e-12 aborts and returns an invalid matrix.
 *
 * Complexity: @c O(n^2 * k) flops; memory @c O(n*k) for the result.
 *
 * @param U Upper-triangular n x n matrix.
 * @param B Right-hand side n x k matrix.
 * @return New n x k solution matrix, or invalid on singular/bad input/alloc.
 */
static inline FMat fmat_solve_upper(const FMat* U, const FMat* B) {
    FMat X = {0, 0, NULL};
    if (!fmat_valid(U) || !fmat_valid(B) || U->rows != U->cols || B->rows != U->rows) return X;
    const size_t n = U->rows;
    X = fmat_create(n, B->cols);
    if (!X.data) return X;
    for (size_t ii = n; ii-- > 0;) {
        for (size_t c = 0; c < B->cols; c++) {
            float sum = fmat_get(B, ii, c);
            for (size_t j = ii + 1; j < n; j++) sum -= fmat_get(U, ii, j) * fmat_get(&X, j, c);
            const float d = fmat_get(U, ii, ii);
            if (fabsf(d) < 1e-12f) {
                fmat_destroy(&X);
                return X;
            }
            fmat_set(&X, ii, c, sum / d);
        }
    }
    return X;
}

/**
 * @brief Solves the linear system @f$ A X = B @f$ via LU with partial pivoting.
 *
 * Factors @p A with fmat_lu() into @c P*A=L*U, applies the permutation to the
 * right-hand sides (@c Pb=P*B), solves @c L*y=Pb with forward substitution
 * (unit diagonal), then solves @c U*x=y with backward substitution. The
 * implementation allocates each intermediate explicitly and uses a do/while
 * cleanup block so every temporary is released on any failure path. Multiple
 * right-hand sides are supported; @p B is n x k and @p out receives n x k.
 *
 * @param A   Square n x n coefficient matrix.
 * @param B   n x k right-hand side matrix.
 * @param out Non-null output receiving the n x k solution.
 * @return true on success; false if singular or on bad input/alloc failure.
 */
static inline bool fmat_solve(const FMat* A, const FMat* B, FMat* out) {
    if (out) *out = (FMat){0, 0, NULL};
    if (!fmat_valid(A) || !fmat_valid(B) || A->rows != A->cols || B->rows != A->rows || !out)
        return false;

    FMat L = {0, 0, NULL};
    FMat U = {0, 0, NULL};
    FMat P = {0, 0, NULL};
    FMat Pb = {0, 0, NULL};
    FMat y = {0, 0, NULL};
    FMat x = {0, 0, NULL};
    bool ok = false;
    do {
        if (!fmat_lu(A, &L, &U, &P)) break;
        Pb = fmat_mul(&P, B);
        if (!fmat_valid(&Pb)) break;
        y = fmat_solve_lower(&L, &Pb, true);
        if (!fmat_valid(&y)) break;
        x = fmat_solve_upper(&U, &y);
        if (!fmat_valid(&x)) break;
        *out = x;
        x = (FMat){0, 0, NULL};
        ok = true;
    } while (0);
    fmat_destroy(&L);
    fmat_destroy(&U);
    fmat_destroy(&P);
    fmat_destroy(&Pb);
    fmat_destroy(&y);
    fmat_destroy(&x);
    return ok;
}

/**
 * @brief Determinant of a square matrix via partial-pivoted elimination.
 *
 * Copies @p A and performs Gaussian elimination with row pivoting. Each pivot
 * swap flips the running sign; the determinant is the product of the final
 * diagonal entries times that sign, accumulated in double precision to limit
 * rounding drift. A pivot magnitude below @c 1e-12 returns 0.0f (singular or
 * numerically rank-deficient). Invalid or non-square inputs also return 0.0f.
 *
 * Complexity: @c O(n^3) time and @c O(n^2) temporary storage.
 *
 * @param A Square matrix.
 * @return Determinant, or 0.0f if singular/invalid.
 */
static inline float fmat_determinant(const FMat* A) {
    if (!fmat_valid(A) || A->rows != A->cols) return 0.0f;
    const size_t n = A->rows;
    FMat U = fmat_copy(A);
    if (!U.data) return 0.0f;
    double det = 1.0;
    float sign = 1.0f;
    for (size_t k = 0; k < n; k++) {
        size_t pivot = k;
        float max_abs = fabsf(fmat_get(&U, k, k));
        for (size_t i = k + 1; i < n; i++) {
            const float v = fabsf(fmat_get(&U, i, k));
            if (v > max_abs) {
                max_abs = v;
                pivot = i;
            }
        }
        if (max_abs < 1e-12f) {
            fmat_destroy(&U);
            return 0.0f;
        }
        if (pivot != k) {
            fmat_swap_rows_internal(&U, k, pivot);
            sign = -sign;
        }
        const float diag = fmat_get(&U, k, k);
        det *= (double)diag;
        for (size_t i = k + 1; i < n; i++) {
            const float factor = fmat_get(&U, i, k) / diag;
            for (size_t j = k + 1; j < n; j++) {
                fmat_set(&U, i, j, fmat_get(&U, i, j) - (factor * fmat_get(&U, k, j)));
            }
        }
    }
    fmat_destroy(&U);
    return sign * (float)det;
}

/**
 * @brief Matrix inverse via LU solve.
 *
 * Builds an n x n identity matrix and solves @c A*X=I with fmat_solve(),
 * which uses partial-pivoted LU factorization and triangular solves. Solving
 * against the identity computes all inverse columns in one factorization,
 * making this both simpler and faster than Gauss-Jordan elimination for
 * multiple right-hand sides. Returns false (leaving @p out empty) if @p A is
 * invalid, non-square, singular, or if allocation fails.
 *
 * @param A   Square n x n matrix to invert.
 * @param out Non-null output receiving the inverse.
 * @return true on success; false on singular/bad input/allocation failure.
 */
static inline bool fmat_inverse(const FMat* A, FMat* out) {
    if (out) *out = (FMat){0, 0, NULL};
    if (!fmat_valid(A) || A->rows != A->cols || !out) return false;
    FMat I = fmat_identity(A->rows);
    if (!I.data) return false;
    FMat inv = {0, 0, NULL};
    const bool ok = fmat_solve(A, &I, &inv);
    fmat_destroy(&I);
    if (!ok) return false;
    *out = inv;
    return true;
}

/**
 * @brief Cholesky decomposition @f$ A = L L^T @f$ of an SPD matrix.
 *
 * Computes the lower-triangular factor row by row using the standard
 * Cholesky-Banachiewicz recurrence:
 * @f$ L_{ij} = (A_{ij} - \sum_{k<j} L_{ik}L_{jk}) / L_{jj} @f$ for @c j<i,
 * and @f$ L_{ii} = \sqrt{A_{ii} - \sum_{k<i} L_{ik}^2} @f$ on the diagonal.
 * Only the lower triangle of @p A is read because symmetry is assumed.
 * Sums use double precision, and any diagonal radicand <= @c 1e-12 means the
 * matrix is not positive definite: the partially built factor is freed and
 * false is returned. Zero-initialization from fmat_create() leaves the upper
 * triangle of L exactly zero.
 *
 * Complexity: @c O(n^3/6) flops, @c O(n^2) output storage.
 *
 * @param[in]  A     Square symmetric matrix (lower triangle read).
 * @param[out] L_out Receives the lower-triangular factor.
 * @return true on success; false if not positive definite/bad input/alloc.
 */
static inline bool fmat_cholesky(const FMat* A, FMat* L_out) {
    if (L_out) *L_out = (FMat){0, 0, NULL};
    if (!fmat_valid(A) || A->rows != A->cols || !L_out) return false;
    const size_t n = A->rows;
    FMat L = fmat_create(n, n);
    if (!L.data) return false;
    for (size_t i = 0; i < n; i++) {
        for (size_t j = 0; j <= i; j++) {
            // Cholesky-Banachiewicz recurrence: subtract dot product of row
            // prefixes L[i,0..j-1] and L[j,0..j-1] from A[i,j].
            double sum = (double)fmat_get(A, i, j);
            for (size_t k = 0; k < j; k++) {
                sum -= (double)fmat_get(&L, i, k) * fmat_get(&L, j, k);
            }
            if (i == j) {
                if (sum <= 1e-12) {
                    fmat_destroy(&L);
                    return false;
                }
                fmat_set(&L, i, j, (float)sqrt(sum));
            } else {
                fmat_set(&L, i, j, (float)(sum / (double)fmat_get(&L, j, j)));
            }
        }
    }
    *L_out = L;
    return true;
}

/**
 * @brief Tests whether a matrix is symmetric positive definite.
 *
 * A symmetric matrix is positive definite if and only if it has a Cholesky
 * factorization with strictly positive pivots. This function attempts
 * fmat_cholesky() on a temporary factor, destroys it, and returns whether
 * factorization succeeded. Non-square/invalid inputs return false.
 *
 * @param A Matrix to test (lower triangle used).
 * @return true if Cholesky succeeds; false otherwise.
 */
static inline bool fmat_is_positive_definite(const FMat* A) {
    FMat L = {0, 0, NULL};
    const bool ok = fmat_cholesky(A, &L);
    fmat_destroy(&L);
    return ok;
}

/**
 * @brief Solves @f$ A X = B @f$ for SPD @p A given its Cholesky factor L.
 *
 * Uses the factorization @f$ A = L L^T @f$ in two triangular solves:
 * first forward-solve @c L*y = B, then back-solve
 * @c L^T*x = y after transposing @p L. Because no pivoting is required for
 * SPD matrices this is about half the work of LU and preserves symmetry.
 * All intermediates are destroyed on both success and failure paths.
 *
 * @param L   Lower-triangular factor from fmat_cholesky(A).
 * @param B   Right-hand side n x k matrix.
 * @param out Non-null output receiving the n x k solution.
 * @return true on success; false on bad input/singular factor/alloc failure.
 */
static inline bool fmat_cholesky_solve(const FMat* L, const FMat* B, FMat* out) {
    if (out) *out = (FMat){0, 0, NULL};
    if (!fmat_valid(L) || !fmat_valid(B) || L->rows != L->cols || B->rows != L->rows || !out)
        return false;
    FMat y = fmat_solve_lower(L, B, false);
    if (!fmat_valid(&y)) return false;
    FMat Lt = fmat_transpose(L);
    if (!fmat_valid(&Lt)) {
        fmat_destroy(&y);
        return false;
    }
    FMat x = fmat_solve_upper(&Lt, &y);
    fmat_destroy(&y);
    fmat_destroy(&Lt);
    if (!fmat_valid(&x)) return false;
    *out = x;
    return true;
}

/**
 * @brief Thin QR decomposition @f$ A = Q R @f$ via reorthogonalized MGS.
 *
 * For an m x n matrix @p A with @c k=min(m,n), produces Q (m x k, orthonormal
 * columns) and R (k x n, upper-trapezoidal) such that @c Q*R approximates A
 * to floating-point precision. The implementation is column-oriented
 * modified Gram-Schmidt:
 *
 * 1. Copy column @c j of A into a temporary vector @c v.
 * 2. Orthogonalize @c v against existing columns of Q, accumulating each
 *    projection into @c R(i,j). Two passes are performed ("twice is enough"
 *    reorthogonalization) to restore orthogonality lost to cancellation.
 * 3. For the first k columns, measure @c ||v||, store it on @c R(j,j) and
 *    normalize @c v into column @c j of Q.
 * 4. If a column is numerically rank-deficient (@c ||v|| <= 1e-7), instead of
 *    storing an arbitrary zero column the code searches standard basis
 *    vectors for one that remains linearly independent of earlier Q columns
 *    and normalizes its residual, keeping Q orthonormal. @c R(j,j) stays 0,
 *    so the factorization still represents the rank-deficient A.
 *
 * For wide matrices (m < n), @c j>=k columns are fully projected onto the
 * existing Q basis and only contribute to R. The result is exact for
 * full-rank matrices and graceful for rank-deficient ones.
 *
 * @param A     Input m x n matrix.
 * @param Q_out Receives thin m x k orthonormal factor.
 * @param R_out Receives thin k x n upper-trapezoidal factor.
 * @return true on success; false on invalid input/allocation failure.
 */
static inline bool fmat_qr(const FMat* A, FMat* Q_out, FMat* R_out) {
    if (Q_out) *Q_out = (FMat){0, 0, NULL};
    if (R_out) *R_out = (FMat){0, 0, NULL};
    if (!fmat_valid(A) || !Q_out || !R_out) return false;
    const size_t m = A->rows;
    const size_t n = A->cols;
    const size_t k = (m < n) ? m : n;
    FMat Q = fmat_create(m, k);
    FMat R = fmat_create(k, n);
    float* v = (float*)malloc(m * sizeof(float));
    float* w = (float*)malloc(m * sizeof(float));
    bool ok = false;
    do {
        if (!fmat_valid(&Q) || !fmat_valid(&R) || !v || !w) break;
        for (size_t j = 0; j < n; j++) {
            for (size_t r = 0; r < m; r++) v[r] = fmat_get(A, r, j);
            const size_t lim = (j < k) ? j : k;
            // Two MGS passes give near-machine-precision orthogonality.
            for (int pass = 0; pass < 2; pass++) {
                for (size_t i = 0; i < lim; i++) {
                    double dot = 0.0;
                    for (size_t r = 0; r < m; r++) dot += (double)fmat_get(&Q, r, i) * v[r];
                    const float d = (float)dot;
                    fmat_set(&R, i, j, fmat_get(&R, i, j) + d);
                    for (size_t r = 0; r < m; r++) v[r] -= d * fmat_get(&Q, r, i);
                }
            }
            if (j < k) {
                double norm_sq = 0.0;
                for (size_t r = 0; r < m; r++) norm_sq += (double)v[r] * v[r];
                const float norm = (float)sqrt(norm_sq);
                fmat_set(&R, j, j, norm);
                if (norm > 1e-7f) {
                    const float inv = 1.0f / norm;
                    for (size_t r = 0; r < m; r++) fmat_set(&Q, r, j, v[r] * inv);
                } else {
                    // Complete rank-deficient Q with an orthonormal vector.
                    bool found = false;
                    for (size_t cand = 0; cand < m && !found; cand++) {
                        for (size_t r = 0; r < m; r++) w[r] = (r == cand) ? 1.0f : 0.0f;
                        for (size_t i = 0; i < j; i++) {
                            double dot = 0.0;
                            for (size_t r = 0; r < m; r++) dot += (double)fmat_get(&Q, r, i) * w[r];
                            const float d = (float)dot;
                            for (size_t r = 0; r < m; r++) w[r] -= d * fmat_get(&Q, r, i);
                        }
                        double wn = 0.0;
                        for (size_t r = 0; r < m; r++) wn += (double)w[r] * w[r];
                        const float wnorm = (float)sqrt(wn);
                        if (wnorm > 1e-6f) {
                            const float inv = 1.0f / wnorm;
                            for (size_t r = 0; r < m; r++) fmat_set(&Q, r, j, w[r] * inv);
                            found = true;
                        }
                    }
                }
            }
        }
        *Q_out = Q;
        Q = (FMat){0, 0, NULL};
        *R_out = R;
        R = (FMat){0, 0, NULL};
        ok = true;
    } while (0);
    free(v);
    free(w);
    fmat_destroy(&Q);
    fmat_destroy(&R);
    return ok;
}

/**
 * @brief Eigen-decomposition of a real symmetric matrix via cyclic Jacobi.
 *
 * Copies @p A into a working matrix T and maintains an eigenvector accumulator
 * V initialized to the identity. Each Jacobi sweep visits all off-diagonal
 * pairs @c (p,q) (p<q); when @c |T(p,q)| is non-negligible it constructs the
 * exact Givens/Jacobi plane rotation
 * @c phi = 0.5*atan2(2*T(p,q), T(p,p)-T(q,q)), then applies @c J^T*T*J to all
 * rows/columns touching p or q and right-multiplies V by J. This annihilates
 * T(p,q) exactly while preserving symmetry. Sweeps repeat until the largest
 * off-diagonal magnitude drops below 1e-9 (or 100 sweeps max for safety).
 *
 * On convergence, diagonal entries of T are the eigenvalues and columns of V
 * are the corresponding eigenvectors (@c A*V = V*diag(lambda)). Eigenvalues
 * and eigenvector columns are then sorted in descending order with a small
 * selection sort so callers can rely on stable PC/singular-value ordering.
 *
 * The algorithm is more accurate for small/medium symmetric matrices than
 * forming the characteristic polynomial and is robust for repeated
 * eigenvalues. It assumes @p A is symmetric (only the used triangle is
 * mirrored during updates).
 *
 * @param[in]  A           n x n symmetric matrix.
 * @param[out] values_out  n x 1 eigenvalues sorted descending.
 * @param[out] vectors_out n x n eigenvectors as columns matching values.
 * @return true on success; false on bad input/invalid/non-square/alloc fail.
 */
static inline bool fmat_eigen_symmetric(const FMat* A, FMat* values_out, FMat* vectors_out) {
    if (values_out) *values_out = (FMat){0, 0, NULL};
    if (vectors_out) *vectors_out = (FMat){0, 0, NULL};
    if (!fmat_valid(A) || A->rows != A->cols || !values_out || !vectors_out) return false;
    const size_t n = A->rows;
    FMat T = fmat_copy(A);
    FMat V = fmat_identity(n);
    bool ok = false;
    do {
        if (!fmat_valid(&T) || !fmat_valid(&V)) break;
        for (int sweep = 0; sweep < 100; sweep++) {
            float max_off = 0.0f;
            for (size_t p = 0; p < n; p++) {
                for (size_t q = p + 1; q < n; q++) {
                    const float av = fabsf(fmat_get(&T, p, q));
                    if (av > max_off) max_off = av;
                }
            }
            if (max_off < 1e-9f) break;
            for (size_t p = 0; p < n; p++) {
                for (size_t q = p + 1; q < n; q++) {
                    const float apq = fmat_get(&T, p, q);
                    if (fabsf(apq) < 1e-15f) continue;
                    const float app = fmat_get(&T, p, p);
                    const float aqq = fmat_get(&T, q, q);
                    // Choose the plane rotation that zeroes T(p,q).
                    const float phi = 0.5f * atan2f(2.0f * apq, app - aqq);
                    const float c = cosf(phi);
                    const float s = sinf(phi);

                    // Apply J^T*T*J on all rows/cols touching p or q.
                    for (size_t k = 0; k < n; k++) {
                        if (k == p || k == q) continue;
                        const float akp = fmat_get(&T, k, p);
                        const float akq = fmat_get(&T, k, q);
                        const float new_kp = (c * akp) + (s * akq);
                        const float new_kq = (-s * akp) + (c * akq);
                        fmat_set(&T, k, p, new_kp);
                        fmat_set(&T, p, k, new_kp);
                        fmat_set(&T, k, q, new_kq);
                        fmat_set(&T, q, k, new_kq);
                    }
                    // New 2x2 diagonal block; off-diagonal becomes exactly zero.
                    fmat_set(&T, p, p, (app * c * c) + (2.0f * apq * c * s) + (aqq * s * s));
                    fmat_set(&T, q, q, (app * s * s) - (2.0f * apq * c * s) + (aqq * c * c));
                    fmat_set(&T, p, q, 0.0f);
                    fmat_set(&T, q, p, 0.0f);

                    // Accumulate eigenvector rotation V = V*J.
                    for (size_t k = 0; k < n; k++) {
                        const float vkp = fmat_get(&V, k, p);
                        const float vkq = fmat_get(&V, k, q);
                        fmat_set(&V, k, p, (c * vkp) + (s * vkq));
                        fmat_set(&V, k, q, (-s * vkp) + (c * vkq));
                    }
                }
            }
        }

        FMat vals = fmat_create(n, 1);
        if (!vals.data) break;
        for (size_t i = 0; i < n; i++) vals.data[i] = fmat_get(&T, i, i);
        // Sort descending (selection sort) and keep V columns aligned.
        for (size_t i = 0; i + 1 < n; i++) {
            size_t best = i;
            for (size_t j = i + 1; j < n; j++) {
                if (vals.data[j] > vals.data[best]) best = j;
            }
            if (best != i) {
                const float tv = vals.data[i];
                vals.data[i] = vals.data[best];
                vals.data[best] = tv;
                for (size_t r = 0; r < n; r++) {
                    const float t = fmat_get(&V, r, i);
                    fmat_set(&V, r, i, fmat_get(&V, r, best));
                    fmat_set(&V, r, best, t);
                }
            }
        }
        *values_out = vals;
        *vectors_out = V;
        V = (FMat){0, 0, NULL};
        ok = true;
    } while (0);
    fmat_destroy(&T);
    fmat_destroy(&V);
    return ok;
}

/**
 * @brief Numerical rank of a matrix from its singular values.
 *
 * Runs the SVD and counts singular values strictly greater than
 * @c max_sigma * rel_tol. Using a relative cutoff makes rank detection scale
 * invariant: a tiny but well-conditioned matrix is not mistaken for zero,
 * while singular values that are just floating-point noise relative to the
 * dominant mode are treated as zero. If @p rel_tol is not positive, 1e-6 is
 * used. Invalid inputs or SVD failures return rank 0.
 *
 * @param A       m x n matrix.
 * @param rel_tol Relative tolerance (<= 0 selects 1e-6).
 * @return Numerical rank in [0, min(m,n)].
 */
static inline size_t fmat_rank(const FMat* A, float rel_tol) {
    if (!fmat_valid(A)) return 0;
    if (!(rel_tol > 0.0f)) rel_tol = 1e-6f;
    FMat u = {0, 0, NULL};
    FMat s = {0, 0, NULL};
    FMat v = {0, 0, NULL};
    if (!fmat_svd(A, &u, &s, &v)) return 0;
    const float cutoff = fmat_get(&s, 0, 0) * rel_tol;
    size_t rank = 0;
    for (size_t i = 0; i < s.rows; i++) {
        if (fmat_get(&s, i, 0) > cutoff) rank++;
    }
    fmat_destroy(&u);
    fmat_destroy(&s);
    fmat_destroy(&v);
    return rank;
}

/**
 * @brief 2-norm condition number @f$ \sigma_{max}/\sigma_{min} @f$ from SVD.
 *
 * Computes the thin SVD and divides the largest singular value by the
 * smallest (SVD outputs are sorted descending). If the smallest singular
 * value is <= @c 1e-12 * sigma_max the matrix is numerically singular and
 * positive infinity is returned. The condition number bounds relative error
 * amplification when solving linear systems and characterizes training-set
 * conditioning; values near 1 indicate orthogonal/well-conditioned matrices.
 *
 * @param A m x n matrix.
 * @return Condition number >= 1, or +INFINITY if singular/invalid.
 */
static inline float fmat_condition_number(const FMat* A) {
    if (!fmat_valid(A)) return INFINITY;
    FMat u = {0, 0, NULL};
    FMat s = {0, 0, NULL};
    FMat v = {0, 0, NULL};
    if (!fmat_svd(A, &u, &s, &v)) return INFINITY;
    const float smax = fmat_get(&s, 0, 0);
    const float smin = fmat_get(&s, s.rows - 1, 0);
    fmat_destroy(&u);
    fmat_destroy(&s);
    fmat_destroy(&v);
    if (smin <= 1e-12f * smax) return INFINITY;
    return smax / smin;
}

/**
 * @brief Computes the Gram matrix @f$ X^T X @f$.
 *
 * For an m x n input @p X (usually m samples as rows, n features as columns)
 * returns the symmetric n x n matrix of pairwise feature inner products.
 * Implemented via fmat_mul_ta(X,X), which computes @c X^T*X directly from
 * row-major storage without materializing the transpose. Used for covariance,
 * kernel methods, PCA, and normal equations. Returns an invalid matrix for
 * invalid input or allocation failure.
 *
 * @param X m x n data matrix.
 * @return n x n Gram matrix, or invalid on failure.
 */
static inline FMat fmat_gram(const FMat* X) {
    FMat out = {0, 0, NULL};
    if (!fmat_valid(X)) return out;
    return fmat_mul_ta(X, X);
}

/**
 * @brief Sample covariance matrix of @p X (rows = samples, cols = features).
 *
 * For m >= 2 rows, makes a centered copy of @p X by subtracting each column's
 * mean (computed in double precision) from every sample, forms the Gram
 * matrix @c Xc^T*Xc, and divides all entries by @c m-1 (Bessel-corrected
 * unbiased sample covariance). The result is an n x n symmetric matrix whose
 * diagonal holds feature variances and off-diagonals hold covariances. Returns
 * an invalid matrix if fewer than 2 samples, invalid input, or allocation
 * failure.
 *
 * @param X samples x features matrix.
 * @return n x n sample covariance matrix, or invalid on failure.
 */
static inline FMat fmat_covariance(const FMat* X) {
    FMat out = {0, 0, NULL};
    if (!fmat_valid(X) || X->rows < 2) return out;
    FMat centered = fmat_copy(X);
    if (!centered.data) return out;
    for (size_t c = 0; c < centered.cols; c++) {
        double sum = 0.0;
        for (size_t r = 0; r < centered.rows; r++) sum += centered.data[(r * centered.cols) + c];
        const float mean = (float)(sum / (double)centered.rows);
        for (size_t r = 0; r < centered.rows; r++) centered.data[(r * centered.cols) + c] -= mean;
    }
    out = fmat_gram(&centered);
    fmat_destroy(&centered);
    if (out.data) {
        const float inv = 1.0f / (float)(X->rows - 1);
        for (size_t i = 0; i < out.rows * out.cols; i++) out.data[i] *= inv;
    }
    return out;
}

/**
 * @brief Outer product @f$ a b^T @f$ of two column vectors.
 *
 * Requires @p a and @p b to each be column matrices (cols == 1), with
 * @p a->rows = m and @p b->rows = n. The result is m x n with element
 * @c (i,j) = a[i]*b[j], computed by a simple double loop. Used for rank-1
 * updates, covariance contributions from single samples, and building dense
 * matrices from basis vectors. Returns an invalid matrix on shape mismatch,
 * invalid input, or allocation failure.
 *
 * @param a m x 1 column vector.
 * @param b n x 1 column vector.
 * @return m x n outer-product matrix, or invalid on failure.
 */
static inline FMat fmat_outer(const FMat* a, const FMat* b) {
    FMat out = {0, 0, NULL};
    if (!fmat_valid(a) || !fmat_valid(b) || a->cols != 1 || b->cols != 1) return out;
    out = fmat_create(a->rows, b->rows);
    if (!out.data) return out;
    for (size_t i = 0; i < a->rows; i++) {
        for (size_t j = 0; j < b->rows; j++) {
            fmat_set(&out, i, j, a->data[i] * b->data[j]);
        }
    }
    return out;
}

/* ==================================================
   Extended ML Primitives: activations, losses, optimizers
   ================================================== */

/**
 * @brief Leaky ReLU scalar activation with slope 0.01 for negative inputs.
 *
 * Returns @p x for @c x>0 and @c 0.01*x otherwise, giving a small non-zero
 * gradient for dead units. This is the single-argument variant suitable for
 * fmat_apply(); use fmat_leaky_relu() when a custom slope is needed.
 *
 * @param x Pre-activation value.
 * @return Activated value.
 */
static inline float fml_leaky_relu_f(float x) { return x > 0.0f ? x : 0.01f * x; }

/**
 * @brief GELU scalar activation using the tanh approximation.
 *
 * Evaluates @f$ 0.5x(1+\tanh(\sqrt{2/\pi}(x+0.044715x^3))) @f$, the standard
 * approximation used in transformer implementations. Unlike exact GELU
 * (which uses erf), this needs only tanh/exponential instructions, making it
 * portable and fast while matching exact GELU closely. Used as the scalar
 * kernel in fmat_gelu().
 *
 * @param x Pre-activation value.
 * @return GELU-activated value.
 */
static inline float fml_gelu_f(float x) {
    const float c = 0.7978845608028654f;  // sqrt(2/pi)
    const float u = c * (x + (0.044715f * x * x * x));
    return 0.5f * x * (1.0f + tanhf(u));
}

/**
 * @brief Exact derivative of the tanh-approximated GELU in fml_gelu_f().
 *
 * Differentiates @c 0.5*x*(1+tanh(u)) with
 * @c u = c*(x + k*x^3), giving
 * @f$ 0.5(1+\tanh u) + 0.5x(1-\tanh^2 u)\,c(1+3kx^2) @f$.
 * Kept symbolically consistent with fml_gelu_f() so gradients match the
 * forward approximation used during training.
 *
 * @param x Pre-activation value at which to evaluate the derivative.
 * @return dGELU/dx.
 */
static inline float fml_gelu_grad_f(float x) {
    const float c = 0.7978845608028654f;
    const float k = 0.044715f;
    const float u = c * (x + (k * x * x * x));
    const float th = tanhf(u);
    const float du = c * (1.0f + (3.0f * k * x * x));
    return (0.5f * (1.0f + th)) + (0.5f * x * (1.0f - (th * th)) * du);
}

/**
 * @brief Swish / SiLU scalar activation: @f$ x\cdot\sigma(x) @f$.
 *
 * Computes @c x * sigmoid(x) using fml_sigmoid_f(). Smooth and non-monotonic
 * near negative values, popular in modern network architectures.
 *
 * @param x Pre-activation value.
 * @return Swish-activated value.
 */
static inline float fml_swish_f(float x) { return x * fml_sigmoid_f(x); }

/**
 * @brief Derivative of Swish/SiLU with respect to @p x.
 *
 * Differentiates @c x*s where @c s=sigmoid(x):
 * @f$ \mathrm{swish}'(x) = s + x s (1-s) @f$. Uses the same scalar sigmoid
 * helper as fml_swish_f(), ensuring forward/backward consistency.
 *
 * @param x Pre-activation value.
 * @return dSwish/dx.
 */
static inline float fml_swish_grad_f(float x) {
    const float s = fml_sigmoid_f(x);
    return s + (x * s * (1.0f - s));
}

/**
 * @brief Numerically stable softplus activation @f$ \ln(1+e^x) @f$.
 *
 * Uses the identity @c softplus(x) = max(x,0) + log1p(exp(-|x|) to avoid
 * overflow for large positive @p x and underflow precision loss for large
 * negative values. The result is always finite for finite @p x.
 *
 * @param x Pre-activation value.
 * @return Softplus value >= 0.
 */
static inline float fml_softplus_f(float x) {
    const float ax = fabsf(x);
    return fmaxf(x, 0.0f) + log1pf(expf(-ax));
}

/**
 * @brief Derivative of softplus: logistic sigmoid @f$ \sigma(x) @f$.
 *
 * @param x Pre-activation value.
 * @return dSoftplus/dx = sigmoid(x).
 */
static inline float fml_softplus_grad_f(float x) { return fml_sigmoid_f(x); }

/**
 * @brief Derivative of ReLU at pre-activation @p x.
 *
 * Returns 1 for strictly positive input, 0 otherwise (subgradient chosen as
 * zero at x=0, matching common deep-learning convention).
 *
 * @param x Pre-activation value.
 * @return 1.0f or 0.0f.
 */
static inline float fml_relu_grad_f(float x) { return x > 0.0f ? 1.0f : 0.0f; }

/**
 * @brief Derivative of logistic sigmoid at pre-activation @p x.
 *
 * Evaluates @c s*(1-s) with @c s=sigmoid(x), avoiding cancellation for large
 * magnitudes. Used in backpropagation and numerical gradient checks.
 *
 * @param x Pre-activation value.
 * @return sigmoid'(x) in [0, 0.25].
 */
static inline float fml_sigmoid_grad_f(float x) {
    const float s = fml_sigmoid_f(x);
    return s * (1.0f - s);
}

/**
 * @brief Derivative of tanh at pre-activation @p x.
 *
 * Evaluates @c 1 - tanh(x)^2, the standard tanh derivative used in RNN and
 * MLP backpropagation.
 *
 * @param x Pre-activation value.
 * @return tanh'(x) in (0, 1].
 */
static inline float fml_tanh_grad_f(float x) {
    const float t = tanhf(x);
    return 1.0f - (t * t);
}

/**
 * @brief Leaky ReLU applied element-wise, out-of-place.
 *
 * Allocates a same-shaped matrix and evaluates @c x>0 ? x : alpha*x for every
 * element. Unlike fmat_apply() this accepts a runtime slope @p alpha (for
 * example 0.1 or 0.2 for PReLU-like behavior). Returns invalid matrix on
 * invalid input/allocation failure.
 *
 * @param m     Input matrix of pre-activations.
 * @param alpha Slope applied to negative values.
 * @return New activated matrix.
 */
static inline FMat fmat_leaky_relu(const FMat* m, float alpha) {
    FMat r = {0, 0, NULL};
    if (!fmat_valid(m)) return r;
    r = fmat_create(m->rows, m->cols);
    if (!r.data) return r;
    for (size_t i = 0; i < r.rows * r.cols; i++) {
        const float x = m->data[i];
        r.data[i] = x > 0.0f ? x : alpha * x;
    }
    return r;
}

/**
 * @brief Leaky ReLU applied element-wise in place.
 *
 * Only negative entries are modified (multiplied by @p alpha), avoiding a
 * redundant multiplication for positive values. Fails without modifying the
 * matrix if @p m is invalid.
 *
 * @param m     Matrix modified in place.
 * @param alpha Slope applied to negative values.
 * @return true on success; false if invalid input.
 */
static inline bool fmat_leaky_relu_ip(FMat* m, float alpha) {
    if (!fmat_valid(m)) return false;
    for (size_t i = 0; i < m->rows * m->cols; i++) {
        if (m->data[i] < 0.0f) m->data[i] *= alpha;
    }
    return true;
}

/**
 * @brief Exponential Linear Unit (ELU) activation, out-of-place.
 *
 * Computes @c x for @c x>0 and @c alpha*(exp(x)-1) for @c x<=0. The smooth
 * saturation for negative inputs gives mean-zero-ish activations and avoids
 * the hard dead-unit boundary of ReLU. Returns invalid on invalid input or
 * allocation failure.
 *
 * @param m     Input matrix of pre-activations.
 * @param alpha Scale of the negative saturation (often 1.0).
 * @return New ELU-activated matrix.
 */
static inline FMat fmat_elu(const FMat* m, float alpha) {
    FMat r = {0, 0, NULL};
    if (!fmat_valid(m)) return r;
    r = fmat_create(m->rows, m->cols);
    if (!r.data) return r;
    for (size_t i = 0; i < r.rows * r.cols; i++) {
        const float x = m->data[i];
        r.data[i] = x > 0.0f ? x : alpha * (expf(x) - 1.0f);
    }
    return r;
}

/**
 * @brief ELU activation applied in place.
 *
 * Negates and exponentiates only negative entries via
 * @c alpha*(exp(x)-1); positive entries are unchanged.
 *
 * @param m     Matrix modified in place.
 * @param alpha Scale of the negative saturation.
 * @return true on success; false if invalid input.
 */
static inline bool fmat_elu_ip(FMat* m, float alpha) {
    if (!fmat_valid(m)) return false;
    for (size_t i = 0; i < m->rows * m->cols; i++) {
        if (m->data[i] < 0.0f) m->data[i] = alpha * (expf(m->data[i]) - 1.0f);
    }
    return true;
}

/**
 * @brief GELU applied element-wise, out-of-place.
 *
 * Delegates to fmat_apply() with fml_gelu_f(), which evaluates the tanh
 * approximation for each element. Returns invalid on invalid input/alloc fail.
 *
 * @param m Input matrix.
 * @return New GELU-activated matrix.
 */
static inline FMat fmat_gelu(const FMat* m) { return fmat_apply(m, fml_gelu_f); }

/**
 * @brief GELU applied element-wise in place.
 *
 * @param m Matrix modified in place.
 * @return true on success; false if invalid input.
 */
static inline bool fmat_gelu_ip(FMat* m) {
    if (!fmat_valid(m)) return false;
    for (size_t i = 0; i < m->rows * m->cols; i++) m->data[i] = fml_gelu_f(m->data[i]);
    return true;
}

/**
 * @brief Swish/SiLU applied element-wise, out-of-place.
 *
 * Uses fmat_apply() with fml_swish_f() (@c x*sigmoid(x)). Returns invalid on
 * invalid input/allocation failure.
 *
 * @param m Input matrix.
 * @return New Swish-activated matrix.
 */
static inline FMat fmat_swish(const FMat* m) { return fmat_apply(m, fml_swish_f); }

/**
 * @brief Swish/SiLU applied element-wise in place.
 *
 * @param m Matrix modified in place.
 * @return true on success; false if invalid input.
 */
static inline bool fmat_swish_ip(FMat* m) {
    if (!fmat_valid(m)) return false;
    for (size_t i = 0; i < m->rows * m->cols; i++) m->data[i] = fml_swish_f(m->data[i]);
    return true;
}

/**
 * @brief Softplus applied element-wise, out-of-place.
 *
 * Uses fmat_apply() with fml_softplus_f(), which is stable for large positive
 * and negative inputs. Returns invalid on invalid input/allocation failure.
 *
 * @param m Input matrix.
 * @return New softplus-activated matrix.
 */
static inline FMat fmat_softplus(const FMat* m) { return fmat_apply(m, fml_softplus_f); }

/**
 * @brief Softplus applied element-wise in place.
 *
 * @param m Matrix modified in place.
 * @return true on success; false if invalid input.
 */
static inline bool fmat_softplus_ip(FMat* m) {
    if (!fmat_valid(m)) return false;
    for (size_t i = 0; i < m->rows * m->cols; i++) m->data[i] = fml_softplus_f(m->data[i]);
    return true;
}

/**
 * @brief Numerically stable row-wise log-softmax (out-of-place).
 *
 * Treats each row as a vector of logits and computes
 * @f$ \log\mathrm{softmax}(z)_i = z_i - m - \log\sum_j e^{z_j-m} @f$ where
 * @c m is the row maximum. Subtracting @c m before exponentiation prevents
 * overflow, and the final subtraction avoids taking logs of tiny probabilities.
 * Implemented with double-precision accumulation for the exponential sum.
 * Unlike softmax, log-softmax avoids underflow to zero and is the preferred
 * input to log-likelihood losses. Returns invalid on invalid input/alloc fail.
 *
 * @param m samples x classes logits matrix.
 * @return New matrix of row-wise log-probabilities.
 */
static inline FMat fmat_log_softmax_rows(const FMat* m) {
    FMat r = {0, 0, NULL};
    if (!fmat_valid(m)) return r;
    r = fmat_create(m->rows, m->cols);
    if (!r.data) return r;
    for (size_t row = 0; row < m->rows; row++) {
        const float* src = m->data + (row * m->cols);
        float* dst = r.data + (row * m->cols);
        float max_val = src[0];
        for (size_t c = 1; c < m->cols; c++) {
            if (src[c] > max_val) max_val = src[c];
        }
        double sum = 0.0;
        for (size_t c = 0; c < m->cols; c++) sum += exp((double)src[c] - (double)max_val);
        const float log_sum = max_val + logf((float)sum);
        for (size_t c = 0; c < m->cols; c++) dst[c] = src[c] - log_sum;
    }
    return r;
}

/**
 * @brief Numerically stable row-wise softmax applied in place.
 *
 * For each row, subtracts the row maximum, exponentiates, sums, and divides
 * by the sum so every row becomes a probability distribution. If the
 * exponential sum underflows to 0 (only possible with non-finite inputs), the
 * row is left as zeros rather than dividing by zero. Returns false on invalid
 * matrix input.
 *
 * @param m Matrix whose rows are converted to probabilities in place.
 * @return true on success; false if invalid input.
 */
static inline bool fmat_softmax_rows_ip(FMat* m) {
    if (!fmat_valid(m)) return false;
    for (size_t row = 0; row < m->rows; row++) {
        float* dst = m->data + (row * m->cols);
        float max_val = dst[0];
        for (size_t c = 1; c < m->cols; c++) {
            if (dst[c] > max_val) max_val = dst[c];
        }
        float sum = 0.0f;
        for (size_t c = 0; c < m->cols; c++) {
            dst[c] = expf(dst[c] - max_val);
            sum += dst[c];
        }
        const float inv = (sum > 0.0f) ? 1.0f / sum : 0.0f;
        for (size_t c = 0; c < m->cols; c++) dst[c] *= inv;
    }
    return true;
}

/**
 * @brief Mean absolute error (L1 loss) over all elements.
 *
 * Computes @f$ \frac{1}{N}\sum |a_i-b_i| @f$ with double accumulation for
 * accuracy. Robust to outliers compared to MSE; used for regression and
 * reconstruction evaluation. Returns -1.0f if inputs are invalid or shapes
 * differ (note: a valid non-negative loss can never be -1).
 *
 * @param a First matrix (predictions).
 * @param b Second matrix (targets, same shape).
 * @return Mean absolute error >= 0, or -1.0f on bad input.
 */
static inline float fmat_mae(const FMat* a, const FMat* b) {
    if (!fmat_valid(a) || !fmat_valid(b) || a->rows != b->rows || a->cols != b->cols) return -1.0f;
    double sum = 0.0;
    for (size_t i = 0; i < a->rows * a->cols; i++)
        sum += fabs((double)a->data[i] - (double)b->data[i]);
    return (float)(sum / (double)(a->rows * a->cols));
}

/**
 * @brief Mean Huber loss with quadratic-to-linear transition at @p delta.
 *
 * For each error magnitude @c d=|a_i-b_i| computes the Huber penalty:
 * @c 0.5*d^2 when @c d<=delta, and @c delta*(d-0.5*delta) otherwise. This
 * combines MSE's smooth gradient near zero with MAE's outlier robustness for
 * large residuals. @p delta must be positive. Returns -1.0f on invalid
 * input, shape mismatch, or non-positive delta.
 *
 * @param a     Predictions matrix.
 * @param b     Targets matrix (same shape).
 * @param delta Positive transition threshold.
 * @return Mean Huber loss >= 0, or -1.0f on bad input.
 */
static inline float fmat_huber(const FMat* a, const FMat* b, float delta) {
    if (!fmat_valid(a) || !fmat_valid(b) || a->rows != b->rows || a->cols != b->cols ||
        delta <= 0.0f) {
        return -1.0f;
    }
    double sum = 0.0;
    for (size_t i = 0; i < a->rows * a->cols; i++) {
        const float d = fabsf(a->data[i] - b->data[i]);
        sum += (d <= delta) ? 0.5 * d * d : delta * (d - (0.5 * delta));
    }
    return (float)(sum / (double)(a->rows * a->cols));
}

/**
 * @brief Mean binary cross-entropy between probabilities and labels.
 *
 * Evaluates @f$ -\frac{1}{N}\sum [y\ln p + (1-y)\ln(1-p)] @f$ over all
 * elements with double precision logarithms. Probabilities are clamped to
 * [1e-12, 1-1e-12] before taking logs so exact 0/1 predictions yield a large
 * finite loss instead of NaN/Inf. Labels are expected in [0,1] (soft labels
 * are supported). Returns -1.0f on invalid input or shape mismatch.
 *
 * @param probs  Predicted probabilities in [0,1].
 * @param labels Ground-truth targets in [0,1] (same shape).
 * @return Mean binary cross-entropy >= 0, or -1.0f on bad input.
 */
static inline float fmat_binary_cross_entropy(const FMat* probs, const FMat* labels) {
    if (!fmat_valid(probs) || !fmat_valid(labels) || probs->rows != labels->rows ||
        probs->cols != labels->cols) {
        return -1.0f;
    }
    const float eps = 1e-12f;
    double sum = 0.0;
    const size_t n = probs->rows * probs->cols;
    for (size_t i = 0; i < n; i++) {
        float p = probs->data[i];
        if (p < eps) p = eps;
        if (p > 1.0f - eps) p = 1.0f - eps;
        const float y = labels->data[i];
        sum -= ((double)y * log((double)p)) + ((double)(1.0f - y) * log((double)(1.0f - p)));
    }
    return (float)(sum / (double)n);
}

/**
 * @brief Mean softmax cross-entropy computed directly from logits.
 *
 * Avoids materializing the softmax probabilities: for each sample row it
 * finds the row maximum @c m, accumulates @c sum_exp = sum exp(z_j-m) in
 * double precision, forms @c log_denom = m + log(sum_exp), and subtracts
 * @c onehot* (z_j - log_denom) from the running loss. This log-sum-exp trick
 * is numerically stable for arbitrarily large logits and algebraically equal
 * to @c fmat_cross_entropy(fmat_softmax_rows(logits), onehot). The result is
 * averaged over rows (batch mean). Returns -1.0f for invalid input or shape
 * mismatch.
 *
 * @param logits samples x classes unnormalized scores.
 * @param onehot samples x classes one-hot/soft targets.
 * @return Mean cross-entropy loss >= 0, or -1.0f on bad input.
 */
static inline float fmat_cross_entropy_logits(const FMat* logits, const FMat* onehot) {
    if (!fmat_valid(logits) || !fmat_valid(onehot) || logits->rows != onehot->rows ||
        logits->cols != onehot->cols) {
        return -1.0f;
    }
    double total = 0.0;
    for (size_t r = 0; r < logits->rows; r++) {
        const float* row = logits->data + (r * logits->cols);
        float max_val = row[0];
        for (size_t c = 1; c < logits->cols; c++) {
            if (row[c] > max_val) max_val = row[c];
        }
        double sum_exp = 0.0;
        for (size_t c = 0; c < logits->cols; c++) sum_exp += exp((double)row[c] - (double)max_val);
        const float log_denom = max_val + logf((float)sum_exp);
        for (size_t c = 0; c < logits->cols; c++) {
            total -=
                (double)onehot->data[(r * onehot->cols) + c] * ((double)row[c] - (double)log_denom);
        }
    }
    return (float)(total / (double)logits->rows);
}

/**
 * @brief Gradient of mean softmax cross-entropy with respect to logits.
 *
 * Uses the classic softmax+CE derivative shortcut
 * @f$ \partial L/\partial z = (\mathrm{softmax}(z)-\mathrm{onehot})/N @f$,
 * where N is the number of sample rows. The implementation materializes
 * softmax probabilities with fmat_softmax_rows(), subtracts the target matrix,
 * frees the intermediate, then scales by @c 1/N. This is the exact gradient
 * of fmat_cross_entropy_logits() for the same shapes and goes directly into
 * dense-layer backpropagation. @p out is reset to empty on failure.
 *
 * @param logits samples x classes unnormalized scores.
 * @param onehot samples x classes targets (same shape).
 * @param out    Non-null output receiving samples x classes logit gradients.
 * @return true on success; false on invalid input/shape mismatch/alloc fail.
 */
static inline bool fmat_cross_entropy_logits_grad(const FMat* logits, const FMat* onehot,
                                                  FMat* out) {
    if (out) *out = (FMat){0, 0, NULL};
    if (!fmat_valid(logits) || !fmat_valid(onehot) || logits->rows != onehot->rows ||
        logits->cols != onehot->cols || !out) {
        return false;
    }
    FMat probs = fmat_softmax_rows(logits);
    if (!fmat_valid(&probs)) return false;
    FMat diff = fmat_sub(&probs, onehot);
    fmat_destroy(&probs);
    if (!fmat_valid(&diff)) return false;
    fmat_scale_ip(&diff, 1.0f / (float)logits->rows);
    *out = diff;
    return true;
}

/**
 * @brief Mean sparse softmax cross-entropy from logits and integer labels.
 *
 * Equivalent to fmat_cross_entropy_logits() with one-hot targets, but reads
 * the target class index directly from @p labels[r] instead of allocating a
 * one-hot matrix. For each row it computes the log-sum-exp normalization
 * stably (max subtraction, double accumulation) and adds
 * @c log_denom - logits[r][label] to the loss. Average loss over rows is
 * returned. Any out-of-range class index yields -1.0f.
 *
 * @param logits samples x classes logits matrix.
 * @param labels Array of `logits->rows` class indices in [0, classes).
 * @return Mean sparse cross-entropy loss, or -1.0f on invalid input.
 */
static inline float fmat_cross_entropy_sparse(const FMat* logits, const size_t* labels) {
    if (!fmat_valid(logits) || !labels) return -1.0f;
    double total = 0.0;
    for (size_t r = 0; r < logits->rows; r++) {
        if (labels[r] >= logits->cols) return -1.0f;
        const float* row = logits->data + (r * logits->cols);
        float max_val = row[0];
        for (size_t c = 1; c < logits->cols; c++) {
            if (row[c] > max_val) max_val = row[c];
        }
        double sum_exp = 0.0;
        for (size_t c = 0; c < logits->cols; c++) sum_exp += exp((double)row[c] - (double)max_val);
        const float log_denom = max_val + logf((float)sum_exp);
        total -= (double)row[labels[r]] - (double)log_denom;
    }
    return (float)(total / (double)logits->rows);
}

/**
 * @brief One in-place SGD update with optional L2 weight decay.
 *
 * Applies @c param -= lr * (grad + weight_decay * param) to every element.
 * The weight decay term shrinks weights toward zero before the learning-rate
 * scale (coupled L2 regularization); pass @c weight_decay=0 for plain SGD.
 * Gradients and parameters must have identical shapes; on failure neither is
 * modified and false returned.
 *
 * @param param        Parameter matrix updated in place.
 * @param grad         Gradient matrix (same shape).
 * @param lr           Learning rate (non-negative).
 * @param weight_decay L2 regularization coefficient (0 disables).
 * @return true on success; false on shape mismatch/invalid input.
 */
static inline bool fmat_sgd_step(FMat* param, const FMat* grad, float lr, float weight_decay) {
    if (!fmat_valid(param) || !fmat_valid(grad) || param->rows != grad->rows ||
        param->cols != grad->cols) {
        return false;
    }
    for (size_t i = 0; i < param->rows * param->cols; i++) {
        param->data[i] -= lr * (grad->data[i] + (weight_decay * param->data[i]));
    }
    return true;
}

/**
 * @brief Clips a gradient matrix by global L2 (Frobenius) norm in place.
 *
 * Computes the pre-clip Frobenius norm @c n = sqrt(sum(g^2)). If @p max_norm
 * is positive and @c n > max_norm, multiplies every gradient element by
 * @c max_norm/n so the whole matrix norm equals @p max_norm; this preserves
 * gradient direction (unlike element-wise clamping) and prevents exploding
 * updates. Non-positive @p max_norm disables clipping. Returns the original
 * norm so callers can log or detect clipping; returns -1.0f on invalid input.
 *
 * @param grad     Gradient matrix clipped in place.
 * @param max_norm Maximum allowed global norm (<=0 disables clipping).
 * @return Pre-clip Frobenius norm, or -1.0f if invalid.
 */
static inline float fmat_clip_grad_norm(FMat* grad, float max_norm) {
    if (!fmat_valid(grad)) return -1.0f;
    const float norm = fmat_norm_frobenius(grad);
    if (max_norm > 0.0f && norm > max_norm && norm > 0.0f) {
        const float scale = max_norm / norm;
        for (size_t i = 0; i < grad->rows * grad->cols; i++) grad->data[i] *= scale;
    }
    return norm;
}

/**
 * @struct FMatAdam
 * @brief Per-parameter Adam optimizer state (moment buffers + hyperparams).
 *
 * Keeps running estimates of the first moment @c m (momentum) and second
 * moment @c v (uncentered variance) with the same shape as its parameter
 * matrix. Each parameter tensor gets its own FMatAdam so updates are
 * decoupled and self-contained. Initialize with fmat_adam_init() and release
 * buffers with fmat_adam_destroy(); default hyperparameters (beta1=0.9,
 * beta2=0.999, eps=1e-8) are set by init and may be tuned before stepping.
 */
typedef struct {
    FMat m;      /**< First moment estimate. */
    FMat v;      /**< Second moment estimate. */
    float beta1; /**< Exponential decay for m (typically 0.9). */
    float beta2; /**< Exponential decay for v (typically 0.999). */
    float eps;   /**< Numerical stability epsilon (typically 1e-8). */
    uint64_t t;  /**< Step counter for bias correction. */
} FMatAdam;

/**
 * @brief Initializes Adam state for a parameter tensor of shape rows x cols.
 *
 * Allocates zero-initialized first/second moment matrices of the same shape
 * via fmat_create() and sets standard Adam defaults: @c beta1=0.9,
 * @c beta2=0.999, @c eps=1e-8, @c t=0. If either allocation fails, both are
 * destroyed and false is returned. The caller must ensure the shape matches
 * the parameter matrix passed to fmat_adam_step().
 *
 * @param opt  Optimizer state to initialize.
 * @param rows Parameter row count.
 * @param cols Parameter column count.
 * @return true on success; false on NULL/zero shape/allocation failure.
 */
static inline bool fmat_adam_init(FMatAdam* opt, size_t rows, size_t cols) {
    if (!opt) return false;
    opt->m = fmat_create(rows, cols);
    opt->v = fmat_create(rows, cols);
    opt->beta1 = 0.9f;
    opt->beta2 = 0.999f;
    opt->eps = 1e-8f;
    opt->t = 0;
    if (!fmat_valid(&opt->m) || !fmat_valid(&opt->v)) {
        fmat_destroy(&opt->m);
        fmat_destroy(&opt->v);
        return false;
    }
    return true;
}

/**
 * @brief Releases Adam moment buffers.
 *
 * Destroys @c m and @c v via fmat_destroy(), leaving zeroed struct fields.
 * Safe on NULL or already-destroyed state. Note hyperparameters remain
 * untouched.
 *
 * @param opt Optimizer state to destroy (may be NULL).
 */
static inline void fmat_adam_destroy(FMatAdam* opt) {
    if (!opt) return;
    fmat_destroy(&opt->m);
    fmat_destroy(&opt->v);
}

/**
 * @brief Performs one Adam optimizer update on @p param using @p grad.
 *
 * Equates each element independently with standard Adam:
 * 1. Increment step counter @c t.
 * 2. Update biased first moment @c m = b1*m + (1-b1)*g.
 * 3. Update biased second moment @c v = b2*v + (1-b2)*g^2.
 * 4. Compute bias corrections @c bc1 = 1-b1^t, @c bc2 = 1-b2^t.
 * 5. Form @c m_hat=m/bc1, @c v_hat=v/bc2, then update
 *    @c param -= lr * m_hat / (sqrt(v_hat)+eps).
 *
 * Moment buffers are stored in double-checked-validated FMat fields of the
 * same shape as @p param; shape mismatches return false without incrementing
 * @c t or modifying anything. The denominator eps keeps early steps finite.
 *
 * @param opt   Adam state initialized with matching rows/cols.
 * @param param Parameter matrix updated in place.
 * @param grad  Gradient matrix matching @p param.
 * @param lr    Learning rate for this step.
 * @return true on success; false on invalid state/shape mismatch.
 */
static inline bool fmat_adam_step(FMatAdam* opt, FMat* param, const FMat* grad, float lr) {
    if (!opt || !fmat_valid(param) || !fmat_valid(grad) || !fmat_valid(&opt->m) ||
        !fmat_valid(&opt->v)) {
        return false;
    }
    if (param->rows != grad->rows || param->cols != grad->cols || opt->m.rows != param->rows ||
        opt->m.cols != param->cols) {
        return false;
    }
    opt->t++;
    const float bc1 = 1.0f - powf(opt->beta1, (float)opt->t);
    const float bc2 = 1.0f - powf(opt->beta2, (float)opt->t);
    const float b1 = opt->beta1;
    const float b2 = opt->beta2;
    const float eps = opt->eps;
    const size_t n = param->rows * param->cols;
    for (size_t i = 0; i < n; i++) {
        const float g = grad->data[i];
        const float m = (b1 * opt->m.data[i]) + ((1.0f - b1) * g);
        const float v = (b2 * opt->v.data[i]) + ((1.0f - b2) * g * g);
        opt->m.data[i] = m;
        opt->v.data[i] = v;
        const float m_hat = m / bc1;
        const float v_hat = v / bc2;
        param->data[i] -= lr * m_hat / (sqrtf(v_hat) + eps);
    }
    return true;
}

/* ==================================================
   Convolution / Pooling Primitives (NHWC flattened as rows)
   ================================================== */

/**
 * @brief Computes output spatial dimension for convolution/pooling.
 *
 * Uses the standard valid-window formula
 * @f$ \mathrm{out} = \lfloor(\mathrm{in}+2p-k)/s\rfloor+1 @f$ for input size
 * @p in, kernel size @p kernel, stride @p stride, and symmetric zero padding
 * @p padding. Returns 0 if stride or kernel is zero, or if padding is too
 * small for the kernel to fit. Used by im2col/conv/maxpool to keep all shape
 * calculations consistent.
 *
 * @param in      Input spatial dimension.
 * @param kernel  Kernel/window spatial size.
 * @param stride  Step size (> 0).
 * @param padding Zero padding per side.
 * @return Output spatial dimension (> 0), or 0 if invalid.
 */
static inline size_t fmat_conv_out_dim(size_t in, size_t kernel, size_t stride, size_t padding) {
    if (stride == 0 || kernel == 0 || in + (2 * padding) < kernel) return 0;
    return ((in + (2 * padding) - kernel) / stride) + 1;
}

/**
 * @brief Converts an NHWC-flattened activation batch into convolution patches.
 *
 * Input layout: @p x has shape @c (N*H*W) x C, where row
 * @c (n*H + y)*W + x contains the C channels of pixel (y,x) of image n. This
 * is a flattened NHWC tensor compatible with FMat's row-major storage.
 *
 * For every output position @c (n,oy,ox) the function materializes one row
 * containing all C*kh*kw receptive-field values in channel-major kernel order:
 * column @c (c*kh + ky)*kw + kx. Input coordinates are computed in signed
 * 64-bit arithmetic as @c iy=oy*stride+ky-padding and
 * @c ix=ox*stride+kx-padding; out-of-range coordinates remain zero (the
 * output was zero-initialized by fmat_create()), implementing zero padding
 * without a separate padded copy.
 *
 * Multiplying this matrix by a @c (C*kh*kw) x Cout kernel via fmat_mul() is
 * a full 2D convolution; fmat_col2im() is its exact linear adjoint for
 * backpropagation of input gradients.
 *
 * @param x       Input batch matrix (N*H*W) x C.
 * @param H       Input spatial height.
 * @param W       Input spatial width.
 * @param kh      Kernel height (> 0).
 * @param kw      Kernel width (> 0).
 * @param stride  Spatial stride (> 0).
 * @param padding Zero padding on all four sides.
 * @return (N*Hout*Wout) x (C*kh*kw) matrix, or invalid on bad input/alloc fail.
 */
static inline FMat fmat_im2col(const FMat* x, size_t H, size_t W, size_t kh, size_t kw,
                               size_t stride, size_t padding) {
    FMat out = {0, 0, NULL};
    if (!fmat_valid(x) || H == 0 || W == 0 || kh == 0 || kw == 0 || stride == 0) return out;
    const size_t hw = H * W;
    if (x->rows % hw != 0) return out;
    const size_t hout = fmat_conv_out_dim(H, kh, stride, padding);
    const size_t wout = fmat_conv_out_dim(W, kw, stride, padding);
    if (hout == 0 || wout == 0) return out;
    const size_t N = x->rows / hw;
    const size_t C = x->cols;
    out = fmat_create(N * hout * wout, C * kh * kw);
    if (!out.data) return out;
    for (size_t n = 0; n < N; n++) {
        for (size_t oy = 0; oy < hout; oy++) {
            for (size_t ox = 0; ox < wout; ox++) {
                const size_t out_row = (((n * hout) + oy) * wout) + ox;
                for (size_t c = 0; c < C; c++) {
                    for (size_t ky = 0; ky < kh; ky++) {
                        const long long iy = ((long long)oy * (long long)stride) + (long long)ky -
                                             (long long)padding;
                        if (iy < 0 || iy >= (long long)H) continue;
                        for (size_t kx = 0; kx < kw; kx++) {
                            const long long ix = ((long long)ox * (long long)stride) +
                                                 (long long)kx - (long long)padding;
                            if (ix < 0 || ix >= (long long)W) continue;
                            const size_t in_row = (((n * H) + (size_t)iy) * W) + (size_t)ix;
                            const size_t out_col = (((c * kh) + ky) * kw) + kx;
                            fmat_set(&out, out_row, out_col, fmat_get(x, in_row, c));
                        }
                    }
                }
            }
        }
    }
    return out;
}

/**
 * @brief Adjoint of fmat_im2col(): scatters columns back into an NHWC image.
 *
 * @p cols has shape @c (N*Hout*Wout) x (C*kh*kw), where @c Hout/Wout are
 * derived from @p H,@p W,@p kh,@p kw,@p stride,@p padding and N is inferred
 * from @c cols->rows / (Hout*Wout). Each column value is added into the input
 * pixel it came from; because overlapping convolution windows read the same
 * input pixel multiple times, contributions are accumulated (@c +=) rather
 * than overwritten. This is precisely the transpose of im2col, satisfying
 * @f$ \langle \mathrm{im2col}(X),W\rangle = \langle X,\mathrm{col2im}(W)\rangle @f$,
 * which makes it the input-gradient path of conv2d backpropagation. Padded
 * positions outside the image are discarded.
 *
 * @param cols    Column matrix (N*Hout*Wout) x (C*kh*kw).
 * @param H       Original input height.
 * @param W       Original input width.
 * @param C       Original channel count.
 * @param kh      Kernel height.
 * @param kw      Kernel width.
 * @param stride  Convolution stride.
 * @param padding Zero padding used by the forward conv.
 * @return (N*H*W) x C input-gradient matrix, or invalid on bad input/alloc.
 */
static inline FMat fmat_col2im(const FMat* cols, size_t H, size_t W, size_t C, size_t kh, size_t kw,
                               size_t stride, size_t padding) {
    FMat out = {0, 0, NULL};
    if (!fmat_valid(cols) || H == 0 || W == 0 || C == 0 || kh == 0 || kw == 0 || stride == 0)
        return out;
    if (cols->cols != C * kh * kw) return out;
    const size_t hout = fmat_conv_out_dim(H, kh, stride, padding);
    const size_t wout = fmat_conv_out_dim(W, kw, stride, padding);
    if (hout == 0 || wout == 0) return out;
    const size_t hw_out = hout * wout;
    if (cols->rows % hw_out != 0) return out;
    const size_t N = cols->rows / hw_out;
    out = fmat_create(N * H * W, C);
    if (!out.data) return out;
    for (size_t n = 0; n < N; n++) {
        for (size_t oy = 0; oy < hout; oy++) {
            for (size_t ox = 0; ox < wout; ox++) {
                const size_t col_row = (n * hw_out) + (oy * wout) + ox;
                for (size_t c = 0; c < C; c++) {
                    for (size_t ky = 0; ky < kh; ky++) {
                        const long long iy = ((long long)oy * (long long)stride) + (long long)ky -
                                             (long long)padding;
                        if (iy < 0 || iy >= (long long)H) continue;
                        for (size_t kx = 0; kx < kw; kx++) {
                            const long long ix = ((long long)ox * (long long)stride) +
                                                 (long long)kx - (long long)padding;
                            if (ix < 0 || ix >= (long long)W) continue;
                            const size_t out_row = (((n * H) + (size_t)iy) * W) + (size_t)ix;
                            const size_t col = (((c * kh) + ky) * kw) + kx;
                            fmat_set(&out, out_row, c,
                                     fmat_get(&out, out_row, c) + fmat_get(cols, col_row, col));
                        }
                    }
                }
            }
        }
    }
    return out;
}

/**
 * @brief 2D convolution via im2col followed by a single GEMM.
 *
 * Expands the NHWC input into patches with fmat_im2col() (shape
 * @c (N*Hout*Wout) x (C*kh*kw)), multiplies by @p kernel of shape
 * @c (C*kh*kw) x Cout using fmat_mul(), and frees the temporary column
 * matrix. This converts convolution into efficient cache-friendly matrix
 * multiplication. The output rows are flattened NHWC positions
 * @c (n*Hout+oy)*Wout+ox with Cout channels each; add per-channel bias with
 * fmat_add_row_vector() on a 1 x Cout bias row. Result is invalid on shape
 * mismatch (notably @c kernel->rows != C*kh*kw) or allocation failure.
 *
 * @param x      Input batch (N*H*W) x C.
 * @param kernel Weights (C*kh*kw) x Cout in channel-major kernel order.
 * @param H      Input height.
 * @param W      Input width.
 * @param kh     Kernel height.
 * @param kw     Kernel width.
 * @param stride Spatial stride.
 * @param padding Symmetric zero padding.
 * @return Output (N*Hout*Wout) x Cout, or invalid on failure.
 */
static inline FMat fmat_conv2d(const FMat* x, const FMat* kernel, size_t H, size_t W, size_t kh,
                               size_t kw, size_t stride, size_t padding) {
    FMat out = {0, 0, NULL};
    if (!fmat_valid(x) || !fmat_valid(kernel) || kernel->rows != x->cols * kh * kw) return out;
    FMat cols = fmat_im2col(x, H, W, kh, kw, stride, padding);
    if (!fmat_valid(&cols)) return out;
    out = fmat_mul(&cols, kernel);
    fmat_destroy(&cols);
    return out;
}

/**
 * @brief 2D max-pooling over an NHWC-flattened batch.
 *
 * Input @p x is @c (N*H*W) x C. For each channel independently, slides a
 * @p pool_h x @p pool_w window with strides @p stride_h @p stride_w over
 * every image and writes the maximum value at each window position. Output
 * spatial dimensions are
 * @c Hout=(H-pool_h)/stride_h+1 and @c Wout=(W-pool_w)/stride_w+1 (floor
 * division, no padding); they are also returned through optional @p out_H and
 * @p out_W pointers for feeding to dense/flatten layers or backward passes.
 * The first element initializes each window maximum and the loop compares
 * with strict @c >, so ties always pick the earliest row-major input position,
 * matching fmat_maxpool2d_backward()'s routing convention.
 *
 * @param x        Input (N*H*W) x C.
 * @param H        Input height.
 * @param W        Input width.
 * @param pool_h   Pool window height (> 0).
 * @param pool_w   Pool window width (> 0).
 * @param stride_h Vertical stride (> 0).
 * @param stride_w Horizontal stride (> 0).
 * @param out_H    Optional output: pooled height.
 * @param out_W    Optional output: pooled width.
 * @return Pooled (N*Hout*Wout) x C matrix, or invalid on bad input/alloc.
 */
static inline FMat fmat_maxpool2d(const FMat* x, size_t H, size_t W, size_t pool_h, size_t pool_w,
                                  size_t stride_h, size_t stride_w, size_t* out_H, size_t* out_W) {
    FMat out = {0, 0, NULL};
    if (!fmat_valid(x) || H == 0 || W == 0 || pool_h == 0 || pool_w == 0 || stride_h == 0 ||
        stride_w == 0 || H < pool_h || W < pool_w) {
        return out;
    }
    const size_t hw = H * W;
    if (x->rows % hw != 0) return out;
    const size_t hout = ((H - pool_h) / stride_h) + 1;
    const size_t wout = ((W - pool_w) / stride_w) + 1;
    if (out_H) *out_H = hout;
    if (out_W) *out_W = wout;
    const size_t N = x->rows / hw;
    const size_t C = x->cols;
    out = fmat_create(N * hout * wout, C);
    if (!out.data) return out;
    for (size_t n = 0; n < N; n++) {
        for (size_t oy = 0; oy < hout; oy++) {
            for (size_t ox = 0; ox < wout; ox++) {
                const size_t out_row = (((n * hout) + oy) * wout) + ox;
                for (size_t c = 0; c < C; c++) {
                    float best = -INFINITY;
                    for (size_t py = 0; py < pool_h; py++) {
                        for (size_t px = 0; px < pool_w; px++) {
                            const size_t iy = (oy * stride_h) + py;
                            const size_t ix = (ox * stride_w) + px;
                            const float v = fmat_get(x, (((n * H) + iy) * W) + ix, c);
                            if (v > best) best = v;
                        }
                    }
                    fmat_set(&out, out_row, c, best);
                }
            }
        }
    }
    return out;
}

/**
 * @brief Backpropagates gradients through fmat_maxpool2d().
 *
 * Max-pooling routes gradient only to the winning element of each window.
 * For every output position this function re-scans the same
 * @p pool_h x @p pool_w window over the original input @p x, finds the first
 * maximum using the same strict @c > rule as forward pooling, and adds
 * @c grad_out(n,oy,ox,c) into that input location. Overlapping windows with
 * stride < pool size can route multiple gradients to the same input pixel, so
 * contributions are accumulated with @c +=; all other input positions stay
 * zero. The output has exactly the same shape as @p x and can feed into a
 * preceding conv/ReLU backward pass.
 *
 * @param x        Original maxpool input @c (N*H*W) x C.
 * @param grad_out Gradients matching maxpool output @c (N*Hout*Wout) x C.
 * @param H        Input height.
 * @param W        Input width.
 * @param pool_h   Pool window height.
 * @param pool_w   Pool window width.
 * @param stride_h Vertical stride.
 * @param stride_w Horizontal stride.
 * @return Input-gradient matrix @c (N*H*W) x C, or invalid on shape mismatch/alloc.
 */
static inline FMat fmat_maxpool2d_backward(const FMat* x, const FMat* grad_out, size_t H, size_t W,
                                           size_t pool_h, size_t pool_w, size_t stride_h,
                                           size_t stride_w) {
    FMat out = {0, 0, NULL};
    if (!fmat_valid(x) || !fmat_valid(grad_out) || H == 0 || W == 0 || pool_h == 0 || pool_w == 0 ||
        stride_h == 0 || stride_w == 0 || H < pool_h || W < pool_w) {
        return out;
    }
    const size_t hw = H * W;
    if (x->rows % hw != 0) return out;
    const size_t hout = ((H - pool_h) / stride_h) + 1;
    const size_t wout = ((W - pool_w) / stride_w) + 1;
    const size_t N = x->rows / hw;
    const size_t C = x->cols;
    if (grad_out->rows != N * hout * wout || grad_out->cols != C) return out;
    out = fmat_create(N * hw, C);
    if (!out.data) return out;
    for (size_t n = 0; n < N; n++) {
        for (size_t oy = 0; oy < hout; oy++) {
            for (size_t ox = 0; ox < wout; ox++) {
                const size_t out_row = (((n * hout) + oy) * wout) + ox;
                for (size_t c = 0; c < C; c++) {
                    float best = -INFINITY;
                    size_t best_row = 0;
                    for (size_t py = 0; py < pool_h; py++) {
                        for (size_t px = 0; px < pool_w; px++) {
                            const size_t iy = (oy * stride_h) + py;
                            const size_t ix = (ox * stride_w) + px;
                            const size_t in_row = (((n * H) + iy) * W) + ix;
                            const float v = fmat_get(x, in_row, c);
                            if (v > best) {
                                best = v;
                                best_row = in_row;
                            }
                        }
                    }
                    const float g = fmat_get(grad_out, out_row, c);
                    fmat_set(&out, best_row, c, fmat_get(&out, best_row, c) + g);
                }
            }
        }
    }
    return out;
}

/* ==================================================
   Graphics Geometry Primitives (rays & intersections)
   ================================================== */

/**
 * @struct Ray
 * @brief Ray defined by an origin and a direction vector.
 *
 * The direction is not required to be unit length for general intersection
 * routines (all intersections accept arbitrary positive scaling), but
 * mat4_screen_ray() and vector-style operations return unit directions so
 * distances along the ray correspond to world units. Follows the convention
 * @c P(t) = origin + t*direction with @c t>=0 in front of the origin.
 */
typedef struct {
    Vec3 origin;    /**< Ray start point. */
    Vec3 direction; /**< Ray direction (unit length for screen rays). */
} Ray;

/**
 * @brief Evaluates a point along a ray: @c origin + t*direction.
 *
 * Performs the three scalar multiply-adds component-wise. t is not clamped,
 * so negative values evaluate behind the origin. Used to convert an
 * intersection distance into a hit point for shading or normal computation.
 *
 * @param r Ray to evaluate.
 * @param t Parametric distance along the ray direction.
 * @return Point at parameter @p t.
 */
static inline Vec3 ray_at(Ray r, float t) {
    return (Vec3){r.origin.x + (r.direction.x * t), r.origin.y + (r.direction.y * t),
                  r.origin.z + (r.direction.z * t)};
}

/**
 * @brief Builds a world-space ray from window/pixel coordinates.
 *
 * Converts the pixel coordinate into NDC near (@c z=-1) and far (@c z=+1)
 * points using screen_to_ndc() (top-left origin), unprojects both through
 * @p inverse_view_proj with mat4_unproject(), sets the origin to the near
 * point, and normalizes @c far-near as the ray direction. A degenerate
 * near==far result (e.g. zero inverse matrix) falls back to direction
 * (0,0,-1) to avoid NaN. This is the standard picking/raytracing entry point
 * for a camera matrix @c inverse(P*V).
 *
 * @param inverse_view_proj Inverse of projection * view.
 * @param sx                Screen/pixel X coordinate.
 * @param sy                Screen/pixel Y coordinate (top-left origin).
 * @param width             Viewport width in pixels.
 * @param height            Viewport height in pixels.
 * @return World-space ray with unit direction.
 */
static inline Ray mat4_screen_ray(Mat4 inverse_view_proj, float sx, float sy, float width,
                                  float height) {
    const Vec3 ndc_near = screen_to_ndc(sx, sy, -1.0f, width, height);
    const Vec3 ndc_far = screen_to_ndc(sx, sy, 1.0f, width, height);
    const Vec3 p_near = mat4_unproject(inverse_view_proj, ndc_near);
    const Vec3 p_far = mat4_unproject(inverse_view_proj, ndc_far);
    Ray r;
    r.origin = p_near;
    const SimdVec3 d = vec3_sub(vec3_load(p_far), vec3_load(p_near));
    const float len_sq = vec3_length_sq(d);
    if (len_sq < 1e-12f) {
        r.direction = (Vec3){0.0f, 0.0f, -1.0f};
    } else {
        r.direction = vec3_store(vec3_mul(d, 1.0f / sqrtf(len_sq)));
    }
    return r;
}

/**
 * @brief Intersects a ray with an infinite plane.
 *
 * Solves @c dot(n, origin + t*d - p) = 0 for @p t, i.e.
 * @f$ t = n\cdot(p-o) / (n\cdot d) @f$. If the denominator magnitude is below
 * 1e-8 the ray is parallel to the plane and false is returned. The plane
 * normal need not be normalized (the ratio cancels its scale), but zero normals
 * make the intersection fail. The reported @p out_t may be negative for hits
 * behind the ray origin; callers should test @c t >= 0 when needed.
 *
 * @param r           Ray.
 * @param plane_point Any point on the plane.
 * @param plane_normal Plane normal (non-zero).
 * @param out_t       Optional output: signed ray parameter.
 * @return true if a unique intersection exists; false if parallel/invalid.
 */
static inline bool ray_plane_intersect(Ray r, Vec3 plane_point, Vec3 plane_normal, float* out_t) {
    const SimdVec3 n = vec3_load(plane_normal);
    const SimdVec3 d = vec3_load(r.direction);
    const float denom = vec3_dot(n, d);
    if (fabsf(denom) < 1e-8f) return false;
    const SimdVec3 diff = vec3_sub(vec3_load(plane_point), vec3_load(r.origin));
    const float t = vec3_dot(n, diff) / denom;
    if (out_t) *out_t = t;
    return true;
}

/**
 * @brief Intersects a ray with a sphere.
 *
 * Solves the quadratic @f$ |o+td-c|^2=r^2 @f$ with
 * @c a=d.d, @c b=2*(o-c).d, @c c0=(o-c).(o-c)-r^2 and discriminant
 * @c b^2-4*a*c0. A near-zero direction length rejected (@c a<1e-12). If the
 * discriminant is non-negative, the two roots are sorted; if both are behind
 * the origin (@c t1<0) there is no forward hit. When the origin lies inside
 * the sphere (@c t0<0<=t1), out_t_near is set to the exit root t1 (so callers
 * always get a non-negative nearest forward distance), and out_t_far is t1 as
 * well; otherwise near/far are t0/t1. Either output pointer may be NULL.
 *
 * @param r          Ray (direction need not be unit; t is in direction units).
 * @param center     Sphere center.
 * @param radius     Sphere radius (>= 0).
 * @param out_t_near Optional output: nearest forward intersection distance.
 * @param out_t_far  Optional output: farthest forward intersection distance.
 * @return true if the sphere is intersected in front of the origin.
 */
static inline bool ray_sphere_intersect(Ray r, Vec3 center, float radius, float* out_t_near,
                                        float* out_t_far) {
    const SimdVec3 oc = vec3_sub(vec3_load(r.origin), vec3_load(center));
    const SimdVec3 d = vec3_load(r.direction);
    const float a = vec3_dot(d, d);
    if (a < 1e-12f) return false;
    const float b = 2.0f * vec3_dot(oc, d);
    const float c = vec3_dot(oc, oc) - (radius * radius);
    const float disc = (b * b) - (4.0f * a * c);
    if (disc < 0.0f) return false;
    const float sq = sqrtf(disc);
    float t0 = (-b - sq) / (2.0f * a);
    float t1 = (-b + sq) / (2.0f * a);
    if (t0 > t1) {
        const float tmp = t0;
        t0 = t1;
        t1 = tmp;
    }
    if (t1 < 0.0f) return false;
    const float t_near = (t0 >= 0.0f) ? t0 : t1;
    if (out_t_near) *out_t_near = t_near;
    if (out_t_far) *out_t_far = t1;
    return true;
}

/**
 * @struct AABB
 * @brief Axis-aligned bounding box defined by minimum and maximum corners.
 *
 * Assumes @c min <= @c max on every axis. Used for fast ray rejection in
 * acceleration structures, frustum/collision tests, and local-space cube
 * intersection.
 */
typedef struct {
    Vec3 min; /**< Minimum corner. */
    Vec3 max; /**< Maximum corner. */
} AABB;

/**
 * @brief Slab-method ray/AABB intersection.
 *
 * For each axis computes the two ray parameters where it crosses the slab
 * planes @c min and @c max, sorts them, and intersects the intervals to get
 * the entry @c tmin and exit @c tmax. If the direction component is near zero
 * the ray is parallel to that slab: origin outside the slab returns false,
 * inside continues without changing the interval. The running interval starts
 * at @c tmin=0 so only forward hits (@c t>=0) are reported; if @c tmin>tmax
 * at any point the ray misses and false is returned. For a ray starting
 * inside the box, tmin remains 0 and tmax is the exit distance.
 *
 * @param r           Ray.
 * @param box         Axis-aligned box with min <= max.
 * @param out_t_near  Optional output: entry parameter (>= 0).
 * @param out_t_far   Optional output: exit parameter.
 * @return true on a forward intersection; false if missed/invalid.
 */
static inline bool ray_aabb_intersect(Ray r, AABB box, float* out_t_near, float* out_t_far) {
    const float o[3] = {r.origin.x, r.origin.y, r.origin.z};
    const float d[3] = {r.direction.x, r.direction.y, r.direction.z};
    const float bmin[3] = {box.min.x, box.min.y, box.min.z};
    const float bmax[3] = {box.max.x, box.max.y, box.max.z};
    float tmin = 0.0f;
    float tmax = INFINITY;
    for (int i = 0; i < 3; i++) {
        if (fabsf(d[i]) < 1e-12f) {
            if (o[i] < bmin[i] || o[i] > bmax[i]) return false;
        } else {
            float t1 = (bmin[i] - o[i]) / d[i];
            float t2 = (bmax[i] - o[i]) / d[i];
            if (t1 > t2) {
                const float tmp = t1;
                t1 = t2;
                t2 = tmp;
            }
            if (t1 > tmin) tmin = t1;
            if (t2 < tmax) tmax = t2;
            if (tmin > tmax) return false;
        }
    }
    if (out_t_near) *out_t_near = tmin;
    if (out_t_far) *out_t_far = tmax;
    return true;
}

/**
 * @brief Moller-Trumbore ray/triangle intersection.
 *
 * Implements the branch-light Moller-Trumbore algorithm:
 * @c e1=v1-v0, @c e2=v2-v0, @c p=d x e2, @c det=e1.p. If @c |det|<1e-8 the
 * ray is parallel to the triangle plane (or triangle degenerate) and false is
 * returned. Barycentric coordinates @c u and @c v are solved via
 * @c tvec=o-v0, @c q=tvec x e1, and accepted when @c u>=0, @c v>=0 and
 * @c u+v<=1, which also rejects hits outside the triangle. Finally
 * @c t=e2.q/det must be >= 0 so only hits in front of the origin are
 * reported. The routine is two-sided (both winding orders hit) and returns
 * @p out_t, @p out_u, @p out_v; any output pointer may be NULL.
 *
 * @param r       Ray.
 * @param v0      First triangle vertex (barycentric weight 1-u-v).
 * @param v1      Second triangle vertex (weight u).
 * @param v2      Third triangle vertex (weight v).
 * @param out_t   Optional output: hit distance along ray (>= 0).
 * @param out_u   Optional output: barycentric weight of v1.
 * @param out_v   Optional output: barycentric weight of v2.
 * @return true on a hit in front of the ray origin; false otherwise.
 */
static inline bool ray_triangle_intersect(Ray r, Vec3 v0, Vec3 v1, Vec3 v2, float* out_t,
                                          float* out_u, float* out_v) {
    const SimdVec3 e1 = vec3_sub(vec3_load(v1), vec3_load(v0));
    const SimdVec3 e2 = vec3_sub(vec3_load(v2), vec3_load(v0));
    const SimdVec3 d = vec3_load(r.direction);
    const SimdVec3 p = vec3_cross(d, e2);
    const float det = vec3_dot(e1, p);
    if (fabsf(det) < 1e-8f) return false;
    const float inv_det = 1.0f / det;
    const SimdVec3 tvec = vec3_sub(vec3_load(r.origin), vec3_load(v0));
    const float u = vec3_dot(tvec, p) * inv_det;
    if (u < 0.0f || u > 1.0f) return false;
    const SimdVec3 q = vec3_cross(tvec, e1);
    const float v = vec3_dot(d, q) * inv_det;
    if (v < 0.0f || u + v > 1.0f) return false;
    const float t = vec3_dot(e2, q) * inv_det;
    if (t < 0.0f) return false;
    if (out_t) *out_t = t;
    if (out_u) *out_u = u;
    if (out_v) *out_v = v;
    return true;
}

#ifdef __cplusplus
}
#endif

#endif  // LINEAR_ALG_H
