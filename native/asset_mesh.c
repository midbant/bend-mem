#include "asset_mesh.h"

#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "asset_io.h"
#include "cgltf.h"

#define NO_INDEX UINT32_MAX
#define TOKEN_MAX 64u

/* Growable array of fixed-size elements. */
typedef struct buf {
    void *data;
    uint32_t count;
    uint32_t cap;
} buf;

static int buf_push(buf *b, size_t elem, const void *item)
{
    if (b->count == b->cap) {
        uint32_t ncap;
        void *p;

        if (b->cap >= ASSET_MAX_MESH_VERTICES) {
            return ENOSPC;
        }
        ncap = b->cap == 0 ? 64u
             : (b->cap > ASSET_MAX_MESH_VERTICES / 2u ? ASSET_MAX_MESH_VERTICES : b->cap * 2u);
        p = realloc(b->data, (size_t)ncap * elem);
        if (p == NULL) {
            return ENOMEM;
        }
        b->data = p;
        b->cap = ncap;
    }
    memcpy((char *)b->data + (size_t)b->count * elem, item, elem);
    b->count++;
    return 0;
}

static void buf_free(buf *b)
{
    free(b->data);
    b->data = NULL;
    b->count = 0;
    b->cap = 0;
}

static void normalize3(float *v)
{
    float len = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (len > 0.0f) {
        v[0] /= len;
        v[1] /= len;
        v[2] /= len;
    }
}

static void face_normal(const float *a, const float *b, const float *c, float out[3])
{
    float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    float e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
    out[0] = e1[1] * e2[2] - e1[2] * e2[1];
    out[1] = e1[2] * e2[0] - e1[0] * e2[2];
    out[2] = e1[0] * e2[1] - e1[1] * e2[0];
    normalize3(out);
}

/* Output buffers shared by both loaders; transferred into asset_mesh on success. */
typedef struct mesh_bufs {
    buf pos;
    buf nrm;
    buf idx;
    buf prims;
} mesh_bufs;

static void mesh_bufs_free(mesh_bufs *b)
{
    buf_free(&b->pos);
    buf_free(&b->nrm);
    buf_free(&b->idx);
    buf_free(&b->prims);
}

static void mesh_bufs_transfer(mesh_bufs *b, asset_mesh *out)
{
    out->positions = b->pos.data;
    out->normals = b->nrm.data;
    out->indices = b->idx.data;
    out->primitives = b->prims.data;
    out->vertex_count = b->pos.count;
    out->index_count = b->idx.count;
    out->primitive_count = b->prims.count;
    b->pos.data = NULL;
    b->nrm.data = NULL;
    b->idx.data = NULL;
    b->prims.data = NULL;
}

void asset_mesh_free(asset_mesh *mesh)
{
    if (mesh == NULL) {
        return;
    }
    free(mesh->positions);
    free(mesh->normals);
    free(mesh->indices);
    free(mesh->primitives);
    memset(mesh, 0, sizeof *mesh);
}

/* ---------- OBJ ---------- */

typedef struct obj_state {
    buf src_pos;     /* float[3] */
    buf src_nrm;     /* float[3] */
    buf corner_pos;  /* uint32 indices into src_pos, one face */
    buf corner_nrm;  /* uint32 indices into src_nrm or NO_INDEX */
    mesh_bufs out;
} obj_state;

static int is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

typedef struct line_cursor {
    const char *text;
    size_t len;
    size_t pos;
} line_cursor;

/* Returns 1 with tok/tlen set, or 0 at end of line. */
static int next_token(line_cursor *c, const char **tok, size_t *tlen)
{
    size_t start;

    while (c->pos < c->len && is_space(c->text[c->pos])) {
        c->pos++;
    }
    if (c->pos >= c->len) {
        *tok = NULL;
        *tlen = 0;
        return 0;
    }
    start = c->pos;
    while (c->pos < c->len && !is_space(c->text[c->pos])) {
        c->pos++;
    }
    *tok = c->text + start;
    *tlen = c->pos - start;
    return 1;
}

