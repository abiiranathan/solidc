/**
 * @file neural_shapes.c
 * @brief Advanced hybrid graphics + ML example built on solidc's extended math stack.
 *
 * Pipeline:
 *   1. Ray-trace a synthetic 3D dataset (sphere / cube / octahedron) using
 *      the new matrix, quaternion, camera, ray and intersection primitives.
 *      Each 16x16 grayscale image uses randomized camera, pose, scale and
 *      lighting, plus 2x2 supersampling and sensor noise.
 *   2. Standardize pixels with FMatScaler fitted on the training split only.
 *   3. Train a small CNN end-to-end in pure C:
 *        conv2d(1->8, 3x3, pad 1) -> ReLU -> maxpool(2x2)
 *        -> dense(512->24) -> ReLU -> dense(24->3) -> softmax
 *      using im2col/GEMM, fmat_maxpool2d_backward, fmat_mul_ta/tb,
 *      fmat_cross_entropy_logits and the Adam optimizer.
 *   4. Report held-out accuracy and a confusion matrix, and write a
 *      color-coded prediction montage to neural_shapes.ppm.
 *
 * Build & run from the repo root:
 *   gcc -std=gnu11 -O2 -D_GNU_SOURCE -msse4.1 -Iinclude \
 *       examples/neural_shapes.c src/xtime.c -o neural_shapes -lm && ./neural_shapes
 */

#include "../include/linear_alg.h"
#include "../include/xtime.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    IMG = 16,
    CLASSES = 3,
    CONV_C = 8,
    POOL_IMG = IMG / 2,
    HIDDEN = 16,
    TRAIN_PER = 120,
    TEST_PER = 40,
    EPOCHS = 26,
    BATCH_SIZE = 32
};

static const size_t PIXELS = (size_t)IMG * (size_t)IMG;
static const size_t FEATURES = (size_t)CONV_C * (size_t)POOL_IMG * (size_t)POOL_IMG;
static const size_t TRAIN_N = (size_t)CLASSES * (size_t)TRAIN_PER;
static const size_t TEST_N = (size_t)CLASSES * (size_t)TEST_PER;
static const float LEARNING_RATE = 0.005f;

/* ================================================================
   Synthetic 3D renderer (graphics stack workout)
   ================================================================ */

/**
 * @brief Draws a uniform random float in [lo, hi) from an FMatRng.
 *
 * Combines fmat_rng_uniform()'s deterministic [0,1) sample with an affine
 * remap. Used to randomize camera pose, object rotation, scale, lighting and
 * sensor noise so every rendered training image is unique but reproducible
 * from the seed.
 *
 * @param rng RNG state seeded by fmat_rng_seed().
 * @param lo  Inclusive lower bound.
 * @param hi  Exclusive upper bound.
 * @return Random value in [lo, hi).
 */
static float rnd_range(FMatRng* rng, float lo, float hi) {
    return lo + ((hi - lo) * fmat_rng_uniform(rng));
}

/**
 * @brief Ray-intersects the local-space octahedron used for class 2.
 *
 * An octahedron has 8 triangular faces formed by choosing one vertex from
 * each axis pair @c (+/-ext[0],0,0), @c (0,+/-ext[1],0), @c (0,0,+/-ext[2]).
 * The function loops over all 2*2*2 sign combinations, tests each triangle
 * with ray_triangle_intersect(), keeps the smallest positive @c t, then
 * computes the face normal as the normalized edge cross product and orients
 * it outward by checking its dot product with the local hit point. The
 * earliest hit wins, which is correct for a convex solid.
 *
 * @param r           Ray in object-local space.
 * @param out_t       Optional output: hit distance along the ray.
 * @param out_normal  Optional output: outward unit normal in local space.
 * @return true if any face is hit in front of the ray origin.
 */
static bool intersect_octahedron(Ray r, float* out_t, Vec3* out_normal) {
    static const float ext[3] = {0.90f, 1.00f, 0.90f};
    float best_t = INFINITY;
    SimdVec3 best_n = vec3_load((Vec3){0, 1, 0});
    bool hit = false;
    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sy = -1; sy <= 1; sy += 2) {
            for (int sz = -1; sz <= 1; sz += 2) {
                const Vec3 v0 = {(float)sx * ext[0], 0.0f, 0.0f};
                const Vec3 v1 = {0.0f, (float)sy * ext[1], 0.0f};
                const Vec3 v2 = {0.0f, 0.0f, (float)sz * ext[2]};
                float t;
                float u;
                float v;
                if (!ray_triangle_intersect(r, v0, v1, v2, &t, &u, &v)) continue;
                if (t <= 1e-4f || t >= best_t) continue;
                const SimdVec3 sv0 = vec3_load(v0);
                const SimdVec3 e1 = vec3_sub(vec3_load(v1), sv0);
                const SimdVec3 e2 = vec3_sub(vec3_load(v2), sv0);
                SimdVec3 n = vec3_normalize(vec3_cross(e1, e2));
                const Vec3 p = ray_at(r, t);
                // Orient the face normal outward from the origin.
                if (vec3_dot(n, vec3_load(p)) < 0.0f) n = vec3_neg(n);
                best_t = t;
                best_n = n;
                hit = true;
            }
        }
    }
    if (hit) {
        if (out_t) *out_t = best_t;
        if (out_normal) *out_normal = vec3_store(best_n);
    }
    return hit;
}

