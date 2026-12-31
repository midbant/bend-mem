#define _XOPEN_SOURCE 700

#include <errno.h>
#include <ftw.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "asset_image.h"
#include "asset_io.h"
#include "asset_mesh.h"

static int failures = 0;

#define CHECK(cond, msg)                                                  \
    do {                                                                  \
        if (!(cond)) {                                                    \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, msg); \
            failures++;                                                   \
        }                                                                 \
    } while (0)

static int near(float a, float b)
{
    return fabsf(a - b) <= 1e-5f;
}

static int write_file(const char *dir, const char *name, const void *data, size_t n)
{
    char path[ASSET_PATH_MAX];
    FILE *f;

    snprintf(path, sizeof path, "%s/%s", dir, name);
    f = fopen(path, "wb");
    if (f == NULL) {
        return -1;
    }
    if (n > 0 && fwrite(data, 1, n, f) != n) {
        fclose(f);
        return -1;
    }
    return fclose(f);
}

static int write_text(const char *dir, const char *name, const char *text)
{
    return write_file(dir, name, text, strlen(text));
}

/* ---------- minimal PNG writer (stored deflate blocks, single IDAT) ---------- */

static uint32_t crc32_update(uint32_t crc, const unsigned char *p, size_t n)
{
    size_t i;
    int k;

    crc = ~crc;
    for (i = 0; i < n; i++) {
        crc ^= p[i];
        for (k = 0; k < 8; k++) {
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xEDB88320u : 0u);
        }
    }
    return ~crc;
}

static void put_be32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

/* Appends a PNG chunk; returns the new length. */
static size_t put_chunk(unsigned char *out, size_t at, const char type[4], const unsigned char *data, size_t n)
{
    uint32_t crc;

    put_be32(out + at, (uint32_t)n);
    memcpy(out + at + 4, type, 4);
    if (n > 0) {
        memcpy(out + at + 8, data, n);
    }
    crc = crc32_update(0, (const unsigned char *)type, 4);
    crc = crc32_update(crc, data, n);
    put_be32(out + at + 8 + n, crc);
    return at + 12 + n;
}

static size_t png_header_chunk(unsigned char *out, uint32_t w, uint32_t h, unsigned char color_type)
{
    unsigned char ihdr[13];
    size_t len;

    put_be32(ihdr, w);
    put_be32(ihdr + 4, h);
    ihdr[8] = 8;
    ihdr[9] = color_type;
    ihdr[10] = 0;
    ihdr[11] = 0;
    ihdr[12] = 0;
    len = 8;
    memcpy(out, "\x89PNG\r\n\x1a\n", 8);
    return put_chunk(out, len, "IHDR", ihdr, sizeof ihdr);
}

/* Builds an RGBA8 PNG with one stored deflate block (raw size must stay under 65535 bytes). */
static size_t build_png_rgba(unsigned char *out, uint32_t w, uint32_t h, const unsigned char *rgba)
{
    size_t row = 1u + (size_t)w * 4u;
    size_t raw_len = row * h;
    unsigned char raw[1024];
    size_t at;
    uint32_t a = 1, b = 0;
    size_t i;
    unsigned char zlib_hdr[2] = { 0x78, 0x01 };
    unsigned char blk[5];

    for (uint32_t y = 0; y < h; y++) {
        raw[y * row] = 0;
        memcpy(raw + y * row + 1, rgba + (size_t)y * w * 4u, (size_t)w * 4u);
    }
    for (i = 0; i < raw_len; i++) {
        a = (a + raw[i]) % 65521u;
        b = (b + a) % 65521u;
    }

    at = png_header_chunk(out, w, h, 6);
    /* zlib stream: header, one final stored block, adler32 */
    {
        unsigned char zbuf[1024 + 16];
        size_t zl = 0;
        unsigned char adler[4];

        memcpy(zbuf + zl, zlib_hdr, 2);
        zl += 2;
        blk[0] = 1;
        blk[1] = (unsigned char)(raw_len & 0xffu);
        blk[2] = (unsigned char)(raw_len >> 8);
        blk[3] = (unsigned char)(~raw_len & 0xffu);
        blk[4] = (unsigned char)((~raw_len >> 8) & 0xffu);
        memcpy(zbuf + zl, blk, 5);
        zl += 5;
        memcpy(zbuf + zl, raw, raw_len);
        zl += raw_len;
        put_be32(adler, (b << 16) | a);
        memcpy(zbuf + zl, adler, 4);
        zl += 4;
        at = put_chunk(out, at, "IDAT", zbuf, zl);
    }
    return put_chunk(out, at, "IEND", NULL, 0);
}

