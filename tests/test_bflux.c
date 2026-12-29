#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "bflux.h"

static int failures = 0;

#define CHECK(cond, msg)                                                  \
    do {                                                                  \
        if (!(cond)) {                                                    \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, msg); \
            failures++;                                                   \
        }                                                                 \
    } while (0)

#define TOL 1e-4f

static bool near_f(float a, float b) { return fabsf(a - b) <= TOL; }

static bool near_v(BfluxVec3 a, BfluxVec3 b)
{
    return near_f(a.x, b.x) && near_f(a.y, b.y) && near_f(a.z, b.z);
}

static BfluxVec3 V(float x, float y, float z)
{
    BfluxVec3 v = { x, y, z };
    return v;
}

static BfluxAABB BOX(float x0, float y0, float z0, float x1, float y1, float z1)
{
    BfluxAABB b = { V(x0, y0, z0), V(x1, y1, z1) };
    return b;
}

static BfluxCollider SPHERE_C(BfluxVec3 c, float r)
{
    BfluxCollider col;
    col.type = BFLUX_SHAPE_SPHERE;
    col.shape.sphere.center = c;
    col.shape.sphere.radius = r;
    return col;
}

static BfluxCollider PLANE_C(BfluxVec3 n, float offset)
{
    BfluxCollider col;
    col.type = BFLUX_SHAPE_PLANE;
    col.shape.plane.normal = n;
    col.shape.plane.offset = offset;
    return col;
}

static BfluxCollider AABB_C(BfluxAABB b)
{
    BfluxCollider col;
    col.type = BFLUX_SHAPE_AABB;
    col.shape.aabb = b;
    return col;
}

static BfluxCollider CAPSULE_C(BfluxVec3 a, BfluxVec3 b, float r)
{
    BfluxCollider col;
    col.type = BFLUX_SHAPE_CAPSULE;
    col.shape.capsule.a = a;
    col.shape.capsule.b = b;
    col.shape.capsule.radius = r;
    return col;
}

static BfluxResolveParams PARAMS(BfluxAABB bounds, float restitution)
{
    BfluxResolveParams p;
    p.bounds = bounds;
    p.restitution = restitution;
    return p;
}

static BfluxRay RAY(BfluxVec3 o, BfluxVec3 d)
{
    BfluxRay r = { o, d };
    return r;
}

/* ---- grid -------------------------------------------------------------- */

static bool contains_id(const uint32_t* ids, uint32_t n, uint32_t id)
{
    for (uint32_t i = 0; i < n; i++) {
        if (ids[i] == id) {
            return true;
        }
    }
    return false;
}

static void test_grid_create_args(void)
{
    BfluxGrid* g = NULL;
    CHECK(bflux_grid_create(NULL, 1.0f, 8) == BFLUX_EINVAL, "grid_create NULL out -> EINVAL");
    CHECK(bflux_grid_create(&g, 0.0f, 8) == BFLUX_EINVAL, "cell_size 0 -> EINVAL");
    CHECK(bflux_grid_create(&g, -1.0f, 8) == BFLUX_EINVAL, "negative cell_size -> EINVAL");
    CHECK(bflux_grid_create(&g, NAN, 8) == BFLUX_EINVAL, "NaN cell_size -> EINVAL");
    CHECK(bflux_grid_create(&g, 1.0f, 0) == BFLUX_EINVAL, "capacity 0 -> EINVAL");
    CHECK(bflux_grid_create(&g, 1.0f, (1u << 24) + 1u) == BFLUX_EINVAL, "capacity over max -> EINVAL");
    CHECK(g == NULL, "failed create leaves out pointer NULL");
    bflux_grid_destroy(NULL);
    CHECK(bflux_grid_count(NULL) == 0u, "count(NULL) is 0");
}

