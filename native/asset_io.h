#ifndef BEND_ASSET_IO_H
#define BEND_ASSET_IO_H

#include <stddef.h>

/* Errors: EINVAL for bad paths or malformed data, ENOENT for missing files,
 * ENOSPC when a size or capacity limit is exceeded, ENOMEM on allocation failure,
 * EIO on read failure. */

#define ASSET_MAX_FILE_BYTES (256u * 1024u * 1024u)
#define ASSET_PATH_MAX 4096

/* Returns 1 if rel is a relative path without NUL, backslash, drive letter,
 * leading '/', or ".." segment; 0 otherwise. */
int asset_rel_path_is_safe(const char *rel);

/* Writes root/rel into out. A NULL or empty root yields rel unchanged. */
int asset_join_path(const char *root, const char *rel, char *out, size_t out_size);

/* Reads a whole file into a malloc'd buffer (at least 1 byte, NUL-terminated). */
int asset_read_file(const char *path, unsigned char **out, size_t *out_size);

#endif
