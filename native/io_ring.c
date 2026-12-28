#include <errno.h>
#include <stdint.h>
#include <string.h>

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
extern Term term_pak(uint32_t, uint32_t);
#endif

#ifndef CID
#define C_ID(x) 0
#define CID C_ID
#endif

#define IO_BIN_RING_SLOT_BITS 10u
#define IO_BIN_RING_SLOT_MASK ((1u << IO_BIN_RING_SLOT_BITS) - 1u)
#define IO_BIN_RING_GENERATION_MAX (UINT32_MAX >> IO_BIN_RING_SLOT_BITS)

static Term io_bin_result(Env env, IoWork *work, Term value, int code)
{
    work->code = code;
    work->text = NULL;
    return io_res(env, work, value);
}

typedef struct IoBinRing {
    uint32_t arena;
    uint32_t offset;
    uint32_t capacity;
    uint32_t item_size;
    uint32_t head;
    uint32_t tail;
    uint32_t count;
    uint32_t generation;
    int active;
    int retired;
} IoBinRing;

static IoBinRing io_bin_rings[BEND_MEM_HANDLE_CAPACITY];

static int io_bin_ring_lookup(uint32_t handle, IoBinRing **out_ring)
{
    uint32_t slot_code = handle & IO_BIN_RING_SLOT_MASK;
    uint32_t generation = handle >> IO_BIN_RING_SLOT_BITS;
    if (!slot_code || slot_code > BEND_MEM_HANDLE_CAPACITY || !generation)
        return EINVAL;
    IoBinRing *ring = &io_bin_rings[slot_code - 1u];
    if (!ring->active || ring->generation != generation)
        return EINVAL;
    *out_ring = ring;
    return 0;
}

static uint32_t io_bin_ring_advance(uint32_t index, uint32_t capacity)
{
    return index + 1u == capacity ? 0u : index + 1u;
}

Term io_bin_ring_create_run(Env env, Term *args, IoWork *work)
{
    uint32_t arena = (uint32_t)args[0];
    uint32_t capacity = (uint32_t)args[1];
    uint32_t item_size = (uint32_t)args[2];
    if (!capacity || !item_size)
        return io_bin_result(env, work, 0, EINVAL);
    if (capacity > UINT32_MAX / item_size)
        return io_bin_result(env, work, 0, EOVERFLOW);

    size_t slot = BEND_MEM_HANDLE_CAPACITY;
    for (size_t i = 0; i < BEND_MEM_HANDLE_CAPACITY; ++i) {
        if (!io_bin_rings[i].active && !io_bin_rings[i].retired) {
            slot = i;
            break;
        }
    }
    if (slot == BEND_MEM_HANDLE_CAPACITY)
        return io_bin_result(env, work, 0, ENOSPC);

    uint32_t offset = 0;
    void *storage = NULL;
    int code = bend_arena_io_reserve(arena, (size_t)capacity * item_size, 1u,
                                     &offset, &storage);
    if (code)
        return io_bin_result(env, work, 0, code);

    IoBinRing *ring = &io_bin_rings[slot];
    if (!ring->generation)
        ring->generation = 1u;
    ring->arena = arena;
    ring->offset = offset;
    ring->capacity = capacity;
    ring->item_size = item_size;
    ring->head = 0;
    ring->tail = 0;
    ring->count = 0;
    ring->active = 1;
    uint32_t handle = (ring->generation << IO_BIN_RING_SLOT_BITS) |
                      (uint32_t)(slot + 1u);
    return io_bin_result(env, work, (Term)handle, 0);
}
static void __attribute__((constructor)) io_bin_ring_create_use(void)
{
    uint32_t id = CID(ring_create);
    if (id != UINT32_MAX)
        io_eff(id, io_bin_ring_create_run);
}