/**
 * @brief Dispatches ray intersection for one shape class in local space.
 *
 * Class 0 is a sphere of radius 0.85 (normal = hit point / radius), class 1 is
 * an axis-aligned cube of half-extent 0.65 (normal determined by whichever
 * face plane the hit point lies on, choosing the axis closest to +/-0.65), and
 * any other class is the octahedron from intersect_octahedron(). Keeping all
 * geometry in local space lets the renderer randomize object pose and scale by
 * transforming the ray instead of the mesh.
 *
 * @param cls        Shape class index (0=sphere, 1=cube, 2=octahedron).
 * @param local_ray  Ray already transformed into object-local space.
 * @param out_t      Optional output: hit distance in local ray units.
 * @param out_normal Optional output: local-space surface normal.
 * @return true if the ray hits the shape in front of its origin.
 */
static bool intersect_scene(int cls, Ray local_ray, float* out_t, Vec3* out_normal) {
    if (cls == 0) {  // sphere
        float tn;
        float tf;
        if (!ray_sphere_intersect(local_ray, (Vec3){0, 0, 0}, 0.85f, &tn, &tf)) return false;
        const Vec3 p = ray_at(local_ray, tn);
        const SimdVec3 n = vec3_normalize(vec3_load(p));
        if (out_t) *out_t = tn;
        if (out_normal) *out_normal = vec3_store(n);
        return true;
    }
    if (cls == 1) {  // cube
        const AABB box = {{-0.65f, -0.65f, -0.65f}, {0.65f, 0.65f, 0.65f}};
        float tn;
        float tf;
        if (!ray_aabb_intersect(local_ray, box, &tn, &tf)) return false;
        const Vec3 p = ray_at(local_ray, tn);
        const float h = 0.65f;
        const float dx = fabsf(fabsf(p.x) - h);
        const float dy = fabsf(fabsf(p.y) - h);
        const float dz = fabsf(fabsf(p.z) - h);
        Vec3 n = {0, 0, 0};
        if (dx <= dy && dx <= dz) {
            n.x = p.x >= 0.0f ? 1.0f : -1.0f;
        } else if (dy <= dz) {
            n.y = p.y >= 0.0f ? 1.0f : -1.0f;
        } else {
            n.z = p.z >= 0.0f ? 1.0f : -1.0f;
        }
        if (out_t) *out_t = tn;
        if (out_normal) *out_normal = n;
        return true;
    }
    return intersect_octahedron(local_ray, out_t, out_normal);
}

/**
 * @brief Ray-traces a single 16x16 grayscale training image.
 *
 * Randomizes a camera orbit (azimuth/elevation/distance), a quaternion model
 * pose with uniform scale, and a directional light. For each pixel it averages
 * 2x2 subpixel rays (fmat_screen_ray through the inverse projection*view) for
 * anti-aliasing. Each world ray is moved into object space with
 * mat4_inverse_affine() + mat4_transform_point()/mat4_transform_direction(),
 * intersected with the selected shape, and shaded with Lambert
 * @c 0.20+0.80*max(0, dot(normal_world, light)) plus a faint vertical
 * background gradient. A small Gaussian sensor noise is added and the result
 * is clamped to [0,1] before writing the pixel into @p out_pixels (row-major,
 * PIXELS values).
 *
 * @param out_pixels Output buffer of PIXELS floats (row-major grayscale).
 * @param cls        Shape class to render.
 * @param rng        RNG used for all randomized scene parameters and noise.
 */
