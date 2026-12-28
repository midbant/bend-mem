#ifndef BEND_IO_BIN_H
#define BEND_IO_BIN_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct IoBinHeader {
    uint32_t magic;
    uint32_t version;
    uint64_t size;
    uint32_t crc32;
    uint32_t reserved;
} IoBinHeader;

#define IO_BIN_HEADER_SIZE 24u
#define IO_BIN_MAGIC_OFFSET 0u
#define IO_BIN_VERSION_OFFSET 4u
#define IO_BIN_SIZE_OFFSET 8u
#define IO_BIN_CRC32_OFFSET 16u
#define IO_BIN_RESERVED_OFFSET 20u
#define IO_BIN_PAYLOAD_OFFSET IO_BIN_HEADER_SIZE

uint32_t io_bin_crc32(const void *data, size_t size);
int io_bin_write_file(const char *path, const void *data, size_t size,
                      uint32_t magic, uint32_t version, uint64_t *out_file_size);
int io_bin_read_file(const char *path, void *data, size_t capacity,
                     uint32_t magic, uint32_t version, uint64_t *out_size);
int io_bin_read_file_exact(const char *path, void *data, size_t size,
                           uint32_t magic, uint32_t version);

#ifdef __cplusplus
}
#endif

#endif