/* Copies a token to a NUL-terminated buffer so strtod/strtoll cannot read past it. */
static int parse_float_token(const char *src, size_t len, float *out)
{
    char tokbuf[TOKEN_MAX];
    char *end = NULL;
    double v;

    if (len == 0 || len >= TOKEN_MAX) {
        return EINVAL;
    }
    memcpy(tokbuf, src, len);
    tokbuf[len] = '\0';
    v = strtod(tokbuf, &end);
    if (end != tokbuf + len || !isfinite(v)) {
        return EINVAL;
    }
    *out = (float)v;
    return 0;
}

/* Resolves a 1-based (or negative, relative) OBJ index to a 0-based index in [0, count). */
static int parse_obj_index(const char *src, size_t len, uint32_t count, uint32_t *out)
{
    char tokbuf[TOKEN_MAX];
    char *end = NULL;
    long long v;

    if (len == 0 || len >= TOKEN_MAX) {
        return EINVAL;
    }
    memcpy(tokbuf, src, len);
    tokbuf[len] = '\0';
    v = strtoll(tokbuf, &end, 10);
    if (end != tokbuf + len) {
        return EINVAL;
    }
    if (v > 0 && v <= (long long)count) {
        *out = (uint32_t)(v - 1);
    } else if (v < 0 && v >= -(long long)count) {
        *out = (uint32_t)((long long)count + v);
    } else {
        return EINVAL;
    }
    return 0;
}

/* Parses "v", "v/vt", "v//vn" or "v/vt/vn". Texture coordinates are ignored. */
static int parse_face_corner(const char *src, size_t len, const obj_state *s,
                             uint32_t *pos, uint32_t *nrm)
{
    size_t i;
    size_t slash1 = len;
    size_t slash2 = len;
    int slashes = 0;

    for (i = 0; i < len; i++) {
        if (src[i] == '/') {
            if (slashes == 0) {
                slash1 = i;
            } else if (slashes == 1) {
                slash2 = i;
            } else {
                return EINVAL;
            }
            slashes++;
        }
    }
    if (parse_obj_index(src, slash1, (uint32_t)s->src_pos.count, pos) != 0) {
        return EINVAL;
    }
    *nrm = NO_INDEX;
    if (slashes == 2 && slash2 + 1 < len) {
        if (parse_obj_index(src + slash2 + 1, len - slash2 - 1,
                            (uint32_t)s->src_nrm.count, nrm) != 0) {
            return EINVAL;
        }
    }
    return 0;
}

/* Fan-triangulates the collected face. Corners without vn get the triangle's face normal. */
static int obj_emit_face(obj_state *s)
{
    uint32_t i;

    if (s->corner_pos.count < 3) {
        return EINVAL;
    }
    for (i = 1; i + 1 < s->corner_pos.count; i++) {
        const uint32_t tri[3] = { 0u, i, i + 1u };
        const float *p[3];
        float fn[3];
        uint32_t k;

        for (k = 0; k < 3; k++) {
            uint32_t pi = ((const uint32_t *)s->corner_pos.data)[tri[k]];
            p[k] = (const float *)s->src_pos.data + 3u * pi;
        }
        face_normal(p[0], p[1], p[2], fn);
        for (k = 0; k < 3; k++) {
            uint32_t vn = ((const uint32_t *)s->corner_nrm.data)[tri[k]];
            const float *n = vn != NO_INDEX ? (const float *)s->src_nrm.data + 3u * vn : fn;
            uint32_t idx = s->out.pos.count;
            int rc;

            rc = buf_push(&s->out.pos, 3u * sizeof(float), p[k]);
            if (rc == 0) {
                rc = buf_push(&s->out.nrm, 3u * sizeof(float), n);
            }
            if (rc == 0) {
                rc = buf_push(&s->out.idx, sizeof idx, &idx);
            }
            if (rc != 0) {
                return rc;
            }
        }
    }
    return 0;
}

