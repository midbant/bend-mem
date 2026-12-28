#include "io_bin.h"

#ifndef IO_BIN_NO_BEND_FFI
#include "arena_bridge.h"
#include "buffer_bridge.h"
#include "mem_handle.h"
#ifndef io_res
typedef uintptr_t Term;
typedef void *Env;
typedef struct IoWork { int code; const char *text; } IoWork;
extern Term io_res(Env, IoWork *, Term);
extern void io_eff(uint32_t, Term (*)(Env, Term *, IoWork *));
extern char *io_cstr(Env, Term, uint64_t *);
extern Term term_pak(uint32_t, uint32_t);
#endif
#ifndef CID
#define C_ID(x) 0
#define CID C_ID
#endif

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