static void test_grid_basic(void)
{
    BfluxGrid* g = NULL;
    uint32_t ids[16];
    uint32_t n = 0;
    CHECK(bflux_grid_create(&g, 1.0f, 64) == BFLUX_OK, "grid_create ok");

    CHECK(bflux_grid_insert(g, 1, V(0.1f, 0.1f, 0.1f)) == BFLUX_OK, "insert 1");
    CHECK(bflux_grid_insert(g, 2, V(0.9f, 0.2f, 0.3f)) == BFLUX_OK, "insert 2");
    CHECK(bflux_grid_insert(g, 3, V(5.0f, 5.0f, 5.0f)) == BFLUX_OK, "insert 3");
    CHECK(bflux_grid_insert(g, 4, V(-0.5f, 0.0f, 0.0f)) == BFLUX_OK, "insert 4");
    CHECK(bflux_grid_count(g) == 4u, "count after 4 inserts");
    CHECK(bflux_grid_insert(g, 2, V(0.0f, 0.0f, 0.0f)) == BFLUX_EEXIST, "duplicate insert -> EEXIST");
    CHECK(bflux_grid_count(g) == 4u, "duplicate insert does not change count");

    CHECK(bflux_grid_query_radius(g, V(0, 0, 0), 1.0f, ids, 16, &n) == BFLUX_OK, "radius query ok");
    CHECK(n == 3u, "radius 1 finds 3 neighbours");
    CHECK(contains_id(ids, n, 1) && contains_id(ids, n, 2) && contains_id(ids, n, 4),
          "radius query returns ids 1, 2, 4");
    CHECK(!contains_id(ids, n, 3), "radius query excludes distant id 3");

    CHECK(bflux_grid_update(g, 3, V(0.0f, 0.0f, 0.5f)) == BFLUX_OK, "update 3 into neighbourhood");
    CHECK(bflux_grid_query_radius(g, V(0, 0, 0), 1.0f, ids, 16, &n) == BFLUX_OK && n == 4u,
          "updated id 3 found after move");
    CHECK(bflux_grid_update(g, 99, V(0, 0, 0)) == BFLUX_ENOENT, "update unknown id -> ENOENT");

    CHECK(bflux_grid_remove(g, 1) == BFLUX_OK, "remove 1");
    CHECK(bflux_grid_remove(g, 1) == BFLUX_ENOENT, "second remove -> ENOENT");
    CHECK(bflux_grid_count(g) == 3u, "count after remove");
    CHECK(bflux_grid_query_radius(g, V(0, 0, 0), 1.0f, ids, 16, &n) == BFLUX_OK && n == 3u,
          "removed id no longer returned");
    CHECK(!contains_id(ids, n, 1), "id 1 absent after remove");

    CHECK(bflux_grid_query_aabb(g, BOX(-1, -1, -1, 1, 1, 1), ids, 16, &n) == BFLUX_OK && n == 3u,
          "aabb query finds ids 2, 3, 4");
    CHECK(bflux_grid_query_aabb(g, BOX(10, 10, 10, 11, 11, 11), NULL, 0, &n) == BFLUX_OK && n == 0u,
          "empty aabb count-only query");

    bflux_grid_destroy(g);
}