static int obj_parse_vector(line_cursor *c, float v[3])
{
    int i;
    const char *tok;
    size_t tlen;

    for (i = 0; i < 3; i++) {
        if (!next_token(c, &tok, &tlen) || parse_float_token(tok, tlen, &v[i]) != 0) {
            return EINVAL;
        }
    }
    return 0;
}

static int obj_parse_line(obj_state *s, const char *text, size_t len)
{
    line_cursor c = { text, len, 0 };
    const char *tok;
    size_t tlen;
    float v[3];
    int rc;

    if (!next_token(&c, &tok, &tlen) || tok[0] == '#') {
        return 0;
    }
    if (tlen == 1 && tok[0] == 'v') {
        rc = obj_parse_vector(&c, v);
        if (rc != 0) {
            return rc;
        }
        return buf_push(&s->src_pos, 3u * sizeof(float), v);
    }
    if (tlen == 2 && tok[0] == 'v' && tok[1] == 'n') {
        rc = obj_parse_vector(&c, v);
        if (rc != 0) {
            return rc;
        }
        return buf_push(&s->src_nrm, 3u * sizeof(float), v);
    }
    if (tlen == 1 && tok[0] == 'f') {
        uint32_t p;
        uint32_t n;

        s->corner_pos.count = 0;
        s->corner_nrm.count = 0;
        while (next_token(&c, &tok, &tlen)) {
            if (tok[0] == '#') {
                break; /* trailing comment */
            }
            if (parse_face_corner(tok, tlen, s, &p, &n) != 0) {
                return EINVAL;
            }
            rc = buf_push(&s->corner_pos, sizeof p, &p);
            if (rc == 0) {
                rc = buf_push(&s->corner_nrm, sizeof n, &n);
            }
            if (rc != 0) {
                return rc;
            }
        }
        return obj_emit_face(s);
    }
    /* Other statements (o, g, s, vt, usemtl, mtllib) do not affect geometry here. */
    return 0;
}

static int obj_parse_text(obj_state *s, const char *text, size_t n)
{
    size_t pos = 0;

    while (pos < n) {
        const char *nl = memchr(text + pos, '\n', n - pos);
        size_t end = nl ? (size_t)(nl - text) : n;
        int rc = obj_parse_line(s, text + pos, end - pos);

        if (rc != 0) {
            return rc;
        }
        pos = end + 1u;
    }
    return 0;
}

static void obj_state_free(obj_state *s)
{
    buf_free(&s->src_pos);
    buf_free(&s->src_nrm);
    buf_free(&s->corner_pos);
    buf_free(&s->corner_nrm);
    mesh_bufs_free(&s->out);
}

int asset_mesh_load_obj(const char *root, const char *rel, asset_mesh *out)
{
    char path[ASSET_PATH_MAX];
    unsigned char *bytes = NULL;
    size_t n = 0;
    obj_state s;
    asset_primitive prim;
    int rc;

    if (out == NULL) {
        return EINVAL;
    }
    memset(out, 0, sizeof *out);
    memset(&s, 0, sizeof s);

    rc = asset_join_path(root, rel, path, sizeof path);
    if (rc == 0) {
        rc = asset_read_file(path, &bytes, &n);
    }
    if (rc == 0) {
        rc = obj_parse_text(&s, (const char *)bytes, n);
    }
    if (rc == 0 && s.out.idx.count == 0) {
        rc = EINVAL; /* no faces: nothing to draw */
    }
    if (rc == 0) {
        prim.first_index = 0;
        prim.index_count = s.out.idx.count;
        prim.material = -1;
        rc = buf_push(&s.out.prims, sizeof prim, &prim);
    }
    if (rc == 0) {
        mesh_bufs_transfer(&s.out, out);
    }
    obj_state_free(&s);
    free(bytes);
    if (rc != 0) {
        asset_mesh_free(out);
    }
    return rc;
}

/* ---------- glTF ---------- */

/* Confines external buffer reads to the directory of the glTF file. cgltf passes
 * the decoded URI appended to that directory, so ".." and %2e%2e are caught after decoding. */