static void render_one(float* out_pixels, int cls, FMatRng* rng) {
    const float az = rnd_range(rng, 0.0f, SOLIDC_TAU);
    const float el = rnd_range(rng, -0.15f, 0.55f);
    const float dist = rnd_range(rng, 2.6f, 3.2f);
    const float ce = cosf(el);
    const Vec3 eye = {dist * ce * cosf(az), dist * sinf(el), dist * ce * sinf(az)};

    const Quat rot = quat_from_euler(rnd_range(rng, -0.3f, 0.3f), rnd_range(rng, -0.3f, 0.3f),
                                     rnd_range(rng, 0.0f, SOLIDC_TAU));
    const float scale = rnd_range(rng, 0.82f, 1.02f);
    const Mat4 model = mat4_compose((Vec3){0, 0, 0}, rot, (Vec3){scale, scale, scale});
    const Mat4 inv_model = mat4_inverse_affine(model);

    const Mat4 view =
        mat4_look_at(vec3_load(eye), vec3_load((Vec3){0, 0, 0}), vec3_load((Vec3){0, 1, 0}));
    const Mat4 proj = mat4_perspective(45.0f * SOLIDC_DEG2RAD, 1.0f, 0.1f, 20.0f);
    const Mat4 vp = mat4_mul(proj, view);
    const Mat4 inv_vp = mat4_inverse(vp);

    const Vec3 light3 =
        vec3_from_spherical(rnd_range(rng, 0.0f, SOLIDC_TAU), rnd_range(rng, 0.55f, 1.2f));
    const SimdVec3 light = vec3_normalize(vec3_load(light3));

    for (int py = 0; py < IMG; py++) {
        for (int px = 0; px < IMG; px++) {
            float accum = 0.0f;
            for (int sy = 0; sy < 2; sy++) {
                for (int sx = 0; sx < 2; sx++) {
                    const float fx = (float)px + 0.25f + (0.5f * (float)sx);
                    const float fy = (float)py + 0.25f + (0.5f * (float)sy);
                    const Ray world_ray = mat4_screen_ray(inv_vp, fx, fy, (float)IMG, (float)IMG);
                    Ray local_ray;
                    local_ray.origin = mat4_transform_point(inv_model, world_ray.origin);
                    const Vec3 ld = mat4_transform_direction(inv_model, world_ray.direction);
                    const SimdVec3 ldn = vec3_normalize(vec3_load(ld));
                    local_ray.direction = vec3_store(ldn);

                    float t;
                    Vec3 local_n;
                    // Soft background gradient.
                    float value = 0.055f + (0.045f * (1.0f - ((float)py / (float)(IMG - 1))));
                    if (intersect_scene(cls, local_ray, &t, &local_n)) {
                        const Vec3 nw3 = mat4_transform_direction(model, local_n);
                        const SimdVec3 nw = vec3_normalize(vec3_load(nw3));
                        float ndl = vec3_dot(nw, light);
                        if (ndl < 0.0f) ndl = 0.0f;
                        value = 0.20f + (0.80f * ndl);
                    }
                    accum += value;
                }
            }
            float v = (accum * 0.25f) + (fmat_rng_normal(rng) * 0.012f);
            if (v < 0.0f) v = 0.0f;
            if (v > 1.0f) v = 1.0f;
            out_pixels[(py * IMG) + px] = v;
        }
    }
}

/**
 * @brief Renders a balanced synthetic dataset of ray-traced shape images.
 *
 * Allocates @p images as (per_class*CLASSES) x PIXELS floats and @p labels as
 * the matching one-hot matrix. Rows are assigned classes cyclically
 * (@c i%CLASSES) so each class gets exactly @p per_class samples; the caller
 * shuffles later before batching. A single FMatRng seeded with @p seed makes
 * the whole dataset deterministic across runs and platforms.
 *
 * @param images    Receives the row-major grayscale image matrix.
 * @param labels    Receives the one-hot class matrix.
 * @param per_class Number of samples to render for each class.
 * @param seed      Deterministic RNG seed.
 */
static void render_dataset(FMat* images, FMat* labels, size_t per_class, uint64_t seed) {
    const size_t n = per_class * CLASSES;
    *images = fmat_create(n, PIXELS);
    *labels = fmat_create(n, CLASSES);
    FMatRng rng;
    fmat_rng_seed(&rng, seed);
    for (size_t i = 0; i < n; i++) {
        const int cls = (int)(i % CLASSES);
        render_one(images->data + (i * PIXELS), cls, &rng);
        fmat_set(labels, i, (size_t)cls, 1.0f);
    }
}

/* ================================================================
   CNN: im2col + GEMM conv, maxpool, dense, Adam
   ================================================================ */

typedef struct {
    FMat Wconv, bconv;
    FMat W1, b1;
    FMat W2, b2;
    FMatAdam aWconv, abconv, aW1, ab1, aW2, ab2;
} CNN;

typedef struct {
    FMat cols;
    FMat a1;
    FMat pooled;
    FMat afc1;
    FMat logits;
    FMat probs;
} ForwardCache;

