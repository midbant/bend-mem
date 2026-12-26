#include "buffer_bridge.h"
#include "gfx.h"

#include <errno.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef io_res
typedef uintptr_t Term;
typedef void *Env;
typedef struct IoWork { int code; const char *text; } IoWork;
extern char *io_cstr(Env, Term, uint64_t *);
#endif

typedef struct GpuSnapshotHeader {
    uint32_t magic;
    uint32_t version;
    uint64_t size;
    uint32_t crc32;
    uint32_t reserved;
} GpuSnapshotHeader;

#define GPU_SNAPSHOT_MAGIC 0x47505553u
#define GPU_SNAPSHOT_VERSION 1u

static Term gpu_snapshot_result(Env env, IoWork *work, Term value, int code)
{
    work->code = code;
    work->text = NULL;
    return io_res(env, work, value);
}

static uint32_t gpu_snapshot_crc32(const void *data, size_t size)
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

#ifdef CID(buffer_zero)
Term gpu_buffer_zero_run(Env env, Term *args, IoWork *work)
{
    void *data = NULL;
    size_t size = 0;
    uint32_t stride = 0;
    if (bend_buffer_view((uint32_t)args[0], &data, &size, &stride) != 0 || !data || size == 0)
        return gpu_snapshot_result(env, work, 0, EINVAL);
    memset(data, 0, size);
    return gpu_snapshot_result(env, work, (Term)size, 0);
}
static void __attribute__((constructor)) gpu_buffer_zero_use(void)
{
    uint32_t id = CID(buffer_zero);
    if (id != UINT32_MAX)
        io_eff(id, gpu_buffer_zero_run);
}
#endif

#ifdef CID(snapshot_save)
Term gpu_snapshot_save_run(Env env, Term *args, IoWork *work)
{
    int sync_code = gfx_sync_compute_buffer((uint32_t)args[0], (uint32_t)args[1], 1u);
    if (sync_code != 0)
        return gpu_snapshot_result(env, work, 0, sync_code);
    void *data = NULL;
    size_t size = 0;
    uint32_t stride = 0;
    if (bend_buffer_view((uint32_t)args[1], &data, &size, &stride) != 0 || !data || size == 0)
        return gpu_snapshot_result(env, work, 0, EINVAL);
    uint64_t path_size = 0;
    char *path = io_cstr(env, args[2], &path_size);
    if (!path)
        return gpu_snapshot_result(env, work, 0, ENOMEM);
    GpuSnapshotHeader header = {
        .magic = GPU_SNAPSHOT_MAGIC,
        .version = GPU_SNAPSHOT_VERSION,
        .size = (uint64_t)size,
        .crc32 = gpu_snapshot_crc32(data, size),
        .reserved = 0u
    };
    FILE *file = fopen(path, "wb");
    free(path);
    if (!file)
        return gpu_snapshot_result(env, work, 0, errno ? errno : EIO);
    size_t header_written = fwrite(&header, 1, sizeof(header), file);
    size_t data_written = fwrite(data, 1, size, file);
    int close_code = fclose(file);
    if (header_written != sizeof(header) || data_written != size || close_code != 0)
        return gpu_snapshot_result(env, work, 0, EIO);
    return gpu_snapshot_result(env, work, (Term)(sizeof(header) + size), 0);
}
static void __attribute__((constructor)) gpu_snapshot_save_use(void)
{
    uint32_t id = CID(snapshot_save);
    if (id != UINT32_MAX)
        io_eff(id, gpu_snapshot_save_run);
}
#endif

#ifdef CID(snapshot_load)
Term gpu_snapshot_load_run(Env env, Term *args, IoWork *work)
{
    void *data = NULL;
    size_t size = 0;
    uint32_t stride = 0;
    if (bend_buffer_view((uint32_t)args[1], &data, &size, &stride) != 0 || !data || size == 0)
        return gpu_snapshot_result(env, work, 0, EINVAL);
    uint64_t path_size = 0;
    char *path = io_cstr(env, args[2], &path_size);
    if (!path)
        return gpu_snapshot_result(env, work, 0, ENOMEM);
    FILE *file = fopen(path, "rb");
    free(path);
    if (!file)
        return gpu_snapshot_result(env, work, 0, errno ? errno : EIO);
    GpuSnapshotHeader header;
    size_t header_read = fread(&header, 1, sizeof(header), file);
    if (header_read != sizeof(header) ||
        header.magic != GPU_SNAPSHOT_MAGIC ||
        header.version != GPU_SNAPSHOT_VERSION ||
        header.size != (uint64_t)size) {
        fclose(file);
        return gpu_snapshot_result(env, work, 0, EINVAL);
    }
    void *copy = malloc(size);
    if (!copy) {
        fclose(file);
        return gpu_snapshot_result(env, work, 0, ENOMEM);
    }
    size_t data_read = fread(copy, 1, size, file);
    int trailing = fgetc(file);
    fclose(file);
    if (data_read != size || trailing != EOF || gpu_snapshot_crc32(copy, size) != header.crc32) {
        free(copy);
        return gpu_snapshot_result(env, work, 0, EBADMSG);
    }
    memcpy(data, copy, size);
    free(copy);
    int sync_code = gfx_sync_compute_buffer((uint32_t)args[0], (uint32_t)args[1], 0u);
    if (sync_code != 0)
        return gpu_snapshot_result(env, work, 0, sync_code);
    return gpu_snapshot_result(env, work, (Term)size, 0);
}
static void __attribute__((constructor)) gpu_snapshot_load_use(void)
{
    uint32_t id = CID(snapshot_load);
    if (id != UINT32_MAX)
        io_eff(id, gpu_snapshot_load_run);
}
#endif