/* ---------- glTF fixtures ---------- */

static const char GLTF_TRI_JSON[] =
    "{\"asset\":{\"version\":\"2.0\"},"
    "\"buffers\":[{\"uri\":\"%s\",\"byteLength\":44}],"
    "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36},"
    "{\"buffer\":0,\"byteOffset\":36,\"byteLength\":6}],"
    "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\","
    "\"min\":[0,0,0],\"max\":[1,1,0]},"
    "{\"bufferView\":1,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"}],"
    "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1,\"mode\":4}]}]}";

static void make_tri_bin(unsigned char bin[44])
{
    static const float pos[9] = { 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f };
    static const uint16_t idx[3] = { 0, 1, 2 };

    memset(bin, 0, 44);
    memcpy(bin, pos, sizeof pos);
    memcpy(bin + 36, idx, sizeof idx);
}

static void make_gltf_json(char *out, size_t cap, const char *uri)
{
    snprintf(out, cap, GLTF_TRI_JSON, uri);
}

/* ---------- tests ---------- */

static void test_obj_quad_and_normals(const char *dir)
{
    asset_mesh m;
    const char *quad =
        "# quad with explicit normals\n"
        "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\n"
        "vn 0 0 1\n"
        "f 1//1 2//1 3//1 4//1\n";
    const char *tri =
        "v 0 0 0\r\nv 1 0 0\r\nv 0 1 0\r\n"
        "f -3 -2 -1\r\n";

    CHECK(write_text(dir, "quad.obj", quad) == 0, "write quad.obj");
    CHECK(write_text(dir, "tri.obj", tri) == 0, "write tri.obj");
    CHECK(write_text(dir, "comment.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3 # trailing\n") == 0,
          "write comment.obj");
    CHECK(asset_mesh_load_obj(dir, "comment.obj", &m) == 0 && m.vertex_count == 3,
          "trailing '#' comment after face corners is ignored");
    asset_mesh_free(&m);

    CHECK(asset_mesh_load_obj(dir, "quad.obj", &m) == 0, "quad OBJ loads");
    CHECK(m.vertex_count == 6 && m.index_count == 6, "quad fan-triangulated to 6 corners");
    CHECK(m.primitive_count == 1 && m.primitives[0].index_count == 6, "OBJ has one primitive");
    CHECK(m.primitives[0].material == -1, "OBJ primitive has no material");
    CHECK(m.positions[9] == 0.0f && m.positions[10] == 0.0f && m.positions[11] == 0.0f,
          "second triangle starts at vertex 0");
    CHECK(near(m.normals[2], 1.0f) && near(m.normals[5], 1.0f), "explicit vn applied");
    asset_mesh_free(&m);

    CHECK(asset_mesh_load_obj(dir, "tri.obj", &m) == 0, "negative indices and CRLF accepted");
    CHECK(m.vertex_count == 3 && near(m.positions[3], 1.0f), "negative index resolves to v2");
    CHECK(near(m.normals[0], 0.0f) && near(m.normals[2], 1.0f), "missing vn gets face normal");
    asset_mesh_free(&m);
}

static void test_obj_errors(const char *dir)
{
    asset_mesh m;

    CHECK(write_text(dir, "oob.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 9\n") == 0, "write oob.obj");
    CHECK(write_text(dir, "minint.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf -9223372036854775808 1 2\n") == 0,
          "write minint.obj");
    CHECK(write_text(dir, "badnum.obj", "v 0 x 0\n") == 0, "write badnum.obj");
    CHECK(write_text(dir, "nofaces.obj", "v 0 0 0\n") == 0, "write nofaces.obj");

    CHECK(asset_mesh_load_obj(dir, "oob.obj", &m) == EINVAL, "out-of-range index -> EINVAL");
    CHECK(asset_mesh_load_obj(dir, "minint.obj", &m) == EINVAL, "LLONG_MIN index -> EINVAL, no overflow");
    CHECK(asset_mesh_load_obj(dir, "badnum.obj", &m) == EINVAL, "non-numeric coordinate -> EINVAL");
    CHECK(asset_mesh_load_obj(dir, "nofaces.obj", &m) == EINVAL, "OBJ without faces -> EINVAL");
    CHECK(asset_mesh_load_obj(dir, "missing.obj", &m) == ENOENT, "missing file -> ENOENT");
}

