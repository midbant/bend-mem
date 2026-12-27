#include "io_bin.h"

#ifndef IO_BIN_NO_BEND_FFI
#include "arena_bridge.h"
#include "buffer_bridge.h"
#ifndef io_res
typedef uintptr_t Term;
typedef void *Env;
typedef struct IoWork { int code; const char *text; } IoWork;
extern Term io_res(Env, IoWork *, Term);
extern void io_eff(uint32_t, Term (*)(Env, Term *, IoWork *));
extern char *io_cstr(Env, Term, uint64_t *);
#endif
#ifndef CID
#define C_ID(x) 0
#define CID C_ID
#endif
#endif

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint32_t io_bin_crc32(const void *data, size_t size)
{
    const uint8_t *bytes = (const uint8_t *)data;
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < size; ++i) {
        crc ^= bytes[i];
        for (uint32_t bit = 0; bit < 8u; ++bit) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

static void io_bin_encode_u32(uint8_t *out, uint32_t value)
{
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
    out[2] = (uint8_t)(value >> 16);
    out[3] = (uint8_t)(value >> 24);
}

static uint32_t io_bin_decode_u32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] |
           ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) |
           ((uint32_t)bytes[3] << 24);
}

static void io_bin_encode_header(uint8_t out[IO_BIN_HEADER_SIZE],
                                 const IoBinHeader *header)
{
    io_bin_encode_u32(out, header->magic);
    io_bin_encode_u32(out + 4, header->version);
    for (uint32_t i = 0; i < 8u; ++i)
        out[8u + i] = (uint8_t)(header->size >> (i * 8u));
    io_bin_encode_u32(out + 16, header->crc32);
    io_bin_encode_u32(out + 20, header->reserved);
}

static void io_bin_decode_header(IoBinHeader *header,
                                 const uint8_t bytes[IO_BIN_HEADER_SIZE])
{
    header->magic = io_bin_decode_u32(bytes);
    header->version = io_bin_decode_u32(bytes + 4);
    header->size = 0;
    for (uint32_t i = 0; i < 8u; ++i)
        header->size |= (uint64_t)bytes[8u + i] << (i * 8u);
    header->crc32 = io_bin_decode_u32(bytes + 16);
    header->reserved = io_bin_decode_u32(bytes + 20);
}

int io_bin_write_file(const char *path, const void *data, size_t size,
                      uint32_t magic, uint32_t version, uint64_t *out_file_size)
{
    if (!path || (!data && size != 0) || !out_file_size ||
        size > UINT64_MAX - IO_BIN_HEADER_SIZE)
        return EINVAL;

    IoBinHeader header = {
        .magic = magic,
        .version = version,
        .size = (uint64_t)size,
        .crc32 = io_bin_crc32(data, size),
        .reserved = 0u
    };
    FILE *file = fopen(path, "wb");
    if (!file)
        return errno ? errno : EIO;
    uint8_t encoded_header[IO_BIN_HEADER_SIZE];
    io_bin_encode_header(encoded_header, &header);
    size_t header_written = fwrite(encoded_header, 1, sizeof(encoded_header), file);
    size_t data_written = size ? fwrite(data, 1, size, file) : 0;
    int close_code = fclose(file);
    if (header_written != sizeof(encoded_header) || data_written != size || close_code != 0)
        return EIO;
    *out_file_size = (uint64_t)IO_BIN_HEADER_SIZE + (uint64_t)size;
    return 0;
}

static int io_bin_read_file_impl(const char *path, void *data, size_t capacity,
                                 uint32_t magic, uint32_t version,
                                 uint64_t *out_size, int exact_size)
{
    if (!path || (!data && capacity != 0) || !out_size)
        return EINVAL;

    FILE *file = fopen(path, "rb");
    if (!file)
        return errno ? errno : EIO;

    uint8_t encoded_header[IO_BIN_HEADER_SIZE];
    IoBinHeader header;
    size_t header_read = fread(encoded_header, 1, sizeof(encoded_header), file);
    if (header_read != sizeof(encoded_header)) {
        fclose(file);
        return EINVAL;
    }
    io_bin_decode_header(&header, encoded_header);
    if (header.magic != magic ||
        header.version != version || header.size > (uint64_t)capacity ||
        (exact_size && header.size != (uint64_t)capacity) ||
        header.size > SIZE_MAX) {
        fclose(file);
        return EINVAL;
    }

    size_t size = (size_t)header.size;
    void *copy = size ? malloc(size) : NULL;
    if (size && !copy) {
        fclose(file);
        return ENOMEM;
    }
    size_t data_read = size ? fread(copy, 1, size, file) : 0;
    int trailing = fgetc(file);
    int close_code = fclose(file);
    if (data_read != size || trailing != EOF || close_code != 0) {
        free(copy);
        return EBADMSG;
    }
    if (io_bin_crc32(copy, size) != header.crc32) {
        free(copy);
        return EBADMSG;
    }
    if (size)
        memcpy(data, copy, size);
    free(copy);
    *out_size = header.size;
    return 0;
}

int io_bin_read_file(const char *path, void *data, size_t capacity,
                     uint32_t magic, uint32_t version, uint64_t *out_size)
{
    return io_bin_read_file_impl(path, data, capacity, magic, version, out_size, 0);
}

int io_bin_read_file_exact(const char *path, void *data, size_t size,
                           uint32_t magic, uint32_t version)
{
    uint64_t read_size = 0;
    return io_bin_read_file_impl(path, data, size, magic, version, &read_size, 1);
}