typedef struct {
    FMat dWconv, dbconv;
    FMat dW1, db1;
    FMat dW2, db2;
} Grads;

/**
 * @brief Allocates and initializes all CNN parameters and Adam states.
 *
 * Creates:
 * - 3x3x1 -> CONV_C convolution weights (He init, fan_in=9) and zero bias.
 * - FEATURES -> HIDDEN dense weights (He init) and zero bias.
 * - HIDDEN -> CLASSES output weights (Xavier init) and zero bias.
 * Each tensor receives a matching FMatAdam state via fmat_adam_init(). Weight
 * initialization uses @p rng so runs with the same seed are reproducible.
 *
 * @param net CNN struct to populate.
 * @param rng Seeded RNG for parameter initialization.
 */
static void cnn_init(CNN* net, FMatRng* rng) {
    net->Wconv = fmat_create((size_t)3 * (size_t)3, (size_t)CONV_C);
    net->bconv = fmat_create(1, CONV_C);
    net->W1 = fmat_create(FEATURES, HIDDEN);
    net->b1 = fmat_create(1, HIDDEN);
    net->W2 = fmat_create(HIDDEN, CLASSES);
    net->b2 = fmat_create(1, CLASSES);

    fmat_he_init(&net->Wconv, 9, rng);
    fmat_he_init(&net->W1, FEATURES, rng);
    fmat_xavier_init(&net->W2, HIDDEN, CLASSES, rng);

    fmat_adam_init(&net->aWconv, net->Wconv.rows, net->Wconv.cols);
    fmat_adam_init(&net->abconv, net->bconv.rows, net->bconv.cols);
    fmat_adam_init(&net->aW1, net->W1.rows, net->W1.cols);
    fmat_adam_init(&net->ab1, net->b1.rows, net->b1.cols);
    fmat_adam_init(&net->aW2, net->W2.rows, net->W2.cols);
    fmat_adam_init(&net->ab2, net->b2.rows, net->b2.cols);
}

/**
 * @brief Frees every parameter matrix and Adam moment buffer in the CNN.
 *
 * FMat and FMatAdam destruction functions are safe on already-empty structs,
 * so this can be called after partial initialization or repeated cleanups.
 *
 * @param net CNN whose owned storage should be released.
 */
static void cnn_destroy(CNN* net) {
    fmat_destroy(&net->Wconv);
    fmat_destroy(&net->bconv);
    fmat_destroy(&net->W1);
    fmat_destroy(&net->b1);
    fmat_destroy(&net->W2);
    fmat_destroy(&net->b2);
    fmat_adam_destroy(&net->aWconv);
    fmat_adam_destroy(&net->abconv);
    fmat_adam_destroy(&net->aW1);
    fmat_adam_destroy(&net->ab1);
    fmat_adam_destroy(&net->aW2);
    fmat_adam_destroy(&net->ab2);
}

/**
 * @brief Runs the CNN forward pass and caches intermediates for backprop.
 *
 * Pipeline for a batch of n images:
 * 1. View the n x PIXELS matrix as (n*IMG*IMG) x 1 NHWC and run im2col for
 *    3x3 stride-1 pad-1 kernels -> columns (n*IMG*IMG x 9).
 * 2. Multiply columns by Wconv (9 x CONV_C), add bias, apply ReLU -> a1.
 * 3. Max-pool a1 by 2x2/stride-2 -> pooled ((n*64) x CONV_C).
 * 4. Reinterpret pooled's contiguous row-major data as n x FEATURES and
 *    apply dense1 + bias + ReLU -> afc1.
 * 5. Apply dense2 + bias -> logits and softmax -> probs.
 *
 * The returned ForwardCache owns all allocations and stores the exact same
 * arrays needed by cnn_backward() (im2col columns, ReLU outputs, pooled
 * features, post-ReLU dense activations, logits, probabilities).
 *
 * @param net    Initialized CNN.
 * @param images n x PIXELS standardized input batch.
 * @return Cache holding forward activations (zero-initialized struct on error).
 */
static ForwardCache cnn_forward(const CNN* net, const FMat* images) {
    ForwardCache c = {0};
    const size_t n = images->rows;
    FMat xview = {n * PIXELS, 1, images->data};

    c.cols = fmat_im2col(&xview, IMG, IMG, 3, 3, 1, 1);
    FMat conv = fmat_mul(&c.cols, &net->Wconv);
    fmat_add_row_vector(&conv, &net->bconv);
    c.a1 = fmat_relu(&conv);
    fmat_destroy(&conv);

    c.pooled = fmat_maxpool2d(&c.a1, IMG, IMG, 2, 2, 2, 2, NULL, NULL);
    FMat flat = {n, FEATURES, c.pooled.data};
    FMat zfc1 = fmat_mul(&flat, &net->W1);
    fmat_add_row_vector(&zfc1, &net->b1);
    c.afc1 = fmat_relu(&zfc1);
    fmat_destroy(&zfc1);

    c.logits = fmat_mul(&c.afc1, &net->W2);
    fmat_add_row_vector(&c.logits, &net->b2);
    c.probs = fmat_softmax_rows(&c.logits);
    return c;
}