static void test_grid_capacity_and_buffers(void)
{
    BfluxGrid* g = NULL;
    uint32_t ids[8];
    uint32_t n = 0;
    CHECK(bflux_grid_create(&g, 1.0f, 2) == BFLUX_OK, "grid cap 2 created");
    CHECK(bflux_grid_insert(g, 1, V(0, 0, 0)) == BFLUX_OK, "fill slot 1");
    CHECK(bflux_grid_insert(g, 2, V(0.5f, 0, 0)) == BFLUX_OK, "fill slot 2");
    CHECK(bflux_grid_insert(g, 3, V(0.1f, 0, 0)) == BFLUX_ENOSPC, "insert when full -> ENOSPC");
    CHECK(bflux_grid_count(g) == 2u, "full insert does not change count");
    CHECK(bflux_grid_remove(g, 1) == BFLUX_OK, "remove frees a slot");
    CHECK(bflux_grid_insert(g, 3, V(0.1f, 0, 0)) == BFLUX_OK, "insert reuses freed slot");

    CHECK(bflux_grid_query_radius(g, V(0, 0, 0), 1.0f, ids, 1, &n) == BFLUX_ENOSPC && n == 2u,
          "small output buffer -> ENOSPC with total count");
    CHECK(bflux_grid_query_radius(g, V(0, 0, 0), 1.0f, NULL, 0, &n) == BFLUX_ENOSPC && n == 2u,
          "count-only with cap 0 reports ENOSPC when matches exist");
    CHECK(bflux_grid_query_radius(g, V(0, 0, 0), 1.0f, NULL, 1, &n) == BFLUX_EINVAL,
          "NULL ids with cap > 0 -> EINVAL");
    bflux_grid_destroy(g);
}

static void test_grid_invalid_args(void)
{
    BfluxGrid* g = NULL;
    uint32_t n = 0;
    uint32_t ids[4];
    CHECK(bflux_grid_create(&g, 1.0f, 8) == BFLUX_OK, "grid for invalid-arg checks");

    CHECK(bflux_grid_insert(NULL, 1, V(0, 0, 0)) == BFLUX_EINVAL, "insert NULL grid -> EINVAL");
    CHECK(bflux_grid_insert(g, 1, V(NAN, 0, 0)) == BFLUX_EINVAL, "insert NaN pos -> EINVAL");
    CHECK(bflux_grid_insert(g, 1, V(INFINITY, 0, 0)) == BFLUX_EINVAL, "insert inf pos -> EINVAL");
    CHECK(bflux_grid_insert(g, 1, V(1e20f, 0, 0)) == BFLUX_EINVAL,
          "cell index overflow -> EINVAL");
    CHECK(bflux_grid_count(g) == 0u, "rejected inserts leave grid empty");
    CHECK(bflux_grid_remove(NULL, 1) == BFLUX_EINVAL, "remove NULL grid -> EINVAL");
    CHECK(bflux_grid_update(g, 1, V(1e20f, 0, 0)) == BFLUX_EINVAL, "update overflow -> EINVAL");

    CHECK(bflux_grid_query_radius(g, V(0, 0, 0), -1.0f, ids, 4, &n) == BFLUX_EINVAL,
          "negative radius -> EINVAL");
    CHECK(bflux_grid_query_radius(g, V(NAN, 0, 0), 1.0f, ids, 4, &n) == BFLUX_EINVAL,
          "NaN centre -> EINVAL");
    CHECK(bflux_grid_query_aabb(g, BOX(1, 0, 0, -1, 1, 1), ids, 4, &n) == BFLUX_EINVAL,
          "inverted AABB -> EINVAL");
    CHECK(bflux_grid_query_aabb(g, BOX(0, 0, 0, 1, 1, 1), ids, 4, NULL) == BFLUX_EINVAL,
          "NULL out_count -> EINVAL");
    CHECK(bflux_grid_query_aabb(NULL, BOX(0, 0, 0, 1, 1, 1), ids, 4, &n) == BFLUX_EINVAL,
          "NULL grid query -> EINVAL");
    bflux_grid_destroy(g);
}

/* Random insert/remove/update against brute-force reference; exercises probing and both query paths. */
static uint32_t lcg_state = 12345u;

static float lcg_f(float lo, float hi)
{
    lcg_state = lcg_state * 1664525u + 1013904223u;
    return lo + (float)(lcg_state >> 8) * (hi - lo) / 16777216.0f;
}