static void test_gltf_triangle(const char *dir)
{
    char json[512];
    unsigned char bin[44];
    asset_mesh m;

    make_tri_bin(bin);
    CHECK(write_file(dir, "tri.bin", bin, sizeof bin) == 0, "write tri.bin");
    make_gltf_json(json, sizeof json, "tri.bin");
    CHECK(write_text(dir, "tri.gltf", json) == 0, "write tri.gltf");

    CHECK(asset_mesh_load_gltf(dir, "tri.gltf", &m) == 0, "glTF triangle loads");
    CHECK(m.vertex_count == 3 && m.index_count == 3, "glTF triangle has 3 vertices and indices");
    CHECK(near(m.positions[3], 1.0f) && near(m.positions[7], 1.0f), "glTF positions decoded");
    CHECK(near(m.normals[2], 1.0f), "missing NORMAL is computed from faces");
    CHECK(m.primitives[0].material == -1, "no material means -1");
    asset_mesh_free(&m);

    /* Declares 44 bytes but provides 20: accessor reads would run past the allocation. */
    CHECK(write_file(dir, "short.bin", bin, 20) == 0, "write short.bin");
    make_gltf_json(json, sizeof json, "short.bin");
    CHECK(write_text(dir, "short.gltf", json) == 0, "write short.gltf");
    CHECK(asset_mesh_load_gltf(dir, "short.gltf", &m) == EINVAL, "truncated external buffer -> EINVAL");
}

static void test_gltf_traversal(const char *root, const char *parent)
{
    char json[512];
    unsigned char bin[44];
    asset_mesh m;

    make_tri_bin(bin);
    /* Valid data sits one directory above the glTF root, so a successful escape would load. */
    CHECK(write_file(parent, "tri.bin", bin, sizeof bin) == 0, "write parent tri.bin");

    make_gltf_json(json, sizeof json, "../tri.bin");
    CHECK(write_text(root, "dotdot.gltf", json) == 0, "write dotdot.gltf");
    CHECK(asset_mesh_load_gltf(root, "dotdot.gltf", &m) == EINVAL, "'..' buffer URI rejected");

    make_gltf_json(json, sizeof json, "%2e%2e/tri.bin");
    CHECK(write_text(root, "encoded.gltf", json) == 0, "write encoded.gltf");
    CHECK(asset_mesh_load_gltf(root, "encoded.gltf", &m) == EINVAL, "percent-encoded '..' rejected");

    make_gltf_json(json, sizeof json, "/tri.bin");
    CHECK(write_text(root, "absolute.gltf", json) == 0, "write absolute.gltf");
    CHECK(asset_mesh_load_gltf(root, "absolute.gltf", &m) == EINVAL, "absolute buffer URI rejected");

    CHECK(write_text(root, "junk.gltf", "not json at all") == 0, "write junk.gltf");
    CHECK(asset_mesh_load_gltf(root, "junk.gltf", &m) == EINVAL, "malformed glTF -> EINVAL");
}

static void test_path_safety(const char *root, const char *parent)
{
    asset_mesh m;
    asset_image img;
    char path[ASSET_PATH_MAX];

    CHECK(write_text(parent, "secret.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n") == 0, "write secret.obj");
    CHECK(asset_mesh_load_obj(root, "../secret.obj", &m) == EINVAL, "'..' segment rejected");
    CHECK(asset_mesh_load_obj(root, "sub/../../secret.obj", &m) == EINVAL, "nested '..' rejected");
    CHECK(asset_mesh_load_obj(root, "/etc/passwd", &m) == EINVAL, "absolute rel rejected");
    CHECK(asset_mesh_load_obj(root, "a\\..\\secret.obj", &m) == EINVAL, "backslash rejected");
    CHECK(asset_image_load(root, "../x.png", 4, &img) == EINVAL, "image '..' rejected");
    CHECK(asset_join_path(root, "a.obj", path, 4) == ENOSPC, "join into small buffer -> ENOSPC");
    CHECK(asset_rel_path_is_safe("models/a..b.obj") == 1, "'..' inside a name is allowed");
    CHECK(asset_rel_path_is_safe("..") == 0 && asset_rel_path_is_safe("") == 0, "'..' and empty rejected");
}