/**
 * @brief Releases all matrices owned by a ForwardCache.
 *
 * @param c Forward cache to destroy.
 */
static void cache_destroy(ForwardCache* c) {
    fmat_destroy(&c->cols);
    fmat_destroy(&c->a1);
    fmat_destroy(&c->pooled);
    fmat_destroy(&c->afc1);
    fmat_destroy(&c->logits);
    fmat_destroy(&c->probs);
}

/**
 * @brief Releases all gradient matrices owned by a Grads struct.
 *
 * @param g Gradient bundle to destroy.
 */
static void grads_destroy(Grads* g) {
    fmat_destroy(&g->dWconv);
    fmat_destroy(&g->dbconv);
    fmat_destroy(&g->dW1);
    fmat_destroy(&g->db1);
    fmat_destroy(&g->dW2);
    fmat_destroy(&g->db2);
}

/**
 * @brief Builds a 0/1 mask from ReLU output activations.
 *
 * Since @c a=max(0,z), testing @c a>0 is equivalent to testing @c z>0; the
 * resulting mask is multiplied element-wise with an upstream gradient to
 * implement the ReLU derivative (subgradient 0 at exactly zero).
 *
 * @param a Post-ReLU activation matrix.
 * @return Same-shaped matrix with 1.0f where @p a > 0, 0.0f otherwise.
 */
static FMat relu_mask(const FMat* a) {
    FMat m = fmat_create(a->rows, a->cols);
    for (size_t i = 0; i < a->rows * a->cols; i++) m.data[i] = a->data[i] > 0.0f ? 1.0f : 0.0f;
    return m;
}

/**
 * @brief Computes all CNN parameter gradients by reverse-mode backprop.
 *
 * Steps mirror the forward pass in reverse:
 * 1. dLogits = (softmax(logits)-labels)/batch via
 *    fmat_cross_entropy_logits_grad().
 * 2. Dense2: dW2 = afc1^T*dLogits (fmat_mul_ta), db2 = column sums;
 *    dafc1 = dLogits*W2^T (fmat_mul_tb), then mask by ReLU derivative.
 * 3. Dense1: dW1 = flat^T*dzfc1, db1 = column sums;
 *    dflat = dzfc1*W1^T, reinterpreted as maxpool output gradient shape.
 * 4. Maxpool: fmat_maxpool2d_backward() routes gradients to window maxima,
 *    then multiply by ReLU mask of a1 -> dz1.
 * 5. Conv: dWconv = cols^T*dz1, dbconv = column sums.
 *
 * Shapes are kept consistent by viewing contiguous row-major matrices with
 * temporary FMat structs (no copies) when reshaping between NHWC rows and
 * batched feature rows.
 *
 * @param net    CNN parameters.
 * @param c      Forward cache from cnn_forward() on the same batch.
 * @param labels Batch one-hot targets (n x CLASSES).
 * @return Newly allocated gradient bundle matching every parameter.
 */
static Grads cnn_backward(const CNN* net, const ForwardCache* c, const FMat* labels) {
    Grads g = {0};
    const size_t n = labels->rows;
    FMat dlogits = {0, 0, NULL};
    fmat_cross_entropy_logits_grad(&c->logits, labels, &dlogits);

    g.dW2 = fmat_mul_ta(&c->afc1, &dlogits);
    g.db2 = fmat_sum_cols(&dlogits);

    FMat dafc1 = fmat_mul_tb(&dlogits, &net->W2);
    FMat mask1 = relu_mask(&c->afc1);
    FMat dzfc1 = fmat_hadamard(&dafc1, &mask1);
    fmat_destroy(&dafc1);
    fmat_destroy(&mask1);

    FMat flat = {n, FEATURES, c->pooled.data};
    g.dW1 = fmat_mul_ta(&flat, &dzfc1);
    g.db1 = fmat_sum_cols(&dzfc1);

    FMat dflat = fmat_mul_tb(&dzfc1, &net->W1);
    FMat dpooled = {n * POOL_IMG * POOL_IMG, CONV_C, dflat.data};
    FMat da1 = fmat_maxpool2d_backward(&c->a1, &dpooled, IMG, IMG, 2, 2, 2, 2);
    fmat_destroy(&dflat);
    fmat_destroy(&dzfc1);

    FMat mask = relu_mask(&c->a1);
    FMat dz1 = fmat_hadamard(&da1, &mask);
    fmat_destroy(&da1);
    fmat_destroy(&mask);

    g.dWconv = fmat_mul_ta(&c->cols, &dz1);
    g.dbconv = fmat_sum_cols(&dz1);
    fmat_destroy(&dz1);
    fmat_destroy(&dlogits);
    return g;
}