static void test_grid_stress_vs_bruteforce(void)
{
    enum { N = 400 };
    static BfluxVec3 pos[N + 1];
    static bool alive[N + 1];
    static uint32_t out[N + 1];
    BfluxGrid* g = NULL;
    CHECK(bflux_grid_create(&g, 0.5f, 512) == BFLUX_OK, "stress grid created");

    for (uint32_t id = 1; id <= N; id++) {
        pos[id] = V(lcg_f(-10, 10), lcg_f(-10, 10), lcg_f(-10, 10));
        CHECK(bflux_grid_insert(g, id, pos[id]) == BFLUX_OK, "stress insert");
        alive[id] = true;
    }
    for (uint32_t id = 2; id <= N; id += 2) {
        CHECK(bflux_grid_remove(g, id) == BFLUX_OK, "stress remove even id");
        alive[id] = false;
    }
    for (uint32_t id = 1; id <= N; id += 5) {
        if (!alive[id]) {
            continue;
        }
        pos[id] = V(lcg_f(-10, 10), lcg_f(-10, 10), lcg_f(-10, 10));
        CHECK(bflux_grid_update(g, id, pos[id]) == BFLUX_OK, "stress update");
    }
    CHECK(bflux_grid_count(g) == N / 2u, "stress count after removals");

    int mismatches = 0;
    for (int q = 0; q < 40; q++) {
        BfluxVec3 c = V(lcg_f(-10, 10), lcg_f(-10, 10), lcg_f(-10, 10));
        float r = lcg_f(0.1f, 6.0f);
        uint32_t n = 0;
        BfluxStatus st = bflux_grid_query_radius(g, c, r, out, N + 1, &n);
        uint32_t expect = 0;
        for (uint32_t id = 1; id <= N; id++) {
            if (!alive[id]) {
                continue;
            }
            BfluxVec3 d = V(pos[id].x - c.x, pos[id].y - c.y, pos[id].z - c.z);
            if (d.x * d.x + d.y * d.y + d.z * d.z <= r * r) {
                expect++;
            }
        }
        if (st != BFLUX_OK || n != expect) {
            mismatches++;
        }
        for (uint32_t i = 0; i < n && i < N + 1; i++) {
            if (!alive[out[i]]) {
                mismatches++;
            }
        }
    }
    CHECK(mismatches == 0, "radius queries match brute force (incl. probing after removals)");

    uint32_t n = 0;
    CHECK(bflux_grid_query_aabb(g, BOX(-100, -100, -100, 100, 100, 100), out, N + 1, &n) == BFLUX_OK,
          "huge AABB falls back to entry scan");
    CHECK(n == bflux_grid_count(g), "huge AABB returns every live id");
    bflux_grid_destroy(g);
}

/* ---- collisions -------------------------------------------------------- */

static void test_resolve_sphere(void)
{
    BfluxVec3 p = V(1.2f, 0, 0), v = V(-1, 0, 0);
    BfluxParticles ps = { &p, &v, 1, 0.5f };
    BfluxCollider c = SPHERE_C(V(0, 0, 0), 1.0f);
    BfluxResolveParams prm = PARAMS(BOX(-10, -10, -10, 10, 10, 10), 0.5f);
    CHECK(bflux_resolve(&ps, &c, 1, &prm) == BFLUX_OK, "sphere resolve ok");
    CHECK(near_v(p, V(1.5f, 0, 0)), "particle pushed to radius sum (1.5,0,0)");
    CHECK(near_v(v, V(0.5f, 0, 0)), "normal velocity reflected with restitution 0.5");
}

static void test_resolve_plane(void)
{
    BfluxVec3 p = V(0, 0.2f, 0), v = V(0, -2, 0);
    BfluxParticles ps = { &p, &v, 1, 0.5f };
    BfluxCollider c = PLANE_C(V(0, 2, 0), 0.0f);  /* non-unit normal, plane y = 0 */
    BfluxResolveParams prm = PARAMS(BOX(-10, -10, -10, 10, 10, 10), 0.5f);
    CHECK(bflux_resolve(&ps, &c, 1, &prm) == BFLUX_OK, "plane resolve ok");
    CHECK(near_v(p, V(0, 0.5f, 0)), "particle lifted to plane + radius");
    CHECK(near_v(v, V(0, 1.0f, 0)), "plane bounce: vy = -(-2) * 0.5");
}