Term io_bin_ring_write_run(Env env, Term *args, IoWork *work)
{
    IoBinRing *ring = NULL;
    int code = io_bin_ring_lookup((uint32_t)args[0], &ring);
    if (code)
        return io_bin_result(env, work, 0, code);
    if (ring->count == ring->capacity)
        return io_bin_result(env, work, 0, ENOSPC);

    void *source = NULL;
    size_t source_size = 0;
    uint32_t stride = 0;
    code = bend_buffer_view((uint32_t)args[1], &source, &source_size, &stride);
    if (code || !source || source_size != ring->item_size)
        return io_bin_result(env, work, 0, code ? code : EINVAL);

    uint32_t offset = ring->offset + ring->tail * ring->item_size;
    void *destination = NULL;
    uint32_t used = 0;
    uint32_t arena_capacity = 0;
    code = bend_arena_io_view(ring->arena, offset, ring->item_size,
                              &destination, &used, &arena_capacity);
    if (code)
        return io_bin_result(env, work, 0, code);
    memcpy(destination, source, ring->item_size);
    ring->tail = io_bin_ring_advance(ring->tail, ring->capacity);
    ring->count += 1u;
    return io_bin_result(env, work, term_pak(CID(Unit), 0), 0);
}
static void __attribute__((constructor)) io_bin_ring_write_use(void)
{
    uint32_t id = CID(ring_write);
    if (id != UINT32_MAX)
        io_eff(id, io_bin_ring_write_run);
}

Term io_bin_ring_read_run(Env env, Term *args, IoWork *work)
{
    IoBinRing *ring = NULL;
    int code = io_bin_ring_lookup((uint32_t)args[0], &ring);
    if (code)
        return io_bin_result(env, work, 0, code);
    if (!ring->count)
        return io_bin_result(env, work, 0, ENODATA);

    void *destination = NULL;
    size_t destination_size = 0;
    uint32_t stride = 0;
    code = bend_buffer_view((uint32_t)args[1], &destination, &destination_size, &stride);
    if (code || !destination || destination_size != ring->item_size)
        return io_bin_result(env, work, 0, code ? code : EINVAL);

    uint32_t offset = ring->offset + ring->head * ring->item_size;
    void *source = NULL;
    uint32_t used = 0;
    uint32_t arena_capacity = 0;
    code = bend_arena_io_view(ring->arena, offset, ring->item_size,
                              &source, &used, &arena_capacity);
    if (code)
        return io_bin_result(env, work, 0, code);
    memcpy(destination, source, ring->item_size);
    ring->head = io_bin_ring_advance(ring->head, ring->capacity);
    ring->count -= 1u;
    return io_bin_result(env, work, term_pak(CID(Unit), 0), 0);
}
static void __attribute__((constructor)) io_bin_ring_read_use(void)
{
    uint32_t id = CID(ring_read);
    if (id != UINT32_MAX)
        io_eff(id, io_bin_ring_read_run);
}

Term io_bin_ring_count_run(Env env, Term *args, IoWork *work)
{
    IoBinRing *ring = NULL;
    int code = io_bin_ring_lookup((uint32_t)args[0], &ring);
    return io_bin_result(env, work, code ? 0 : (Term)ring->count, code);
}
static void __attribute__((constructor)) io_bin_ring_count_use(void)
{
    uint32_t id = CID(ring_count);
    if (id != UINT32_MAX)
        io_eff(id, io_bin_ring_count_run);
}

Term io_bin_ring_destroy_run(Env env, Term *args, IoWork *work)
{
    IoBinRing *ring = NULL;
    int code = io_bin_ring_lookup((uint32_t)args[0], &ring);
    if (code)
        return io_bin_result(env, work, 0, code);
    ring->active = 0;
    if (ring->generation == IO_BIN_RING_GENERATION_MAX)
        ring->retired = 1;
    else
        ring->generation += 1u;
    return io_bin_result(env, work, term_pak(CID(Unit), 0), 0);
}
static void __attribute__((constructor)) io_bin_ring_destroy_use(void)
{
    uint32_t id = CID(ring_destroy);
    if (id != UINT32_MAX)
        io_eff(id, io_bin_ring_destroy_run);
}
#endif
