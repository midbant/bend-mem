#include "asset_io.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int asset_rel_path_is_safe(const char *rel)
{
    const char *seg;
    const char *p;

    if (rel == NULL || rel[0] == '\0' || rel[0] == '/') {
        return 0;
    }
    for (p = rel; *p != '\0'; p++) {
        if (*p == '\\' || *p == ':') {
            return 0;
        }
    }
    seg = rel;
    for (p = rel;; p++) {
        if (*p == '/' || *p == '\0') {
            size_t len = (size_t)(p - seg);
            if (len == 2 && seg[0] == '.' && seg[1] == '.') {
                return 0;
            }
            if (*p == '\0') {
                break;
            }
            seg = p + 1;
        }
    }
    return 1;
}

int asset_join_path(const char *root, const char *rel, char *out, size_t out_size)
{
    size_t root_len;
    size_t rel_len;
    int need_sep;

    if (out == NULL || out_size == 0 || !asset_rel_path_is_safe(rel)) {
        return EINVAL;
    }
    if (root == NULL || root[0] == '\0') {
        root_len = 0;
        need_sep = 0;
    } else {
        root_len = strlen(root);
        need_sep = root[root_len - 1] != '/';
    }
    rel_len = strlen(rel);
    if (root_len + (need_sep ? 1u : 0u) + rel_len + 1u > out_size) {
        return ENOSPC;
    }
    if (root_len > 0) {
        memcpy(out, root, root_len);
        if (need_sep) {
            out[root_len++] = '/';
        }
    }
    memcpy(out + root_len, rel, rel_len + 1u);
    return 0;
}

int asset_read_file(const char *path, unsigned char **out, size_t *out_size)
{
    FILE *f;
    long end;
    size_t size;
    unsigned char *buf;
    size_t got;

    if (path == NULL || out == NULL || out_size == NULL) {
        return EINVAL;
    }
    *out = NULL;
    *out_size = 0;

    f = fopen(path, "rb");
    if (f == NULL) {
        return errno == ENOENT ? ENOENT : EIO;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (end = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return EIO;
    }
    if ((unsigned long long)end > ASSET_MAX_FILE_BYTES) {
        fclose(f);
        return ENOSPC;
    }
    size = (size_t)end;
    buf = malloc(size + 1u);
    if (buf == NULL) {
        fclose(f);
        return ENOMEM;
    }
    got = fread(buf, 1, size, f);
    if (got != size || ferror(f)) {
        free(buf);
        fclose(f);
        return EIO;
    }
    buf[size] = '\0';
    fclose(f);
    *out = buf;
    *out_size = size;
    return 0;
}