static void test_resolve_aabb(void)
{
    BfluxResolveParams prm = PARAMS(BOX(-10, -10, -10, 10, 10, 10), 0.5f);
    BfluxCollider box = AABB_C(BOX(-1, -1, -1, 1, 1, 1));

    BfluxVec3 p = V(1.1f, 0, 0), v = V(-1, 0, 0);
    BfluxParticles ps = { &p, &v, 1, 0.25f };
    CHECK(bflux_resolve(&ps, &box, 1, &prm) == BFLUX_OK, "aabb outside resolve ok");
    CHECK(near_v(p, V(1.25f, 0, 0)), "outside particle pushed to face + radius");
    CHECK(near_v(v, V(0.5f, 0, 0)), "outside bounce off +x face");

    p = V(0, 0.5f, 0);
    v = V(0, 0, 0);
    CHECK(bflux_resolve(&ps, &box, 1, &prm) == BFLUX_OK, "aabb inside resolve ok");
    CHECK(near_v(p, V(0, 1.25f, 0)), "inside particle expelled through nearest (+y) face");
}

static void test_resolve_capsule(void)
{
    BfluxVec3 p = V(0, 0.6f, 0), v = V(0, -1, 0);
    BfluxParticles ps = { &p, &v, 1, 0.25f };
    BfluxCollider cap = CAPSULE_C(V(-2, 0, 0), V(2, 0, 0), 0.5f);
    BfluxResolveParams prm = PARAMS(BOX(-10, -10, -10, 10, 10, 10), 0.5f);
    CHECK(bflux_resolve(&ps, &cap, 1, &prm) == BFLUX_OK, "capsule resolve ok");
    CHECK(near_v(p, V(0, 0.75f, 0)), "capsule pushes to segment + radius sum");
    CHECK(near_v(v, V(0, 0.5f, 0)), "capsule bounce");
}

static void test_resolve_bounds_and_step(void)
{
    BfluxResolveParams prm = PARAMS(BOX(0, 0, 0, 10, 10, 10), 0.5f);
    BfluxVec3 p = V(-1, 5, 5), v = V(-2, 0, 0);
    BfluxParticles ps = { &p, &v, 1, 0.5f };
    CHECK(bflux_resolve(&ps, NULL, 0, &prm) == BFLUX_OK, "bounds-only resolve ok");
    CHECK(near_v(p, V(0.5f, 5, 5)), "particle clamped to bounds shrunk by radius");
    CHECK(near_v(v, V(1.0f, 0, 0)), "bounds bounce with restitution");

    BfluxVec3 g = V(0, -10, 0);
    BfluxResolveParams big = PARAMS(BOX(-10, -10, -10, 10, 10, 10), 0.0f);
    BfluxVec3 fp = V(0, 0.05f, 0), fv = V(0, 0, 0);
    BfluxParticles fps = { &fp, &fv, 1, 0.0f };
    BfluxCollider floor = PLANE_C(V(0, 1, 0), 0.0f);
    CHECK(bflux_resolve_step(&fps, &floor, 1, &big, g, 0.1f) == BFLUX_OK, "resolve_step ok");
    CHECK(near_v(fp, V(0, 0, 0)), "falling particle stopped on plane");
    CHECK(near_v(fv, V(0, 0, 0)), "zero restitution removes normal velocity");

    BfluxVec3 ap = V(0, 3, 0), av = V(0, 0, 0);
    BfluxParticles aps = { &ap, &av, 1, 0.0f };
    CHECK(bflux_resolve_step(&aps, NULL, 0, &big, g, 0.1f) == BFLUX_OK, "free-fall step ok");
    CHECK(near_v(av, V(0, -1, 0)) && near_v(ap, V(0, 2.9f, 0)),
          "semi-implicit Euler: v += g*dt, then p += v*dt");
}