/**
 * @brief Clips weight gradient norms and applies one Adam step to all params.
 *
 * Bias gradients are small and left unclipped, while the three weight matrices
 * are globally norm-clipped at 5.0 with fmat_clip_grad_norm() to prevent
 * exploding updates early in training. Then fmat_adam_step() updates each
 * parameter and its associated optimizer moments using @p lr.
 *
 * @param net CNN to update in place.
 * @param g   Gradient bundle from cnn_backward().
 * @param lr  Learning rate for this step.
 */
static void cnn_adam_update(CNN* net, Grads* g, float lr) {
    fmat_clip_grad_norm(&g->dWconv, 5.0f);
    fmat_clip_grad_norm(&g->dW1, 5.0f);
    fmat_clip_grad_norm(&g->dW2, 5.0f);
    fmat_adam_step(&net->aWconv, &net->Wconv, &g->dWconv, lr);
    fmat_adam_step(&net->abconv, &net->bconv, &g->dbconv, lr);
    fmat_adam_step(&net->aW1, &net->W1, &g->dW1, lr);
    fmat_adam_step(&net->ab1, &net->b1, &g->db1, lr);
    fmat_adam_step(&net->aW2, &net->W2, &g->dW2, lr);
    fmat_adam_step(&net->ab2, &net->b2, &g->db2, lr);
}

/**
 * @brief Forward-only inference over a full dataset, returning probabilities.
 *
 * Re-runs the conv/ReLU/max-pool/dense/softmax pipeline without saving
 * intermediates (no gradient cache allocations). The pooling output is viewed
 * directly as n x FEATURES because FMat is row-major and each sample's pooled
 * channels are contiguous. Used for train/test accuracy reporting and for
 * generating the prediction montage.
 *
 * @param net    Trained CNN.
 * @param images n x PIXELS input matrix.
 * @return n x CLASSES softmax probability matrix (invalid on failure).
 */
static FMat cnn_predict_probs(const CNN* net, const FMat* images) {
    const size_t n = images->rows;
    FMat xview = {n * PIXELS, 1, images->data};
    FMat cols = fmat_im2col(&xview, IMG, IMG, 3, 3, 1, 1);
    FMat conv = fmat_mul(&cols, &net->Wconv);
    fmat_add_row_vector(&conv, &net->bconv);
    fmat_relu_ip(&conv);
    FMat pooled = fmat_maxpool2d(&conv, IMG, IMG, 2, 2, 2, 2, NULL, NULL);
    fmat_destroy(&cols);
    fmat_destroy(&conv);

    FMat flat = {n, FEATURES, pooled.data};
    FMat z = fmat_mul(&flat, &net->W1);
    fmat_add_row_vector(&z, &net->b1);
    fmat_relu_ip(&z);
    FMat logits = fmat_mul(&z, &net->W2);
    fmat_add_row_vector(&logits, &net->b2);
    fmat_destroy(&z);
    fmat_destroy(&pooled);
    FMat probs = fmat_softmax_rows(&logits);
    fmat_destroy(&logits);
    return probs;
}

/* ================================================================
   Montage output
   ================================================================ */

/**
 * @brief Writes a 5x3 upscaled PPM montage of test predictions.
 *
 * Each tile is a 4x upscaled 16x16 grayscale image (64x64) with a 2-pixel
 * border colored green when the argmax prediction matches the argmax true
 * label and red otherwise. The output is a binary P6 PPM (RGB bytes) built in
 * a heap buffer and written with fwrite(); header fields are formatted manually
 * to avoid printf-family dependencies. If allocation or file open fails the
 * function returns silently since it is a diagnostic artifact.
 *
 * @param path       Output filename (e.g. "neural_shapes.ppm").
 * @param raw_images Raw test images (rows x PIXELS).
 * @param labels     One-hot test labels (rows x CLASSES).
 * @param probs      Predicted class probabilities (rows x CLASSES).
 * @param rows       Number of available test rows (montage shows up to 15).
 */
