#include "bflux.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define BFLUX_NONE UINT32_MAX
#define BFLUX_CELL_LIMIT (1 << 30)
#define BFLUX_EPS 1e-8f

typedef struct GridEntry {
    uint32_t id;
    BfluxVec3 pos;
    int32_t cx;
    int32_t cy;
    int32_t cz;
    uint32_t next;   /* bucket chain when used, free-list link otherwise */
    bool used;
} GridEntry;

struct BfluxGrid {
    float cell_size;
    float inv_cell;
    uint32_t capacity;
    uint32_t count;
    uint32_t bucket_mask;
    uint32_t id_mask;
    uint32_t free_head;
    uint32_t* buckets;   /* head entry index per bucket */
    uint32_t* id_slots;  /* open addressing: entry index per slot */
    GridEntry* entries;
};

/* ---- vector helpers ---------------------------------------------------- */

static BfluxVec3 v3(float x, float y, float z)
{
    BfluxVec3 r = { x, y, z };
    return r;
}

static BfluxVec3 vadd(BfluxVec3 a, BfluxVec3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static BfluxVec3 vsub(BfluxVec3 a, BfluxVec3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static BfluxVec3 vscale(BfluxVec3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static float vdot(BfluxVec3 a, BfluxVec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

static bool finite_v(BfluxVec3 v)
{
    return isfinite(v.x) && isfinite(v.y) && isfinite(v.z);
}

static float axis_get(BfluxVec3 v, int a)
{
    return a == 0 ? v.x : (a == 1 ? v.y : v.z);
}

static float aabb_min_axis(const BfluxAABB* b, int a)
{
    return a == 0 ? b->min.x : (a == 1 ? b->min.y : b->min.z);
}

static float aabb_max_axis(const BfluxAABB* b, int a)
{
    return a == 0 ? b->max.x : (a == 1 ? b->max.y : b->max.z);
}

static bool aabb_valid(const BfluxAABB* b)
{
    return finite_v(b->min) && finite_v(b->max) &&
           b->min.x <= b->max.x && b->min.y <= b->max.y && b->min.z <= b->max.z;
}

/* ---- spatial hash grid ------------------------------------------------- */

static uint32_t next_pow2(uint32_t x)
{
    uint32_t p = 1;
    while (p < x) {
        p <<= 1;
    }
    return p;
}

static uint32_t id_hash(uint32_t id)
{
    uint32_t h = id * 0x9E3779B1u;
    return h ^ (h >> 16);
}

static uint32_t cell_hash(int32_t x, int32_t y, int32_t z)
{
    uint32_t h = (uint32_t)x * 0x8da6b343u ^ (uint32_t)y * 0xd8163841u ^ (uint32_t)z * 0xcb1ab31fu;
    return h ^ (h >> 15);
}

/* Returns false if the position maps outside the representable cell range. */
static bool cell_of(const BfluxGrid* g, BfluxVec3 p, int32_t* cx, int32_t* cy, int32_t* cz)
{
    float f[3] = { floorf(p.x * g->inv_cell), floorf(p.y * g->inv_cell), floorf(p.z * g->inv_cell) };
    for (int a = 0; a < 3; a++) {
        if (!(f[a] >= -(float)BFLUX_CELL_LIMIT && f[a] < (float)BFLUX_CELL_LIMIT)) {
            return false;
        }
    }
    *cx = (int32_t)f[0];
    *cy = (int32_t)f[1];
    *cz = (int32_t)f[2];
    return true;
}

/* Clamped variant for query bounds; never fails, saturates instead. */
static int32_t cell_clamped(float v, float inv)
{
    float f = floorf(v * inv);
    if (f < -(float)BFLUX_CELL_LIMIT) {
        f = -(float)BFLUX_CELL_LIMIT;
    }
    if (f > (float)BFLUX_CELL_LIMIT - 1.0f) {
        f = (float)BFLUX_CELL_LIMIT - 1.0f;
    }
    return (int32_t)f;
}

static uint32_t bucket_of(const BfluxGrid* g, const GridEntry* e)
{
    return cell_hash(e->cx, e->cy, e->cz) & g->bucket_mask;
}

static void bucket_link(BfluxGrid* g, uint32_t idx)
{
    uint32_t b = bucket_of(g, &g->entries[idx]);
    g->entries[idx].next = g->buckets[b];
    g->buckets[b] = idx;
}

static void bucket_unlink(BfluxGrid* g, uint32_t idx)
{
    uint32_t* link = &g->buckets[bucket_of(g, &g->entries[idx])];
    while (*link != idx) {
        link = &g->entries[*link].next;
    }
    *link = g->entries[idx].next;
}

static uint32_t id_find_slot(const BfluxGrid* g, uint32_t id)
{
    uint32_t i = id_hash(id) & g->id_mask;
    while (g->id_slots[i] != BFLUX_NONE) {
        if (g->entries[g->id_slots[i]].id == id) {
            return i;
        }
        i = (i + 1) & g->id_mask;
    }
    return BFLUX_NONE;
}

static void id_insert_slot(BfluxGrid* g, uint32_t id, uint32_t idx)
{
    uint32_t i = id_hash(id) & g->id_mask;
    while (g->id_slots[i] != BFLUX_NONE) {
        i = (i + 1) & g->id_mask;
    }
    g->id_slots[i] = idx;
}

/* Backward-shift deletion keeps linear probing chains intact without tombstones. */
static void id_remove_slot(BfluxGrid* g, uint32_t slot)
{
    uint32_t i = slot;
    uint32_t j = slot;
    for (;;) {
        j = (j + 1) & g->id_mask;
        uint32_t idx = g->id_slots[j];
        if (idx == BFLUX_NONE) {
            break;
        }
        uint32_t k = id_hash(g->entries[idx].id) & g->id_mask;
        bool stays = (i <= j) ? (i < k && k <= j) : (i < k || k <= j);
        if (stays) {
            continue;
        }
        g->id_slots[i] = idx;
        i = j;
    }
    g->id_slots[i] = BFLUX_NONE;
}

BfluxStatus bflux_grid_create(BfluxGrid** out_grid, float cell_size, uint32_t capacity)
{
    if (!out_grid) {
        return BFLUX_EINVAL;
    }
    *out_grid = NULL;
    if (!(cell_size > 0.0f) || !isfinite(cell_size) || capacity == 0u ||
        capacity > BFLUX_GRID_MAX_CAPACITY) {
        return BFLUX_EINVAL;
    }
    float inv = 1.0f / cell_size;
    if (!isfinite(inv)) {
        return BFLUX_EINVAL;
    }

    uint32_t bucket_n = next_pow2(capacity);
    uint32_t id_n = next_pow2(capacity * 2u);

    BfluxGrid* g = calloc(1, sizeof *g);
    if (!g) {
        return BFLUX_ENOMEM;
    }
    g->buckets = malloc((size_t)bucket_n * sizeof *g->buckets);
    g->id_slots = malloc((size_t)id_n * sizeof *g->id_slots);
    g->entries = malloc((size_t)capacity * sizeof *g->entries);
    if (!g->buckets || !g->id_slots || !g->entries) {
        free(g->buckets);
        free(g->id_slots);
        free(g->entries);
        free(g);
        return BFLUX_ENOMEM;
    }

    g->cell_size = cell_size;
    g->inv_cell = inv;
    g->capacity = capacity;
    g->count = 0u;
    g->bucket_mask = bucket_n - 1u;
    g->id_mask = id_n - 1u;
    for (uint32_t i = 0; i < bucket_n; i++) {
        g->buckets[i] = BFLUX_NONE;
    }
    for (uint32_t i = 0; i < id_n; i++) {
        g->id_slots[i] = BFLUX_NONE;
    }
    for (uint32_t i = 0; i < capacity; i++) {
        g->entries[i].used = false;
        g->entries[i].next = (i + 1u < capacity) ? i + 1u : BFLUX_NONE;
    }
    g->free_head = 0u;

    *out_grid = g;
    return BFLUX_OK;
}

void bflux_grid_destroy(BfluxGrid* grid)
{
    if (!grid) {
        return;
    }
    free(grid->buckets);
    free(grid->id_slots);
    free(grid->entries);
    free(grid);
}

uint32_t bflux_grid_count(const BfluxGrid* grid)
{
    return grid ? grid->count : 0u;
}

BfluxStatus bflux_grid_insert(BfluxGrid* grid, uint32_t id, BfluxVec3 pos)
{
    if (!grid || !finite_v(pos)) {
        return BFLUX_EINVAL;
    }
    int32_t cx, cy, cz;
    if (!cell_of(grid, pos, &cx, &cy, &cz)) {
        return BFLUX_EINVAL;
    }
    if (id_find_slot(grid, id) != BFLUX_NONE) {
        return BFLUX_EEXIST;
    }
    if (grid->free_head == BFLUX_NONE) {
        return BFLUX_ENOSPC;
    }

    uint32_t idx = grid->free_head;
    GridEntry* e = &grid->entries[idx];
    grid->free_head = e->next;
    e->id = id;
    e->pos = pos;
    e->cx = cx;
    e->cy = cy;
    e->cz = cz;
    e->used = true;
    bucket_link(grid, idx);
    id_insert_slot(grid, id, idx);
    grid->count++;
    return BFLUX_OK;
}

BfluxStatus bflux_grid_update(BfluxGrid* grid, uint32_t id, BfluxVec3 pos)
{
    if (!grid || !finite_v(pos)) {
        return BFLUX_EINVAL;
    }
    int32_t cx, cy, cz;
    if (!cell_of(grid, pos, &cx, &cy, &cz)) {
        return BFLUX_EINVAL;
    }
    uint32_t slot = id_find_slot(grid, id);
    if (slot == BFLUX_NONE) {
        return BFLUX_ENOENT;
    }
    uint32_t idx = grid->id_slots[slot];
    GridEntry* e = &grid->entries[idx];
    if (e->cx != cx || e->cy != cy || e->cz != cz) {
        bucket_unlink(grid, idx);
        e->cx = cx;
        e->cy = cy;
        e->cz = cz;
        bucket_link(grid, idx);
    }
    e->pos = pos;
    return BFLUX_OK;
}

BfluxStatus bflux_grid_remove(BfluxGrid* grid, uint32_t id)
{
    if (!grid) {
        return BFLUX_EINVAL;
    }
    uint32_t slot = id_find_slot(grid, id);
    if (slot == BFLUX_NONE) {
        return BFLUX_ENOENT;
    }
    uint32_t idx = grid->id_slots[slot];
    bucket_unlink(grid, idx);
    id_remove_slot(grid, slot);
    GridEntry* e = &grid->entries[idx];
    e->used = false;
    e->next = grid->free_head;
    grid->free_head = idx;
    grid->count--;
    return BFLUX_OK;
}

typedef struct QueryFilter {
    bool sphere;
    BfluxVec3 center;
    float radius_sq;
    BfluxAABB box;
} QueryFilter;

static bool filter_match(const QueryFilter* f, BfluxVec3 p)
{
    if (f->sphere) {
        BfluxVec3 d = vsub(p, f->center);
        return vdot(d, d) <= f->radius_sq;
    }
    return p.x >= f->box.min.x && p.x <= f->box.max.x &&
           p.y >= f->box.min.y && p.y <= f->box.max.y &&
           p.z >= f->box.min.z && p.z <= f->box.max.z;
}

static BfluxStatus grid_query(const BfluxGrid* grid, const QueryFilter* f,
                              uint32_t* out_ids, uint32_t out_cap, uint32_t* out_count)
{
    if (!grid || !out_count || (out_cap > 0u && !out_ids)) {
        return BFLUX_EINVAL;
    }
    *out_count = 0u;

    int32_t lo[3], hi[3];
    lo[0] = cell_clamped(f->box.min.x, grid->inv_cell);
    lo[1] = cell_clamped(f->box.min.y, grid->inv_cell);
    lo[2] = cell_clamped(f->box.min.z, grid->inv_cell);
    hi[0] = cell_clamped(f->box.max.x, grid->inv_cell);
    hi[1] = cell_clamped(f->box.max.y, grid->inv_cell);
    hi[2] = cell_clamped(f->box.max.z, grid->inv_cell);

    /* Cell count fits in uint64 because we stop multiplying once it exceeds capacity. */
    uint64_t cells = 1u;
    bool enumerate_cells = true;
    for (int a = 0; a < 3; a++) {
        cells *= (uint64_t)((int64_t)hi[a] - (int64_t)lo[a] + 1);
        if (cells > grid->capacity) {
            enumerate_cells = false;
            break;
        }
    }

    uint32_t total = 0u;
    if (enumerate_cells) {
        for (int32_t x = lo[0]; x <= hi[0]; x++) {
            for (int32_t y = lo[1]; y <= hi[1]; y++) {
                for (int32_t z = lo[2]; z <= hi[2]; z++) {
                    uint32_t idx = grid->buckets[cell_hash(x, y, z) & grid->bucket_mask];
                    for (; idx != BFLUX_NONE; idx = grid->entries[idx].next) {
                        const GridEntry* e = &grid->entries[idx];
                        if (e->cx != x || e->cy != y || e->cz != z) {
                            continue;
                        }
                        if (!filter_match(f, e->pos)) {
                            continue;
                        }
                        if (total < out_cap) {
                            out_ids[total] = e->id;
                        }
                        total++;
                    }
                }
            }
        }
    } else {
        for (uint32_t i = 0; i < grid->capacity; i++) {
            const GridEntry* e = &grid->entries[i];
            if (!e->used || !filter_match(f, e->pos)) {
                continue;
            }
            if (total < out_cap) {
                out_ids[total] = e->id;
            }
            total++;
        }
    }

    *out_count = total;
    return total > out_cap ? BFLUX_ENOSPC : BFLUX_OK;
}

BfluxStatus bflux_grid_query_aabb(const BfluxGrid* grid, BfluxAABB box,
                                  uint32_t* out_ids, uint32_t out_cap, uint32_t* out_count)
{
    if (!aabb_valid(&box)) {
        return BFLUX_EINVAL;
    }
    QueryFilter f = { false, v3(0.0f, 0.0f, 0.0f), 0.0f, box };
    return grid_query(grid, &f, out_ids, out_cap, out_count);
}

BfluxStatus bflux_grid_query_radius(const BfluxGrid* grid, BfluxVec3 center, float radius,
                                    uint32_t* out_ids, uint32_t out_cap, uint32_t* out_count)
{
    if (!finite_v(center) || !isfinite(radius) || radius < 0.0f) {
        return BFLUX_EINVAL;
    }
    BfluxAABB box = {
        v3(center.x - radius, center.y - radius, center.z - radius),
        v3(center.x + radius, center.y + radius, center.z + radius)
    };
    QueryFilter f = { true, center, radius * radius, box };
    return grid_query(grid, &f, out_ids, out_cap, out_count);
}

/* ---- collision primitives ---------------------------------------------- */

static void reflect(BfluxVec3* v, BfluxVec3 n, float restitution)
{
    float vn = vdot(*v, n);
    if (vn < 0.0f) {
        *v = vsub(*v, vscale(n, (1.0f + restitution) * vn));
    }
}

/* Pushes p out of a sphere of radius rad centred at q (closest point of the shape). */
static void push_out_point(BfluxVec3* p, BfluxVec3* v, BfluxVec3 q, float rad, float restitution)
{
    BfluxVec3 d = vsub(*p, q);
    float d2 = vdot(d, d);
    if (d2 >= rad * rad) {
        return;
    }
    float dist = sqrtf(d2);
    BfluxVec3 n = dist > 0.0f ? vscale(d, 1.0f / dist) : v3(0.0f, 1.0f, 0.0f);
    *p = vadd(q, vscale(n, rad));
    reflect(v, n, restitution);
}

static void collide_plane(BfluxVec3* p, BfluxVec3* v, const BfluxPlane* pl, float rad, float e)
{
    float len = sqrtf(vdot(pl->normal, pl->normal));
    BfluxVec3 n = vscale(pl->normal, 1.0f / len);
    float d = pl->offset / len;
    float s = vdot(n, *p) - d;
    if (s < rad) {
        *p = vadd(*p, vscale(n, rad - s));
        reflect(v, n, e);
    }
}

static void collide_aabb(BfluxVec3* p, BfluxVec3* v, const BfluxAABB* box, float rad, float e)
{
    bool inside = p->x >= box->min.x && p->x <= box->max.x &&
                  p->y >= box->min.y && p->y <= box->max.y &&
                  p->z >= box->min.z && p->z <= box->max.z;
    if (!inside) {
        BfluxVec3 q = v3(
            fminf(fmaxf(p->x, box->min.x), box->max.x),
            fminf(fmaxf(p->y, box->min.y), box->max.y),
            fminf(fmaxf(p->z, box->min.z), box->max.z));
        push_out_point(p, v, q, rad, e);
        return;
    }

    /* Inside: push out through the nearest face. */
    float best = INFINITY;
    int best_axis = 0;
    float best_sign = 1.0f;
    for (int a = 0; a < 3; a++) {
        float pa = axis_get(*p, a);
        float dlo = pa - aabb_min_axis(box, a);
        float dhi = aabb_max_axis(box, a) - pa;
        if (dlo < best) {
            best = dlo;
            best_axis = a;
            best_sign = -1.0f;
        }
        if (dhi < best) {
            best = dhi;
            best_axis = a;
            best_sign = 1.0f;
        }
    }
    BfluxVec3 n = v3(0.0f, 0.0f, 0.0f);
    if (best_axis == 0) {
        n.x = best_sign;
    } else if (best_axis == 1) {
        n.y = best_sign;
    } else {
        n.z = best_sign;
    }
    *p = vadd(*p, vscale(n, best + rad));
    reflect(v, n, e);
}

static void collide_capsule(BfluxVec3* p, BfluxVec3* v, const BfluxCapsule* cap, float rad, float e)
{
    BfluxVec3 ab = vsub(cap->b, cap->a);
    float denom = vdot(ab, ab);
    float t = denom > 0.0f ? vdot(vsub(*p, cap->a), ab) / denom : 0.0f;
    t = fminf(fmaxf(t, 0.0f), 1.0f);
    BfluxVec3 q = vadd(cap->a, vscale(ab, t));
    push_out_point(p, v, q, cap->radius + rad, e);
}

static void collide_one(BfluxVec3* p, BfluxVec3* v, const BfluxCollider* c, float rad, float e)
{
    switch (c->type) {
    case BFLUX_SHAPE_SPHERE:
        push_out_point(p, v, c->shape.sphere.center, c->shape.sphere.radius + rad, e);
        break;
    case BFLUX_SHAPE_PLANE:
        collide_plane(p, v, &c->shape.plane, rad, e);
        break;
    case BFLUX_SHAPE_AABB:
        collide_aabb(p, v, &c->shape.aabb, rad, e);
        break;
    case BFLUX_SHAPE_CAPSULE:
        collide_capsule(p, v, &c->shape.capsule, rad, e);
        break;
    }
}

static bool collider_valid(const BfluxCollider* c)
{
    switch (c->type) {
    case BFLUX_SHAPE_SPHERE:
        return finite_v(c->shape.sphere.center) && isfinite(c->shape.sphere.radius) &&
               c->shape.sphere.radius >= 0.0f;
    case BFLUX_SHAPE_PLANE: {
        const BfluxPlane* pl = &c->shape.plane;
        float len = sqrtf(vdot(pl->normal, pl->normal));
        return finite_v(pl->normal) && isfinite(pl->offset) && isfinite(len) && len > 0.0f;
    }
    case BFLUX_SHAPE_AABB:
        return aabb_valid(&c->shape.aabb);
    case BFLUX_SHAPE_CAPSULE:
        return finite_v(c->shape.capsule.a) && finite_v(c->shape.capsule.b) &&
               isfinite(c->shape.capsule.radius) && c->shape.capsule.radius >= 0.0f;
    }
    return false;
}

/* ---- particle resolution ----------------------------------------------- */

static BfluxStatus validate_inputs(const BfluxParticles* ps, const BfluxCollider* cols,
                                   uint32_t ncols, const BfluxResolveParams* params)
{
    if (!ps || !params || (ps->count > 0u && (!ps->pos || !ps->vel)) ||
        (ncols > 0u && !cols)) {
        return BFLUX_EINVAL;
    }
    if (!isfinite(ps->radius) || ps->radius < 0.0f) {
        return BFLUX_EINVAL;
    }
    if (!isfinite(params->restitution) || params->restitution < 0.0f || params->restitution > 1.0f) {
        return BFLUX_EINVAL;
    }
    if (!aabb_valid(&params->bounds)) {
        return BFLUX_EINVAL;
    }
    for (int a = 0; a < 3; a++) {
        float span = aabb_max_axis(&params->bounds, a) - aabb_min_axis(&params->bounds, a);
        if (!isfinite(span) || span < 2.0f * ps->radius) {
            return BFLUX_EINVAL;
        }
    }
    for (uint32_t i = 0; i < ps->count; i++) {
        if (!finite_v(ps->pos[i]) || !finite_v(ps->vel[i])) {
            return BFLUX_EINVAL;
        }
    }
    for (uint32_t i = 0; i < ncols; i++) {
        if (!collider_valid(&cols[i])) {
            return BFLUX_EINVAL;
        }
    }
    return BFLUX_OK;
}

static void resolve_unchecked(BfluxParticles* ps, const BfluxCollider* cols, uint32_t ncols,
                              const BfluxResolveParams* params)
{
    float rad = ps->radius;
    float e = params->restitution;
    const BfluxAABB* b = &params->bounds;
    for (uint32_t i = 0; i < ps->count; i++) {
        BfluxVec3* p = &ps->pos[i];
        BfluxVec3* v = &ps->vel[i];
        for (uint32_t c = 0; c < ncols; c++) {
            collide_one(p, v, &cols[c], rad, e);
        }
        for (int a = 0; a < 3; a++) {
            float lo = aabb_min_axis(b, a) + rad;
            float hi = aabb_max_axis(b, a) - rad;
            float* pa = a == 0 ? &p->x : (a == 1 ? &p->y : &p->z);
            float* va = a == 0 ? &v->x : (a == 1 ? &v->y : &v->z);
            if (*pa < lo) {
                *pa = lo;
                if (*va < 0.0f) {
                    *va = -e * *va;
                }
            } else if (*pa > hi) {
                *pa = hi;
                if (*va > 0.0f) {
                    *va = -e * *va;
                }
            }
        }
    }
}

BfluxStatus bflux_resolve(BfluxParticles* particles,
                          const BfluxCollider* colliders, uint32_t collider_count,
                          const BfluxResolveParams* params)
{
    BfluxStatus st = validate_inputs(particles, colliders, collider_count, params);
    if (st != BFLUX_OK) {
        return st;
    }
    resolve_unchecked(particles, colliders, collider_count, params);
    return BFLUX_OK;
}

BfluxStatus bflux_resolve_step(BfluxParticles* particles,
                               const BfluxCollider* colliders, uint32_t collider_count,
                               const BfluxResolveParams* params,
                               BfluxVec3 gravity, float dt)
{
    BfluxStatus st = validate_inputs(particles, colliders, collider_count, params);
    if (st != BFLUX_OK) {
        return st;
    }
    if (!finite_v(gravity) || !isfinite(dt) || dt < 0.0f) {
        return BFLUX_EINVAL;
    }

    /* Check the whole step before writing so a failure leaves particles untouched. */
    for (uint32_t i = 0; i < particles->count; i++) {
        BfluxVec3 nv = vadd(particles->vel[i], vscale(gravity, dt));
        BfluxVec3 np = vadd(particles->pos[i], vscale(nv, dt));
        if (!finite_v(nv) || !finite_v(np)) {
            return BFLUX_EINVAL;
        }
    }
    for (uint32_t i = 0; i < particles->count; i++) {
        particles->vel[i] = vadd(particles->vel[i], vscale(gravity, dt));
        particles->pos[i] = vadd(particles->pos[i], vscale(particles->vel[i], dt));
    }
    resolve_unchecked(particles, colliders, collider_count, params);
    return BFLUX_OK;
}

/* ---- raycast ----------------------------------------------------------- */

static bool ray_sphere_unit(BfluxVec3 o, BfluxVec3 d, const BfluxSphere* s, float t_max,
                            float* t_out, BfluxVec3* n_out)
{
    BfluxVec3 oc = vsub(o, s->center);
    float b = vdot(oc, d);
    float c = vdot(oc, oc) - s->radius * s->radius;
    float disc = b * b - c;
    if (disc < 0.0f) {
        return false;
    }
    float sq = sqrtf(disc);
    if (-b + sq < 0.0f) {
        return false; /* sphere lies entirely behind the origin */
    }
    float t0 = -b - sq;
    float t = t0 > 0.0f ? t0 : 0.0f;
    if (t > t_max) {
        return false;
    }
    if (t > 0.0f) {
        BfluxVec3 p = vadd(o, vscale(d, t));
        *n_out = vscale(vsub(p, s->center), 1.0f / s->radius);
    } else {
        *n_out = vscale(d, -1.0f);
    }
    *t_out = t;
    return true;
}

static bool ray_plane_unit(BfluxVec3 o, BfluxVec3 d, const BfluxPlane* pl, float t_max,
                           float* t_out, BfluxVec3* n_out)
{
    float len = sqrtf(vdot(pl->normal, pl->normal));
    BfluxVec3 n = vscale(pl->normal, 1.0f / len);
    float s0 = vdot(n, o) - pl->offset / len;
    float denom = vdot(n, d);
    float t;
    if (s0 == 0.0f) {
        t = 0.0f;
    } else {
        if (fabsf(denom) < BFLUX_EPS) {
            return false;
        }
        t = -s0 / denom;
        if (t < 0.0f) {
            return false;
        }
    }
    if (t > t_max) {
        return false;
    }
    *t_out = t;
    *n_out = s0 >= 0.0f ? n : vscale(n, -1.0f);
    return true;
}

static bool ray_aabb_unit(BfluxVec3 o, BfluxVec3 d, const BfluxAABB* box, float t_max,
                          float* t_out, BfluxVec3* n_out)
{
    float tmin = -INFINITY;
    float tmax = INFINITY;
    int entry_axis = -1;
    float entry_sign = 1.0f;
    for (int a = 0; a < 3; a++) {
        float oa = axis_get(o, a);
        float da = axis_get(d, a);
        float lo = aabb_min_axis(box, a);
        float hi = aabb_max_axis(box, a);
        if (fabsf(da) < BFLUX_EPS) {
            if (oa < lo || oa > hi) {
                return false;
            }
            continue;
        }
        float t1 = (lo - oa) / da;
        float t2 = (hi - oa) / da;
        float tn = fminf(t1, t2);
        float tf = fmaxf(t1, t2);
        if (tn > tmin) {
            tmin = tn;
            entry_axis = a;
            entry_sign = da > 0.0f ? -1.0f : 1.0f;
        }
        if (tf < tmax) {
            tmax = tf;
        }
        if (tmin > tmax) {
            return false;
        }
    }
    if (tmax < 0.0f || tmin > t_max) {
        return false;
    }
    if (tmin > 0.0f) {
        BfluxVec3 n = v3(0.0f, 0.0f, 0.0f);
        if (entry_axis == 0) {
            n.x = entry_sign;
        } else if (entry_axis == 1) {
            n.y = entry_sign;
        } else {
            n.z = entry_sign;
        }
        *n_out = n;
        *t_out = tmin;
    } else {
        *n_out = vscale(d, -1.0f);
        *t_out = 0.0f;
    }
    return true;
}

static bool ray_collider(BfluxVec3 o, BfluxVec3 d, const BfluxCollider* c, float t_max,
                         float* t, BfluxVec3* n)
{
    switch (c->type) {
    case BFLUX_SHAPE_SPHERE:
        return ray_sphere_unit(o, d, &c->shape.sphere, t_max, t, n);
    case BFLUX_SHAPE_PLANE:
        return ray_plane_unit(o, d, &c->shape.plane, t_max, t, n);
    case BFLUX_SHAPE_AABB:
        return ray_aabb_unit(o, d, &c->shape.aabb, t_max, t, n);
    case BFLUX_SHAPE_CAPSULE:
        return false; /* capsule raycast is not part of the CPU v2.0 scope */
    }
    return false;
}

/* Validates the ray and normalises dir. Returns false if the ray is unusable. */
static bool ray_prepare(BfluxRay ray, float t_max, BfluxVec3* dir_unit)
{
    if (!finite_v(ray.origin) || !finite_v(ray.dir) || !(t_max >= 0.0f)) {
        return false;
    }
    float len = sqrtf(vdot(ray.dir, ray.dir));
    if (!isfinite(len) || len <= 0.0f) {
        return false;
    }
    *dir_unit = vscale(ray.dir, 1.0f / len);
    return true;
}

static void fill_hit(BfluxHit* out, BfluxVec3 o, BfluxVec3 d, float t, BfluxVec3 n, uint32_t idx)
{
    out->hit = true;
    out->t = t;
    out->point = vadd(o, vscale(d, t));
    out->normal = n;
    out->collider = idx;
}

bool bflux_ray_sphere(BfluxRay ray, BfluxSphere sphere, float t_max, BfluxHit* out)
{
    BfluxCollider c = { BFLUX_SHAPE_SPHERE, { .sphere = sphere } };
    return bflux_raycast(ray, &c, 1u, t_max, out) == BFLUX_OK && out->hit;
}

bool bflux_ray_plane(BfluxRay ray, BfluxPlane plane, float t_max, BfluxHit* out)
{
    BfluxCollider c = { BFLUX_SHAPE_PLANE, { .plane = plane } };
    return bflux_raycast(ray, &c, 1u, t_max, out) == BFLUX_OK && out->hit;
}

bool bflux_ray_aabb(BfluxRay ray, BfluxAABB box, float t_max, BfluxHit* out)
{
    BfluxCollider c = { BFLUX_SHAPE_AABB, { .aabb = box } };
    return bflux_raycast(ray, &c, 1u, t_max, out) == BFLUX_OK && out->hit;
}

BfluxStatus bflux_raycast(BfluxRay ray, const BfluxCollider* colliders, uint32_t collider_count,
                          float t_max, BfluxHit* out)
{
    if (!out) {
        return BFLUX_EINVAL;
    }
    memset(out, 0, sizeof *out);
    if (collider_count > 0u && !colliders) {
        return BFLUX_EINVAL;
    }
    BfluxVec3 d;
    if (!ray_prepare(ray, t_max, &d)) {
        return BFLUX_EINVAL;
    }
    for (uint32_t i = 0; i < collider_count; i++) {
        if (!collider_valid(&colliders[i])) {
            return BFLUX_EINVAL;
        }
    }

    float best_t = 0.0f;
    BfluxVec3 best_n = v3(0.0f, 0.0f, 0.0f);
    uint32_t best_idx = 0u;
    bool found = false;
    for (uint32_t i = 0; i < collider_count; i++) {
        float limit = found ? best_t : t_max;
        float t;
        BfluxVec3 n;
        if (ray_collider(ray.origin, d, &colliders[i], limit, &t, &n) && (!found || t < best_t)) {
            found = true;
            best_t = t;
            best_n = n;
            best_idx = i;
        }
    }
    if (found) {
        fill_hit(out, ray.origin, d, best_t, best_n, best_idx);
    }
    return BFLUX_OK;
}