#ifndef IO_BIN_NO_BEND_FFI
static Term io_bin_result(Env env, IoWork *work, Term value, int code)
{
    work->code = code;
    work->text = NULL;
    return io_res(env, work, value);
}

static char *io_bin_path(Env env, Term path)
{
    uint64_t path_size = 0;
    return io_cstr(env, path, &path_size);
}

static int io_bin_file_read_into_arena(const char *path, uint32_t arena,
                                       uint32_t offset, uint32_t capacity,
                                       uint32_t *out_size)
{
    void *destination = NULL;
    uint32_t arena_used = 0;
    uint32_t arena_capacity = 0;
    int code = bend_arena_io_view(arena, offset, capacity, &destination, &arena_used,
                                  &arena_capacity);
    if (code != 0)
        return code;
    FILE *file = fopen(path, "rb");
    if (!file)
        return errno ? errno : EIO;
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return errno ? errno : EIO;
    }
    long file_size = ftell(file);
    if (file_size < 0 || (uint64_t)file_size > capacity) {
        fclose(file);
        return file_size < 0 ? (errno ? errno : EIO) : EOVERFLOW;
    }
    if (fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return errno ? errno : EIO;
    }
    size_t size = (size_t)file_size;
    void *copy = size ? malloc(size) : NULL;
    if (size && !copy) {
        fclose(file);
        return ENOMEM;
    }
    size_t read_size = size ? fread(copy, 1, size, file) : 0;
    int trailing = fgetc(file);
    int close_code = fclose(file);
    if (read_size != size || trailing != EOF || close_code != 0) {
        free(copy);
        return EBADMSG;
    }
    if (size)
        memcpy(destination, copy, size);
    free(copy);
    *out_size = (uint32_t)size;
    return 0;
}

Term io_bin_file_read_into_arena_run(Env env, Term *args, IoWork *work)
{
    char *path = io_bin_path(env, args[0]);
    if (!path)
        return io_bin_result(env, work, 0, ENOMEM);
    uint32_t read_size = 0;
    int code = io_bin_file_read_into_arena(path, (uint32_t)args[1],
                                            (uint32_t)args[2], (uint32_t)args[3],
                                            &read_size);
    free(path);
    return io_bin_result(env, work, code ? 0 : read_size, code);
}
static void __attribute__((constructor)) io_bin_file_read_into_arena_use(void)
{
    uint32_t id = CID(file_read_into_arena);
    if (id != UINT32_MAX)
        io_eff(id, io_bin_file_read_into_arena_run);
}

Term io_bin_file_write_buffer_run(Env env, Term *args, IoWork *work)
{
    char *path = io_bin_path(env, args[0]);
    if (!path)
        return io_bin_result(env, work, 0, ENOMEM);
    void *data = NULL;
    size_t size = 0;
    uint32_t stride = 0;
    int code = bend_buffer_view((uint32_t)args[1], &data, &size, &stride);
    if (!code && (!data || size == 0))
        code = EINVAL;
    if (!code) {
        FILE *file = fopen(path, "wb");
        if (!file)
            code = errno ? errno : EIO;
        else {
            size_t written = fwrite(data, 1, size, file);
            int close_code = fclose(file);
            if (written != size || close_code != 0)
                code = EIO;
        }
    }
    free(path);
    return io_bin_result(env, work, code ? 0 : (Term)size, code);
}
static void __attribute__((constructor)) io_bin_file_write_buffer_use(void)
{
    uint32_t id = CID(file_write_buffer);
    if (id != UINT32_MAX)
        io_eff(id, io_bin_file_write_buffer_run);
}

Term io_bin_binary_read_into_arena_run(Env env, Term *args, IoWork *work)
{
    char *path = io_bin_path(env, args[0]);
    if (!path)
        return io_bin_result(env, work, 0, ENOMEM);
    uint32_t arena = (uint32_t)args[1];
    uint32_t offset = (uint32_t)args[2];
    uint32_t capacity = (uint32_t)args[3];
    void *destination = NULL;
    uint32_t used = 0;
    uint32_t arena_capacity = 0;
    int code = bend_arena_io_view(arena, offset, capacity, &destination, &used, &arena_capacity);
    uint64_t size = 0;
    if (!code)
        code = io_bin_read_file(path, destination, capacity, (uint32_t)args[4],
                                (uint32_t)args[5], &size);
    free(path);
    return io_bin_result(env, work, code ? 0 : (Term)size, code);
}
static void __attribute__((constructor)) io_bin_binary_read_into_arena_use(void)
{
    uint32_t id = CID(binary_read_into_arena);
    if (id != UINT32_MAX)
        io_eff(id, io_bin_binary_read_into_arena_run);
}

Term io_bin_binary_write_buffer_run(Env env, Term *args, IoWork *work)
{
    char *path = io_bin_path(env, args[0]);
    if (!path)
        return io_bin_result(env, work, 0, ENOMEM);
    void *data = NULL;
    size_t size = 0;
    uint32_t stride = 0;
    int code = bend_buffer_view((uint32_t)args[1], &data, &size, &stride);
    uint64_t file_size = 0;
    if (!code && (!data || size == 0))
        code = EINVAL;
    if (!code)
        code = io_bin_write_file(path, data, size, (uint32_t)args[2],
                                 (uint32_t)args[3], &file_size);
    free(path);
    return io_bin_result(env, work, code ? 0 : (Term)file_size, code);
}
static void __attribute__((constructor)) io_bin_binary_write_buffer_use(void)
{
    uint32_t id = CID(binary_write_buffer);
    if (id != UINT32_MAX)
        io_eff(id, io_bin_binary_write_buffer_run);
}
#endif
