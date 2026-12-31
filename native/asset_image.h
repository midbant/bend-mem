#ifndef BEND_ASSET_IMAGE_H
#define BEND_ASSET_IMAGE_H

#include <stdint.h>

#define ASSET_MAX_IMAGE_BYTES (256u * 1024u * 1024u)

/* CPU-side pixels only; uploading to a GPU is a separate layer. */
typedef struct asset_image {
    uint32_t width;
    uint32_t height;
    uint32_t channels; /* 1 (grey) or 4 (RGBA), 8 bits per channel */
    uint8_t *pixels;   /* malloc'd; release with asset_image_free() */
} asset_image;

/* want_channels must be 1 or 4. Dimensions are checked from the header before
 * decoding; images larger than ASSET_MAX_IMAGE_BYTES return ENOSPC. Headers that stb_image
 * itself rejects (for example above 1 GiB) return EINVAL. */
int asset_image_load(const char *root, const char *rel, uint32_t want_channels, asset_image *out);

void asset_image_free(asset_image *img);

#endif
