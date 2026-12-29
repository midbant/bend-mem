#ifndef BEND_BFLUX_H
#define BEND_BFLUX_H

/*
 * BFlux: CPU-only spatial queries, particle collision and 3D raycast.
 *
 * Status codes mirror errno semantics:
 *   BFLUX_EINVAL  - invalid argument (NULL pointer, NaN/inf, negative size, ...)
 *   BFLUX_ENOSPC  - fixed capacity exhausted (grid full, output buffer too small)
 *   BFLUX_ENOMEM  - allocation failed
 *   BFLUX_ENOENT  - unknown particle id in the grid
 *   BFLUX_EEXIST  - duplicate particle id in the grid
 *
 * Ownership: Bflux grids are heap-allocated by bflux_grid_create and must be
 * released with bflux_grid_destroy. Particle and collider arrays are owned by
 * the caller. No GPU, OpenGL or Vulkan dependency.
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BFLUX_GRID_MAX_CAPACITY (1u << 24)

typedef enum BfluxStatus {
    BFLUX_OK = 0,
    BFLUX_EINVAL = 1,
    BFLUX_ENOSPC = 2,
    BFLUX_ENOMEM = 3,
    BFLUX_ENOENT = 4,
    BFLUX_EEXIST = 5
} BfluxStatus;

typedef struct BfluxVec3 {
    float x;
    float y;
    float z;
} BfluxVec3;

typedef struct BfluxAABB {
    BfluxVec3 min;
    BfluxVec3 max;
} BfluxAABB;

/* ---- Spatial hash grid ------------------------------------------------- */

typedef struct BfluxGrid BfluxGrid;

BfluxStatus bflux_grid_create(BfluxGrid** out_grid, float cell_size, uint32_t capacity);
void bflux_grid_destroy(BfluxGrid* grid);
uint32_t bflux_grid_count(const BfluxGrid* grid);

BfluxStatus bflux_grid_insert(BfluxGrid* grid, uint32_t id, BfluxVec3 pos);
BfluxStatus bflux_grid_update(BfluxGrid* grid, uint32_t id, BfluxVec3 pos);
BfluxStatus bflux_grid_remove(BfluxGrid* grid, uint32_t id);

/*
 * Neighbour queries write matching ids into out_ids (capacity out_cap).
 * *out_count always receives the total number of matches. If out_cap is too
 * small the first out_cap ids are written and BFLUX_ENOSPC is returned.
 * out_ids may be NULL only when out_cap is 0 (count-only query).
 */
BfluxStatus bflux_grid_query_aabb(const BfluxGrid* grid, BfluxAABB box,
                                  uint32_t* out_ids, uint32_t out_cap, uint32_t* out_count);
BfluxStatus bflux_grid_query_radius(const BfluxGrid* grid, BfluxVec3 center, float radius,
                                    uint32_t* out_ids, uint32_t out_cap, uint32_t* out_count);

/* ---- Collision primitives and particle resolution ---------------------- */

typedef enum BfluxShapeType {
    BFLUX_SHAPE_SPHERE = 1,
    BFLUX_SHAPE_PLANE = 2,
    BFLUX_SHAPE_AABB = 3,
    BFLUX_SHAPE_CAPSULE = 4
} BfluxShapeType;

typedef struct BfluxSphere {
    BfluxVec3 center;
    float radius;
} BfluxSphere;

/* Plane: points p with dot(normal, p) == offset. Normal need not be unit length. */
typedef struct BfluxPlane {
    BfluxVec3 normal;
    float offset;
} BfluxPlane;

typedef struct BfluxCapsule {
    BfluxVec3 a;
    BfluxVec3 b;
    float radius;
} BfluxCapsule;

typedef struct BfluxCollider {
    BfluxShapeType type;
    union {
        BfluxSphere sphere;
        BfluxPlane plane;
        BfluxAABB aabb;
        BfluxCapsule capsule;
    } shape;
} BfluxCollider;

typedef struct BfluxParticles {
    BfluxVec3* pos;
    BfluxVec3* vel;
    uint32_t count;
    float radius;
} BfluxParticles;

typedef struct BfluxResolveParams {
    BfluxAABB bounds;    /* particles are kept inside bounds shrunk by radius */
    float restitution;   /* [0, 1]: normal velocity kept on bounce */
} BfluxResolveParams;

/* Resolves penetrations against colliders and world bounds (single pass, in place). */
BfluxStatus bflux_resolve(BfluxParticles* particles,
                          const BfluxCollider* colliders, uint32_t collider_count,
                          const BfluxResolveParams* params);

/* Semi-implicit Euler step (v += g*dt, p += v*dt) followed by bflux_resolve. */
BfluxStatus bflux_resolve_step(BfluxParticles* particles,
                               const BfluxCollider* colliders, uint32_t collider_count,
                               const BfluxResolveParams* params,
                               BfluxVec3 gravity, float dt);

/* ---- 3D raycast -------------------------------------------------------- */

/* dir need not be normalised; it is normalised internally, so t is a distance. */
typedef struct BfluxRay {
    BfluxVec3 origin;
    BfluxVec3 dir;
} BfluxRay;

typedef struct BfluxHit {
    bool hit;
    float t;              /* distance along the normalised ray; 0 if origin is inside */
    BfluxVec3 point;
    BfluxVec3 normal;     /* unit normal facing the ray origin */
    uint32_t collider;    /* index into the colliders array (raycast only) */
} BfluxHit;

/* Single-primitive tests. Return true on hit with t in [0, t_max]. */
bool bflux_ray_sphere(BfluxRay ray, BfluxSphere sphere, float t_max, BfluxHit* out);
bool bflux_ray_plane(BfluxRay ray, BfluxPlane plane, float t_max, BfluxHit* out);
bool bflux_ray_aabb(BfluxRay ray, BfluxAABB box, float t_max, BfluxHit* out);

/* Closest hit among colliders. out->hit is false when nothing is hit. */
BfluxStatus bflux_raycast(BfluxRay ray, const BfluxCollider* colliders, uint32_t collider_count,
                          float t_max, BfluxHit* out);

#ifdef __cplusplus
}
#endif

#endif
