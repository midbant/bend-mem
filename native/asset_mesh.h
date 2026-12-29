#ifndef BEND_ASSET_MESH_H
#define BEND_ASSET_MESH_H

#include <stdint.h>

#define ASSET_MAX_MESH_VERTICES (1u << 24)

typedef struct asset_primitive {
    uint32_t first_index;
    uint32_t index_count;
    int32_t material; /* glTF material index, -1 if none; always -1 for OBJ */
} asset_primitive;

/* All arrays are malloc'd and owned by the mesh; release with asset_mesh_free().
 * Vertices are unindexed per corner for OBJ; glTF keeps its own index buffer. */
typedef struct asset_mesh {
    float *positions;          /* 3 floats per vertex */
    float *normals;            /* 3 floats per vertex, always filled */
    uint32_t *indices;         /* triangle list */
    asset_primitive *primitives;
    uint32_t vertex_count;
    uint32_t index_count;
    uint32_t primitive_count;
} asset_mesh;

/* root may be NULL or empty; rel must pass asset_rel_path_is_safe(). Faces are fan-triangulated;
 * each corner becomes its own vertex. Lines starting with '#' and trailing '#' comments are ignored. */
int asset_mesh_load_obj(const char *root, const char *rel, asset_mesh *out);

/* Supports .gltf and .glb with triangle primitives. External buffer URIs must not contain
 * '..' or absolute paths after percent-decoding. Symlinks inside the asset root are followed,
 * so keep untrusted content out of the root. A buffer file shorter than its byteLength fails. */
int asset_mesh_load_gltf(const char *root, const char *rel, asset_mesh *out);

void asset_mesh_free(asset_mesh *mesh);

#endif
