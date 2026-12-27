#include "buffer_bridge.h"
#include "gfx.h"
#include "io_bin.h"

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

#define GPU_SNAPSHOT_MAGIC 0x47505553u
#define GPU_SNAPSHOT_VERSION 1u

static Term gpu_snapshot_result(Env env, IoWork *work, Term value, int code)
{
    work->code = code;
    work->text = NULL;
    return io_res(env, work, value);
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
    uint64_t file_size = 0;
    int code = io_bin_write_file(path, data, size, GPU_SNAPSHOT_MAGIC,
                                 GPU_SNAPSHOT_VERSION, &file_size);
    free(path);
    return gpu_snapshot_result(env, work, code ? 0 : (Term)file_size, code);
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
    int code = io_bin_read_file_exact(path, data, size, GPU_SNAPSHOT_MAGIC,
                                      GPU_SNAPSHOT_VERSION);
    free(path);
    if (code)
        return gpu_snapshot_result(env, work, 0, code);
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