typedef struct gltf_io {
    const char *base;
    size_t prefix_len;
    int err;
} gltf_io;

static cgltf_result gltf_read_external(const cgltf_memory_options *mem,
                                       const cgltf_file_options *fopt,
                                       const char *path, cgltf_size *size, void **data)
{
    gltf_io *io = (gltf_io *)fopt->user_data;
    cgltf_size declared = *size;
    unsigned char *bytes = NULL;
    size_t n = 0;
    int rc;

    (void)mem;
    if (strncmp(path, io->base, io->prefix_len) != 0 || !asset_rel_path_is_safe(path + io->prefix_len)) {
        io->err = EINVAL;
        return cgltf_result_invalid_gltf;
    }
    rc = asset_read_file(path, &bytes, &n);
    if (rc != 0) {
        io->err = rc;
        return rc == ENOENT ? cgltf_result_file_not_found : cgltf_result_io_error;
    }
    /* cgltf does not compare the file size with the declared byteLength, so do it here. */
    if ((cgltf_size)n < declared) {
        free(bytes);
        io->err = EINVAL;
        return cgltf_result_data_too_short;
    }
    *data = bytes;
    *size = n;
    return cgltf_result_success;
}

static void gltf_release_external(const cgltf_memory_options *mem, const cgltf_file_options *fopt,
                                  void *data, cgltf_size size)
{
    (void)mem;
    (void)fopt;
    (void)size;
    free(data);
}

static const cgltf_attribute *gltf_find_attr(const cgltf_primitive *prim, cgltf_attribute_type type)
{
    cgltf_size i;

    for (i = 0; i < prim->attributes_count; i++) {
        if (prim->attributes[i].type == type) {
            return &prim->attributes[i];
        }
    }
    return NULL;
}

/* Appends one triangle primitive. Missing normals are accumulated per vertex from face normals. */
static int gltf_add_primitive(const cgltf_data *data, const cgltf_primitive *prim, mesh_bufs *b)
{
    const cgltf_attribute *pattr = gltf_find_attr(prim, cgltf_attribute_type_position);
    const cgltf_attribute *nattr = gltf_find_attr(prim, cgltf_attribute_type_normal);
    const cgltf_accessor *pa;
    const cgltf_accessor *na;
    const cgltf_accessor *ia = prim->indices;
    uint32_t vcount;
    uint32_t base;
    uint32_t first_index;
    uint32_t icount;
    uint32_t j;
    asset_primitive ap;
    int rc = 0;

    if (prim->type != cgltf_primitive_type_triangles || pattr == NULL) {
        return EINVAL;
    }
    pa = pattr->data;
    na = nattr ? nattr->data : NULL;
    if (pa->type != cgltf_type_vec3 || pa->count == 0) {
        return EINVAL;
    }
    if (pa->count > ASSET_MAX_MESH_VERTICES - b->pos.count) {
        return ENOSPC;
    }
    if (na != NULL && (na->type != cgltf_type_vec3 || na->count != pa->count)) {
        return EINVAL;
    }
    if (ia != NULL && ia->type != cgltf_type_scalar) {
        return EINVAL;
    }
    vcount = (uint32_t)pa->count;
    base = b->pos.count;

    for (j = 0; j < vcount && rc == 0; j++) {
        float v[3];
        float n[3] = { 0.0f, 0.0f, 0.0f };

        if (!cgltf_accessor_read_float(pa, j, v, 3)) {
            return EINVAL;
        }
        if (na != NULL && !cgltf_accessor_read_float(na, j, n, 3)) {
            return EINVAL;
        }
        rc = buf_push(&b->pos, 3u * sizeof(float), v);
        if (rc == 0) {
            rc = buf_push(&b->nrm, 3u * sizeof(float), n);
        }
    }
    if (rc != 0) {
        return rc;
    }

    if (ia != NULL && ia->count > ASSET_MAX_MESH_VERTICES) {
        return ENOSPC;
    }
    icount = ia ? (uint32_t)ia->count : vcount;
    if (icount == 0 || icount % 3u != 0) {
        return EINVAL;
    }
    if (icount > ASSET_MAX_MESH_VERTICES - b->idx.count) {
        return ENOSPC;
    }
    first_index = b->idx.count;
    for (j = 0; j < icount && rc == 0; j++) {
        cgltf_size local = ia ? cgltf_accessor_read_index(ia, j) : j;
        uint32_t gi;

        if (local >= vcount) {
            return EINVAL;
        }
        gi = base + (uint32_t)local;
        rc = buf_push(&b->idx, sizeof gi, &gi);
    }
    if (rc != 0) {
        return rc;
    }

    if (na == NULL) {
        float *nd = (float *)b->nrm.data;
        const float *pd = (const float *)b->pos.data;
        const uint32_t *ix = (const uint32_t *)b->idx.data;
        uint32_t t;

        for (t = first_index; t < first_index + icount; t += 3u) {
            float fn[3];
            uint32_t c;

            face_normal(pd + 3u * ix[t], pd + 3u * ix[t + 1u], pd + 3u * ix[t + 2u], fn);
            for (c = 0; c < 3; c++) {
                float *dst = nd + 3u * ix[t + c];
                dst[0] += fn[0];
                dst[1] += fn[1];
                dst[2] += fn[2];
            }
        }
        for (j = 0; j < vcount; j++) {
            normalize3(nd + 3u * (base + j));
        }
    }

    ap.first_index = first_index;
    ap.index_count = icount;
    ap.material = -1;
    if (prim->material != NULL && data->materials != NULL &&
        prim->material >= data->materials && prim->material < data->materials + data->materials_count) {
        ap.material = (int32_t)(prim->material - data->materials);
    }
    return buf_push(&b->prims, sizeof ap, &ap);
}