static void write_montage(const char* path, const FMat* raw_images, const FMat* labels,
                          const FMat* probs, size_t rows) {
    const int tile = IMG * 4;
    const int border = 2;
    const int cols = 5;
    const int img_rows = 3;
    const int W = cols * tile;
    const int H = img_rows * tile;
    const size_t pixel_bytes = (size_t)W * (size_t)H * 3;
    unsigned char* rgb = malloc(pixel_bytes);
    if (!rgb) return;
    for (size_t i = 0; i < pixel_bytes; i++) rgb[i] = 14;

    for (int idx = 0; idx < cols * img_rows && (size_t)idx < rows; idx++) {
        const int tr = idx / cols;
        const int tc = idx % cols;
        size_t best_p = 0;
        size_t best_t = 0;
        for (size_t c = 1; c < CLASSES; c++) {
            if (fmat_get(probs, (size_t)idx, c) > fmat_get(probs, (size_t)idx, best_p)) best_p = c;
            if (fmat_get(labels, (size_t)idx, c) > fmat_get(labels, (size_t)idx, best_t))
                best_t = c;
        }
        const bool correct = (best_p == best_t);
        for (int y = 0; y < tile; y++) {
            for (int x = 0; x < tile; x++) {
                unsigned char r;
                unsigned char g;
                unsigned char b;
                if (x < border || y < border || x >= tile - border || y >= tile - border) {
                    r = correct ? 30 : 235;
                    g = correct ? 210 : 55;
                    b = correct ? 110 : 55;
                } else {
                    const int px = (x - border) / 4;
                    const int py = (y - border) / 4;
                    const size_t pix = ((size_t)py * (size_t)IMG) + (size_t)px;
                    float v = fmat_get(raw_images, (size_t)idx, pix);
                    if (v < 0.0f) v = 0.0f;
                    if (v > 1.0f) v = 1.0f;
                    const unsigned char g8 = (unsigned char)(v * 255.0f);
                    r = g8;
                    g = g8;
                    b = (unsigned char)(((float)g8 * 0.92f) + 18.0f);
                }
                const int X = (tc * tile) + x;
                const int Y = (tr * tile) + y;
                const size_t o = (((size_t)Y * (size_t)W) + (size_t)X) * 3;
                rgb[o + 0] = r;
                rgb[o + 1] = g;
                rgb[o + 2] = b;
            }
        }
    }

    FILE* f = fopen(path, "wb");
    if (f) {
        char header[40];
        size_t pos = 0;
        header[pos++] = 'P';
        header[pos++] = '6';
        header[pos++] = '\n';
        const int dims[2] = {W, H};
        for (size_t d = 0; d < 2; d++) {
            char digits[16];
            size_t n = 0;
            int value = dims[d];
            if (value == 0) digits[n++] = '0';
            while (value > 0) {
                digits[n++] = (char)('0' + (value % 10));
                value /= 10;
            }
            while (n > 0) header[pos++] = digits[--n];
            header[pos++] = (d == 0) ? ' ' : '\n';
        }
        header[pos++] = '2';
        header[pos++] = '5';
        header[pos++] = '5';
        header[pos++] = '\n';
        fwrite(header, 1, pos, f);
        fwrite(rgb, 1, pixel_bytes, f);
        fclose(f);
    }
    free(rgb);
}

/* ================================================================
   Main: render -> standardize -> train -> evaluate
   ================================================================ */

/**
 * @brief End-to-end demo: render synthetic 3D shapes, train CNN, evaluate.
 *
 * Renders balanced train/test image sets, fits an FMatScaler on training
 * pixels only and applies it to both splits, initializes the CNN, then runs
 * shuffled mini-batch Adam training. Loss is mean logit cross-entropy; every
 * few epochs it runs forward-only accuracy on train and test. After training
 * it reports held-out accuracy/confusion matrix, saves a prediction montage,
 * and releases every matrix, scaler, optimizer and cache in reverse order.
 *
 * @return 0 on success.
 */
