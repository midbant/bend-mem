#include "../native/io_bin.h"

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define TEST_MAGIC 0x54455354u
#define TEST_VERSION 1u

_Static_assert(offsetof(IoBinHeader, magic) == IO_BIN_MAGIC_OFFSET, "magic header offset");
_Static_assert(offsetof(IoBinHeader, version) == IO_BIN_VERSION_OFFSET, "version header offset");
_Static_assert(offsetof(IoBinHeader, size) == IO_BIN_SIZE_OFFSET, "size header offset");
_Static_assert(offsetof(IoBinHeader, crc32) == IO_BIN_CRC32_OFFSET, "CRC header offset");
_Static_assert(offsetof(IoBinHeader, reserved) == IO_BIN_RESERVED_OFFSET, "reserved header offset");
_Static_assert(sizeof(IoBinHeader) == IO_BIN_HEADER_SIZE, "binary header size");
_Static_assert(IO_BIN_PAYLOAD_OFFSET == IO_BIN_HEADER_SIZE, "binary payload offset");

static int overwrite_at(const char *path, long offset, const void *data, size_t size)
{
    FILE *file = fopen(path, "r+b");
    if (!file)
        return 0;
    int ok = fseek(file, offset, SEEK_SET) == 0 &&
             fwrite(data, 1, size, file) == size;
    if (fclose(file) != 0)
        ok = 0;
    return ok;
}

int main(void)
{
    char path[128];
    int length = snprintf(path, sizeof(path), "/tmp/bend-mem-io-bin-%ld.bin", (long)getpid());
    if (length < 0 || (size_t)length >= sizeof(path))
        return 1;

    const uint8_t payload[] = {0x10u, 0x20u, 0x30u, 0x40u};
    uint8_t actual[sizeof(payload)] = {0};
    uint64_t file_size = 0;
    uint64_t payload_size = 0;
    if (io_bin_write_file(path, payload, sizeof(payload), TEST_MAGIC, TEST_VERSION,
                          &file_size) != 0 ||
        file_size != IO_BIN_HEADER_SIZE + sizeof(payload) ||
        io_bin_read_file(path, actual, sizeof(actual), TEST_MAGIC, TEST_VERSION,
                         &payload_size) != 0 ||
        payload_size != sizeof(payload) ||
        memcmp(payload, actual, sizeof(payload)) != 0)
        return 1;

    uint8_t damaged = 0xffu;
    if (!overwrite_at(path, (long)IO_BIN_HEADER_SIZE, &damaged, sizeof(damaged)) ||
        io_bin_read_file(path, actual, sizeof(actual), TEST_MAGIC, TEST_VERSION,
                         &payload_size) != EBADMSG ||
        memcmp(payload, actual, sizeof(payload)) != 0)
        return 1;

    uint32_t bad_magic = 0u;
    if (!overwrite_at(path, (long)offsetof(IoBinHeader, magic), &bad_magic,
                      sizeof(bad_magic)) ||
        io_bin_read_file(path, actual, sizeof(actual), TEST_MAGIC, TEST_VERSION,
                         &payload_size) != EINVAL)
        return 1;

    remove(path);
    puts("io_bin tests passed");
    return 0;
}
