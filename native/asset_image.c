#include "asset_image.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "asset_io.h"
#include "stb_image.h"

void asset_image_free(asset_image *img)
{
    if (img == NULL) {
        return;
    }
    free(img->pixels);
    memset(img, 0, sizeof *img);
}

int asset_image_load(const char *root, const char *rel, uint32_t want_channels, asset_image *out)
{
    char path[ASSET_PATH_MAX];
    unsigned char *bytes = NULL;
    size_t n = 0;
    int w = 0;
    int h = 0;
    int comp = 0;
    unsigned long long total;
    unsigned char *pixels;
    int rc;

    if (out == NULL || (want_channels != 1u && want_channels != 4u)) {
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
    if (n > 0x7fffffffu || !stbi_info_from_memory(bytes, (int)n, &w, &h, &comp) || w <= 0 || h <= 0) {
        free(bytes);
        return EINVAL;
    }

    total = (unsigned long long)w * (unsigned long long)h * want_channels;
    if (total > ASSET_MAX_IMAGE_BYTES) {
        free(bytes);
        return ENOSPC;
    }

    pixels = stbi_load_from_memory(bytes, (int)n, &w, &h, &comp, (int)want_channels);
    free(bytes);
    if (pixels == NULL) {
        return strcmp(stbi_failure_reason(), "outofmem") == 0 ? ENOMEM : EINVAL;
    }

    out->width = (uint32_t)w;
    out->height = (uint32_t)h;
    out->channels = want_channels;
    out->pixels = pixels;
    return 0;
}