static void test_png(const char *dir)
{
    /* 2x2 RGBA: red, green / blue, grey with alpha 128 */
    static const unsigned char px[16] = {
        255, 0, 0, 255,   0, 255, 0, 255,
        0, 0, 255, 255,   100, 100, 100, 128,
    };
    unsigned char png[256];
    size_t n = build_png_rgba(png, 2, 2, px);
    asset_image img;

    CHECK(write_file(dir, "tex.png", png, n) == 0, "write tex.png");
    CHECK(asset_image_load(dir, "tex.png", 4, &img) == 0, "2x2 PNG loads as RGBA8");
    CHECK(img.width == 2 && img.height == 2 && img.channels == 4, "PNG dimensions reported");
    CHECK(memcmp(img.pixels, px, sizeof px) == 0, "RGBA pixels round-trip");
    asset_image_free(&img);

    CHECK(asset_image_load(dir, "tex.png", 1, &img) == 0, "PNG loads as one channel");
    CHECK(img.channels == 1 && img.pixels[3] == 100, "grey conversion of (100,100,100)");
    asset_image_free(&img);

    CHECK(asset_image_load(dir, "tex.png", 3, &img) == EINVAL, "unsupported channel count -> EINVAL");

    CHECK(write_file(dir, "trunc.png", png, 8 + 25) == 0, "write truncated PNG");
    CHECK(asset_image_load(dir, "trunc.png", 4, &img) == EINVAL, "truncated PNG -> EINVAL");
    CHECK(write_text(dir, "garbage.png", "definitely not a png") == 0, "write garbage.png");
    CHECK(asset_image_load(dir, "garbage.png", 4, &img) == EINVAL, "garbage bytes -> EINVAL");
    CHECK(asset_image_load(dir, "none.png", 4, &img) == ENOENT, "missing PNG -> ENOENT");
}

static void test_png_size_limit(const char *dir)
{
    /* Header-only PNG claiming 10000x10000 RGBA (~400 MB): above our 256 MB cap but below
     * stb's own 1 GiB header limit, so the rejection comes from asset_image_load itself.
     * stb scans up to the first IDAT, so a placeholder IDAT is required. */
    unsigned char hdr[64];
    const unsigned char zlib_stub[2] = { 0x78, 0x01 };
    size_t n = png_header_chunk(hdr, 10000u, 10000u, 6);
    asset_image img;

    n = put_chunk(hdr, n, "IDAT", zlib_stub, sizeof zlib_stub);
    n = put_chunk(hdr, n, "IEND", NULL, 0);
    CHECK(write_file(dir, "huge.png", hdr, n) == 0, "write huge.png");
    CHECK(asset_image_load(dir, "huge.png", 4, &img) == ENOSPC, "oversized image -> ENOSPC");
}

static int remove_entry(const char *path, const struct stat *sb, int flag, struct FTW *ftw)
{
    (void)sb;
    (void)flag;
    (void)ftw;
    return remove(path);
}

int main(void)
{
    char tmpl[] = "/tmp/bend-asset-XXXXXX";
    char root[ASSET_PATH_MAX];
    char parent[ASSET_PATH_MAX];
    char *dir = mkdtemp(tmpl);

    if (dir == NULL) {
        fprintf(stderr, "FAIL: mkdtemp\n");
        return 1;
    }
    snprintf(parent, sizeof parent, "%s", dir);
    snprintf(root, sizeof root, "%s/assets", dir);
    CHECK(mkdir(root, 0700) == 0, "create asset root");

    test_obj_quad_and_normals(root);
    test_obj_errors(root);
    test_gltf_triangle(root);
    test_gltf_traversal(root, parent);
    test_path_safety(root, parent);
    test_png(root);
    test_png_size_limit(root);

    nftw(dir, remove_entry, 16, FTW_DEPTH | FTW_PHYS);
    if (failures) {
        fprintf(stderr, "%d asset check(s) failed\n", failures);
        return 1;
    }
    printf("asset loader tests passed\n");
    return 0;
}