static void test_resolve_invalid_args(void)
{
    BfluxVec3 p = V(0, 0, 0), v = V(0, 0, 0);
    BfluxParticles ps = { &p, &v, 1, 0.5f };
    BfluxResolveParams prm = PARAMS(BOX(-10, -10, -10, 10, 10, 10), 0.5f);
    BfluxCollider sph = SPHERE_C(V(5, 0, 0), 1.0f);

    CHECK(bflux_resolve(NULL, NULL, 0, &prm) == BFLUX_EINVAL, "NULL particles -> EINVAL");
    CHECK(bflux_resolve(&ps, NULL, 0, NULL) == BFLUX_EINVAL, "NULL params -> EINVAL");
    CHECK(bflux_resolve(&(BfluxParticles){ NULL, NULL, 1, 0.5f }, NULL, 0, &prm) == BFLUX_EINVAL,
          "count > 0 with NULL arrays -> EINVAL");
    CHECK(bflux_resolve(&ps, NULL, 2, &prm) == BFLUX_EINVAL, "collider count > 0 with NULL -> EINVAL");

    BfluxResolveParams bad = prm;
    bad.restitution = 1.5f;
    CHECK(bflux_resolve(&ps, NULL, 0, &bad) == BFLUX_EINVAL, "restitution > 1 -> EINVAL");
    bad = prm;
    bad.bounds = BOX(10, 0, 0, -10, 10, 10);
    CHECK(bflux_resolve(&ps, NULL, 0, &bad) == BFLUX_EINVAL, "inverted bounds -> EINVAL");
    bad.bounds = BOX(0, 0, 0, 0.5f, 10, 10);
    CHECK(bflux_resolve(&ps, NULL, 0, &bad) == BFLUX_EINVAL, "bounds narrower than 2*radius -> EINVAL");

    BfluxCollider neg = SPHERE_C(V(0, 0, 0), -1.0f);
    CHECK(bflux_resolve(&ps, &neg, 1, &prm) == BFLUX_EINVAL, "negative sphere radius -> EINVAL");
    BfluxCollider zero_n = PLANE_C(V(0, 0, 0), 0.0f);
    CHECK(bflux_resolve(&ps, &zero_n, 1, &prm) == BFLUX_EINVAL, "zero plane normal -> EINVAL");

    BfluxVec3 nanp = V(NAN, 0, 0);
    BfluxParticles nps = { &nanp, &v, 1, 0.5f };
    CHECK(bflux_resolve(&nps, &sph, 1, &prm) == BFLUX_EINVAL, "NaN particle position -> EINVAL");

    CHECK(bflux_resolve_step(&ps, NULL, 0, &prm, V(0, -1, 0), -0.1f) == BFLUX_EINVAL,
          "negative dt -> EINVAL");
    CHECK(bflux_resolve_step(&ps, NULL, 0, &prm, V(NAN, 0, 0), 0.1f) == BFLUX_EINVAL,
          "NaN gravity -> EINVAL");

    BfluxVec3 sp = V(1, 2, 3), sv = V(4, 5, 6);
    BfluxParticles sps = { &sp, &sv, 1, 0.5f };
    CHECK(bflux_resolve_step(&sps, NULL, 0, &prm, V(1e30f, 0, 0), 1e30f) == BFLUX_EINVAL,
          "step overflow to inf -> EINVAL");
    CHECK(near_v(sp, V(1, 2, 3)) && near_v(sv, V(4, 5, 6)),
          "rejected step leaves particle state unchanged");
}

/* ---- raycast ----------------------------------------------------------- */