static int gltf_extract(const cgltf_data *data, asset_mesh *out)
{
    mesh_bufs b;
    cgltf_size m;
    cgltf_size p;
    int rc = 0;

    memset(&b, 0, sizeof b);
    for (m = 0; m < data->meshes_count && rc == 0; m++) {
        for (p = 0; p < data->meshes[m].primitives_count && rc == 0; p++) {
            rc = gltf_add_primitive(data, &data->meshes[m].primitives[p], &b);
        }
    }
    if (rc == 0 && b.pos.count == 0) {
        rc = EINVAL;
    }
    if (rc == 0) {
        mesh_bufs_transfer(&b, out);
    }
    mesh_bufs_free(&b);
    return rc;
}

int asset_mesh_load_gltf(const char *root, const char *rel, asset_mesh *out)
{
    char path[ASSET_PATH_MAX];
    unsigned char *bytes = NULL;
    size_t n = 0;
    cgltf_options opts;
    cgltf_data *data = NULL;
    gltf_io io;
    const char *slash;
    int rc;

    if (out == NULL) {
        return EINVAL;
    }
    memset(out, 0, sizeof *out);

    rc = asset_join_path(root, rel, path, sizeof path);
    if (rc == 0) {
        rc = asset_read_file(path, &bytes, &n);
    }
    if (rc != 0) {
        return rc;
    }

    slash = strrchr(path, '/');
    io.base = path;
    io.prefix_len = slash ? (size_t)(slash - path) + 1u : 0u;
    io.err = 0;

    memset(&opts, 0, sizeof opts);
    opts.file.read = gltf_read_external;
    opts.file.release = gltf_release_external;
    opts.file.user_data = &io;

    if (cgltf_parse(&opts, bytes, n, &data) != cgltf_result_success) {
        rc = EINVAL;
    } else if (cgltf_load_buffers(&opts, data, path) != cgltf_result_success) {
        rc = io.err != 0 ? io.err : EINVAL;
    } else if (cgltf_validate(data) != cgltf_result_success) {
        rc = EINVAL;
    } else {
        rc = gltf_extract(data, out);
    }

    if (data != NULL) {
        cgltf_free(data);
    }
    free(bytes);
    if (rc != 0) {
        asset_mesh_free(out);
    }
    return rc;
}