int main(void) {
    printf("\nsolidc neural_shapes: ray-traced dataset + pure-C CNN\n");
    printf("------------------------------------------------------\n");

    xtime_t t0;
    xtime_t t1;
    xtime_t t2;
    xtime_now(&t0);
    FMat raw_train;
    FMat train_y;
    FMat raw_test;
    FMat test_y;
    render_dataset(&raw_train, &train_y, TRAIN_PER, 20261229u);
    render_dataset(&raw_test, &test_y, TEST_PER, 998877u);
    xtime_now(&t1);
    int64_t render_ns = 0;
    xtime_diff_nanos(&t1, &t0, &render_ns);

    FMatScaler scaler;
    fmat_scaler_fit(&raw_train, &scaler);
    FMat train_x = fmat_scaler_transform(&scaler, &raw_train);
    FMat test_x = fmat_scaler_transform(&scaler, &raw_test);
    printf("Rendered %zu train / %zu test images (%dx%dx2 supersampled) in %.1f ms\n", TRAIN_N,
           TEST_N, IMG, IMG, (double)render_ns / 1e6);
    printf(
        "CNN: conv3x3(1->%d)+ReLU+maxpool2 -> dense(%zu->%d)+ReLU -> dense(%d->%d) -> softmax\n\n",
        CONV_C, FEATURES, HIDDEN, HIDDEN, CLASSES);

    FMatRng rng;
    fmat_rng_seed(&rng, 1337u);
    CNN net;
    cnn_init(&net, &rng);

    FMat train_x_work = fmat_copy(&train_x);
    FMat train_y_work = fmat_copy(&train_y);

    xtime_now(&t1);
    for (int epoch = 1; epoch <= EPOCHS; epoch++) {
        fmat_shuffle_rows(&train_x_work, &train_y_work, &rng);
        double total_loss = 0.0;
        for (size_t start = 0; start < TRAIN_N; start += BATCH_SIZE) {
            const size_t count = (start + BATCH_SIZE <= TRAIN_N) ? BATCH_SIZE : (TRAIN_N - start);
            FMat xb = fmat_submatrix(&train_x_work, start, 0, count, PIXELS);
            FMat yb = fmat_submatrix(&train_y_work, start, 0, count, CLASSES);
            ForwardCache cache = cnn_forward(&net, &xb);
            const float loss = fmat_cross_entropy_logits(&cache.logits, &yb);
            Grads grads = cnn_backward(&net, &cache, &yb);
            cnn_adam_update(&net, &grads, LEARNING_RATE);
            total_loss += (double)loss * (double)count;
            grads_destroy(&grads);
            cache_destroy(&cache);
            fmat_destroy(&xb);
            fmat_destroy(&yb);
        }
        total_loss /= (double)TRAIN_N;

        if (epoch == 1 || epoch % 3 == 0 || epoch == EPOCHS) {
            FMat train_probs = cnn_predict_probs(&net, &train_x);
            FMat test_probs = cnn_predict_probs(&net, &test_x);
            const float tr_acc = fmat_accuracy(&train_probs, &train_y);
            const float te_acc = fmat_accuracy(&test_probs, &test_y);
            printf("epoch %2d/%d  loss %.4f  train %.1f%%  test %.1f%%\n", epoch, EPOCHS,
                   total_loss, tr_acc * 100.0f, te_acc * 100.0f);
            fmat_destroy(&train_probs);
            fmat_destroy(&test_probs);
        }
    }
    xtime_now(&t2);
    int64_t train_ns = 0;
    xtime_diff_nanos(&t2, &t1, &train_ns);

    FMat test_probs = cnn_predict_probs(&net, &test_x);
    const float test_acc = fmat_accuracy(&test_probs, &test_y);
    size_t confusion[CLASSES][CLASSES] = {{0}};
    for (size_t i = 0; i < TEST_N; i++) {
        size_t bp = 0;
        size_t bt = 0;
        for (size_t c = 1; c < CLASSES; c++) {
            if (fmat_get(&test_probs, i, c) > fmat_get(&test_probs, i, bp)) bp = c;
            if (fmat_get(&test_y, i, c) > fmat_get(&test_y, i, bt)) bt = c;
        }
        confusion[bt][bp]++;
    }
    static const char* names[CLASSES] = {"sphere", "cube", "octahedron"};
    printf("\nTraining time: %.1f ms\n", (double)train_ns / 1e6);
    printf("Held-out test accuracy: %.1f%% (%zu samples)\n", test_acc * 100.0f, TEST_N);
    printf(
        "Confusion matrix (rows = truth, cols = prediction):\n            pred:  sphere   cube   "
        "octa\n");
    for (size_t r = 0; r < CLASSES; r++) {
        printf("  true %-9s", names[r]);
        for (size_t c = 0; c < CLASSES; c++) printf(" %7zu", confusion[r][c]);
        printf("\n");
    }

    write_montage("neural_shapes.ppm", &raw_test, &test_y, &test_probs, TEST_N);
    printf(
        "\nWrote 5x3 prediction montage to neural_shapes.ppm (green border = correct, red = "
        "error).\n");

    fmat_destroy(&test_probs);
    fmat_destroy(&train_x_work);
    fmat_destroy(&train_y_work);
    fmat_destroy(&train_x);
    fmat_destroy(&test_x);
    fmat_scaler_destroy(&scaler);
    fmat_destroy(&raw_train);
    fmat_destroy(&train_y);
    fmat_destroy(&raw_test);
    fmat_destroy(&test_y);
    cnn_destroy(&net);
    return 0;
}