static void test_ray_sphere(void)
{
    BfluxSphere s = { V(0, 0, 0), 1.0f };
    BfluxHit h;
    CHECK(bflux_ray_sphere(RAY(V(-5, 0, 0), V(1, 0, 0)), s, INFINITY, &h), "sphere hit");
    CHECK(near_f(h.t, 4.0f) && near_v(h.point, V(-1, 0, 0)), "sphere hit t=4 at (-1,0,0)");
    CHECK(near_v(h.normal, V(-1, 0, 0)), "sphere normal faces origin");

    CHECK(bflux_ray_sphere(RAY(V(-5, 0, 0), V(3, 0, 0)), s, INFINITY, &h) && near_f(h.t, 4.0f),
          "non-normalised direction gives same distance");
    CHECK(!bflux_ray_sphere(RAY(V(-5, 2, 0), V(1, 0, 0)), s, INFINITY, &h), "sphere miss");
    CHECK(!bflux_ray_sphere(RAY(V(5, 0, 0), V(1, 0, 0)), s, INFINITY, &h), "sphere behind origin misses");
    CHECK(!bflux_ray_sphere(RAY(V(-5, 0, 0), V(1, 0, 0)), s, 3.0f, &h), "t_max below hit misses");
    CHECK(bflux_ray_sphere(RAY(V(-5, 0, 0), V(1, 0, 0)), s, 4.0f, &h), "t_max equal to hit hits");
    CHECK(bflux_ray_sphere(RAY(V(0, 0, 0), V(1, 0, 0)), s, INFINITY, &h) && near_f(h.t, 0.0f),
          "origin inside sphere hits at t=0");
    CHECK(bflux_ray_sphere(RAY(V(-1, 0, 0), V(1, 0, 0)), s, INFINITY, &h) && near_f(h.t, 0.0f),
          "origin on surface hits at t=0");
}

static void test_ray_plane(void)
{
    BfluxPlane pl = { V(0, 1, 0), 0.0f };
    BfluxHit h;
    CHECK(bflux_ray_plane(RAY(V(0, 5, 0), V(0, -1, 0)), pl, INFINITY, &h), "plane hit");
    CHECK(near_f(h.t, 5.0f) && near_v(h.normal, V(0, 1, 0)), "plane hit t=5, normal up");
    CHECK(!bflux_ray_plane(RAY(V(0, 5, 0), V(1, 0, 0)), pl, INFINITY, &h), "parallel ray misses");
    CHECK(!bflux_ray_plane(RAY(V(0, 5, 0), V(0, 1, 0)), pl, INFINITY, &h), "plane behind origin misses");
    CHECK(!bflux_ray_plane(RAY(V(0, 5, 0), V(0, -1, 0)), pl, 4.0f, &h), "plane beyond t_max misses");
    BfluxPlane scaled = { V(0, 2, 0), 0.0f };
    CHECK(bflux_ray_plane(RAY(V(0, -3, 0), V(0, 1, 0)), scaled, INFINITY, &h) && near_f(h.t, 3.0f),
          "non-unit plane normal gives same hit");
    CHECK(near_v(h.normal, V(0, -1, 0)), "normal faces the origin side");
}

static void test_ray_aabb(void)
{
    BfluxAABB box = BOX(-1, -1, -1, 1, 1, 1);
    BfluxHit h;
    CHECK(bflux_ray_aabb(RAY(V(-5, 0, 0), V(2, 0, 0)), box, INFINITY, &h), "aabb hit");
    CHECK(near_f(h.t, 4.0f) && near_v(h.normal, V(-1, 0, 0)), "aabb hit t=4, normal -x");
    CHECK(!bflux_ray_aabb(RAY(V(-5, 2, 0), V(1, 0, 0)), box, INFINITY, &h), "aabb miss");
    CHECK(!bflux_ray_aabb(RAY(V(5, 0, 0), V(1, 0, 0)), box, INFINITY, &h), "aabb behind origin misses");
    CHECK(bflux_ray_aabb(RAY(V(-5, 1, 0), V(1, 0, 0)), box, INFINITY, &h) && near_f(h.t, 4.0f),
          "grazing the top edge counts as hit");
    CHECK(bflux_ray_aabb(RAY(V(0, 0, 0), V(0, 0, 1)), box, INFINITY, &h) && near_f(h.t, 0.0f),
          "origin inside box hits at t=0");
    CHECK(bflux_ray_aabb(RAY(V(-5, 0, 0), V(1, 0, 0)), box, 4.0f, &h), "aabb t_max equal to hit hits");
    CHECK(!bflux_ray_aabb(RAY(V(-5, 0, 0), V(1, 0, 0)), box, 3.5f, &h), "aabb beyond t_max misses");
}

static void test_raycast_closest_and_invalid(void)
{
    BfluxCollider cols[2] = { SPHERE_C(V(-3, 0, 0), 1.0f), SPHERE_C(V(-6, 0, 0), 1.0f) };
    BfluxHit h;
    CHECK(bflux_raycast(RAY(V(-10, 0, 0), V(1, 0, 0)), cols, 2, INFINITY, &h) == BFLUX_OK,
          "raycast over two colliders ok");
    CHECK(h.hit && h.collider == 1u && near_f(h.t, 3.0f), "closest collider (index 1) wins");

    CHECK(bflux_raycast(RAY(V(-10, 9, 0), V(1, 0, 0)), cols, 2, INFINITY, &h) == BFLUX_OK && !h.hit,
          "raycast with no hit returns OK and hit=false");

    CHECK(bflux_raycast(RAY(V(0, 0, 0), V(0, 0, 0)), cols, 2, INFINITY, &h) == BFLUX_EINVAL,
          "zero direction -> EINVAL");
    CHECK(bflux_raycast(RAY(V(NAN, 0, 0), V(1, 0, 0)), cols, 2, INFINITY, &h) == BFLUX_EINVAL,
          "NaN origin -> EINVAL");
    CHECK(bflux_raycast(RAY(V(0, 0, 0), V(1, 0, 0)), cols, 2, -1.0f, &h) == BFLUX_EINVAL,
          "negative t_max -> EINVAL");
    CHECK(bflux_raycast(RAY(V(0, 0, 0), V(1, 0, 0)), cols, 2, NAN, &h) == BFLUX_EINVAL,
          "NaN t_max -> EINVAL");
    CHECK(bflux_raycast(RAY(V(0, 0, 0), V(1, 0, 0)), NULL, 2, INFINITY, &h) == BFLUX_EINVAL,
          "NULL colliders with count > 0 -> EINVAL");
    CHECK(bflux_raycast(RAY(V(0, 0, 0), V(1, 0, 0)), cols, 2, INFINITY, NULL) == BFLUX_EINVAL,
          "NULL out -> EINVAL");
    BfluxCollider bad = SPHERE_C(V(0, 0, 0), -2.0f);
    CHECK(bflux_raycast(RAY(V(0, 0, 0), V(1, 0, 0)), &bad, 1, INFINITY, &h) == BFLUX_EINVAL,
          "invalid collider in raycast -> EINVAL");
    CHECK(!bflux_ray_sphere(RAY(V(0, 0, 0), V(0, 0, 0)), (BfluxSphere){ V(0, 0, 0), 1.0f }, INFINITY, &h),
          "primitive raycast with zero direction returns false");
}

int main(void)
{
    test_grid_create_args();
    test_grid_basic();
    test_grid_capacity_and_buffers();
    test_grid_invalid_args();
    test_grid_stress_vs_bruteforce();

    test_resolve_sphere();
    test_resolve_plane();
    test_resolve_aabb();
    test_resolve_capsule();
    test_resolve_bounds_and_step();
    test_resolve_invalid_args();

    test_ray_sphere();
    test_ray_plane();
    test_ray_aabb();
    test_raycast_closest_and_invalid();

    if (failures) {
        fprintf(stderr, "%d bflux test(s) failed\n", failures);
        return 1;
    }
    printf("bflux tests passed\n");
    return 0;
}
