#include <stdio.h>
#include "buffer_bridge.h"
#include "mem_handle.h"

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef io_res
#pragma clang diagnostic ignored "-Wextra-tokens"
typedef uintptr_t Term;
typedef void* Env;
typedef struct IoWork {
    int code;
    const char* text;
} IoWork;
#define C_ID(x) 0
#define CID C_ID
extern Term io_res(Env e, IoWork* w, Term value);
extern Term term_pak(uint32_t cid, uint32_t value);
extern void io_eff(uint32_t cid, Term (*run)(Env, Term*, IoWork*));
#endif

#define ECS_SLOT_BITS 11u
#define ECS_SLOT_MASK ((1u << ECS_SLOT_BITS) - 1u)
#define ECS_GENERATION_MAX (UINT32_MAX >> ECS_SLOT_BITS)
#define ECS_ENTITY_CAPACITY (ECS_SLOT_MASK + 1u)
#define ECS_MAX_WORLDS 16u
#define ECS_SNAPSHOT_SLOT_BITS 5u
#define ECS_SNAPSHOT_SLOT_MASK ((1u << ECS_SNAPSHOT_SLOT_BITS) - 1u)
#define ECS_SNAPSHOT_GENERATION_MAX (UINT32_MAX >> ECS_SNAPSHOT_SLOT_BITS)
#define ECS_MAX_SNAPSHOTS 16u
#define ECS_EVENT_CAPACITY 256u
#define ECS_SNAPSHOT_MAGIC UINT32_C(0x45435353)
#define ECS_SNAPSHOT_VERSION 1u

/* Handles use 11 low zero-based slot bits and 21 high generation bits. */
/* A nonzero generation keeps handle zero invalid while all 2048 slots remain addressable. */
/* Retired pending entities are flushed; max-generation slots become permanent tombstones. */
/* The world table is capped at 16 entries to bound static storage. */

typedef struct EcsEntitySlot {
    uint32_t generation;
    uint64_t component_mask;
    uint8_t active;
    uint8_t retired;
    uint64_t tag_mask;
} EcsEntitySlot;

typedef struct EcsWorld {
    EcsEntitySlot* entities;
    uint32_t generation;
    uint8_t active;
    uint8_t retired;
} EcsWorld;

static EcsWorld ecs_worlds[ECS_MAX_WORLDS];

typedef struct EcsEvent {
    uint32_t kind;
    uint32_t payload;
} EcsEvent;

static EcsEvent ecs_events[ECS_EVENT_CAPACITY];
static uint32_t ecs_event_count;
static uint32_t ecs_renderable_slots[ECS_ENTITY_CAPACITY];

typedef struct EcsSnapshot {
    uint32_t magic;
    uint32_t version;
    uint32_t world_id;
    uint32_t world_generation;
    uint32_t generation;
    uint8_t active;
    uint8_t retired;
    EcsEntitySlot entities[ECS_ENTITY_CAPACITY];
} EcsSnapshot;

static EcsSnapshot ecs_snapshots[ECS_MAX_SNAPSHOTS];

/* Snapshots copy only metadata: header plus 2048 entity slots; component data stays in Buffers. */
/* Snapshot handles use 5 low bits for slot+1 and 27 high bits for generation; zero is invalid. */
/* ECS_MAX_SNAPSHOTS is 16; max-generation retired entity slots remain permanent tombstones. */

static Term ecs_result(Env e, IoWork* w, Term value, int code)
{
    w->code = code;
    w->text = NULL;
    return io_res(e, w, value);
}

static uint32_t ecs_pack_handle(uint32_t slot, uint32_t generation)
{
    return (generation << ECS_SLOT_BITS) | slot;
}

static int ecs_decode_handle(uint32_t handle, uint32_t* slot, uint32_t* generation)
{
    uint32_t slot_code = handle & ECS_SLOT_MASK;
    uint32_t gen = handle >> ECS_SLOT_BITS;
    if (handle == 0 || gen == 0 || gen > ECS_GENERATION_MAX)
        return EINVAL;
    *slot = slot_code;
    *generation = gen;
    return 0;
}

static int ecs_lookup_world(uint32_t handle, EcsWorld** out_world)
{
    uint32_t slot = 0;
    uint32_t generation = 0;
    if (ecs_decode_handle(handle, &slot, &generation) != 0 ||
        slot >= ECS_MAX_WORLDS)
        return EINVAL;
    EcsWorld* world = &ecs_worlds[slot];
    if (!world->active || world->retired || world->generation != generation)
        return EINVAL;
    *out_world = world;
    return 0;
}

static int ecs_lookup_entity(EcsWorld* world, uint32_t handle,
                             EcsEntitySlot** out_entity, uint32_t* out_slot)
{
    uint32_t slot = 0;
    uint32_t generation = 0;
    if (ecs_decode_handle(handle, &slot, &generation) != 0 ||
        slot >= ECS_ENTITY_CAPACITY)
        return EINVAL;
    EcsEntitySlot* entity = &world->entities[slot];
    if (entity->generation != generation)
        return EINVAL;
    *out_entity = entity;
    if (out_slot != NULL)
        *out_slot = slot;
    return 0;
}

#ifdef CID(create_world)
Term ecs_create_world_run(Env e, Term* f, IoWork* w)
{
    (void)f;
    for (uint32_t i = 0; i < ECS_MAX_WORLDS; ++i) {
        EcsWorld* world = &ecs_worlds[i];
        if (!world->active && !world->retired) {
            EcsEntitySlot* entities = calloc(ECS_ENTITY_CAPACITY, sizeof(*entities));
            if (entities == NULL)
                return ecs_result(e, w, 0, ENOMEM);
            if (world->generation == 0)
                world->generation = 1;
            world->entities = entities;
            world->active = 1;
            return ecs_result(e, w, (Term)ecs_pack_handle(i, world->generation), 0);
        }
    }
    return ecs_result(e, w, 0, ENOSPC);
}
static void __attribute__((constructor)) ecs_create_world_use(void)
{
    io_eff(CID(create_world), ecs_create_world_run);
}
#endif

#ifdef CID(flush_world)
Term ecs_flush_world_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code != 0)
        return ecs_result(e, w, 0, code);
    for (uint32_t i = 0; i < ECS_ENTITY_CAPACITY; ++i) {
        EcsEntitySlot* entity = &world->entities[i];
        if (entity->active && entity->retired) {
            entity->active = 0;
            entity->component_mask = 0;
            entity->tag_mask = 0;
            if (entity->generation == ECS_GENERATION_MAX) {
                entity->retired = 1;
            } else {
                entity->retired = 0;
                entity->generation += 1;
            }
        }
    }
    return ecs_result(e, w, term_pak(CID(Unit), 0), 0);
}
static void __attribute__((constructor)) ecs_flush_world_use(void)
{
    io_eff(CID(flush_world), ecs_flush_world_run);
}
#endif

#ifdef CID(destroy_world)
Term ecs_destroy_world_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code != 0)
        return ecs_result(e, w, 0, code);
    free(world->entities);
    world->entities = NULL;
    world->active = 0;
    if (world->generation == ECS_GENERATION_MAX) {
        world->retired = 1;
    } else {
        world->generation += 1;
    }
    return ecs_result(e, w, term_pak(CID(Unit), 0), 0);
}
static void __attribute__((constructor)) ecs_destroy_world_use(void)
{
    io_eff(CID(destroy_world), ecs_destroy_world_run);
}
#endif

#ifdef CID(spawn)
Term ecs_spawn_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code != 0)
        return ecs_result(e, w, 0, code);
    for (uint32_t i = 0; i < ECS_ENTITY_CAPACITY; ++i) {
        EcsEntitySlot* entity = &world->entities[i];
        if (!entity->active && !entity->retired) {
            entity->active = 1;
            entity->retired = 0;
            entity->component_mask = 0;
            entity->tag_mask = 0;
            if (entity->generation == 0)
                entity->generation = 1;
            return ecs_result(e, w, (Term)ecs_pack_handle(i, entity->generation), 0);
        }
    }
    return ecs_result(e, w, 0, ENOSPC);
}
static void __attribute__((constructor)) ecs_spawn_use(void)
{
    io_eff(CID(spawn), ecs_spawn_run);
}
#endif

#ifdef CID(despawn)
Term ecs_despawn_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    EcsEntitySlot* entity = NULL;
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code == 0)
        code = ecs_lookup_entity(world, (uint32_t)f[1], &entity, NULL);
    if (code != 0 || !entity->active || entity->retired)
        return ecs_result(e, w, 0, EINVAL);
    entity->retired = 1;
    return ecs_result(e, w, term_pak(CID(Unit), 0), 0);
}
static void __attribute__((constructor)) ecs_despawn_use(void)
{
    io_eff(CID(despawn), ecs_despawn_run);
}
#endif

#ifdef CID(is_alive)
Term ecs_is_alive_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    EcsEntitySlot* entity = NULL;
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code == 0)
        code = ecs_lookup_entity(world, (uint32_t)f[1], &entity, NULL);
    if (code != 0)
        return ecs_result(e, w, 0, EINVAL);
    return ecs_result(e, w, (Term)(entity->active && !entity->retired), 0);
}
static void __attribute__((constructor)) ecs_is_alive_use(void)
{
    io_eff(CID(is_alive), ecs_is_alive_run);
}
#endif

#ifdef CID(slot)
Term ecs_slot_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    EcsEntitySlot* entity = NULL;
    uint32_t index = 0;
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code == 0)
        code = ecs_lookup_entity(world, (uint32_t)f[1], &entity, &index);
    if (code != 0 || !entity->active || entity->retired)
        return ecs_result(e, w, 0, EINVAL);
    return ecs_result(e, w, (Term)index, 0);
}
static void __attribute__((constructor)) ecs_slot_use(void)
{
    io_eff(CID(slot), ecs_slot_run);
}
#endif

#ifdef CID(attach)
Term ecs_attach_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    EcsEntitySlot* entity = NULL;
    uint32_t index = 0;
    uint32_t comp_id = (uint32_t)f[2];
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code == 0)
        code = ecs_lookup_entity(world, (uint32_t)f[1], &entity, &index);
    if (code != 0 || !entity->active || entity->retired || comp_id >= 64)
        return ecs_result(e, w, 0, EINVAL);
    entity->component_mask |= UINT64_C(1) << comp_id;
    return ecs_result(e, w, (Term)index, 0);
}
static void __attribute__((constructor)) ecs_attach_use(void)
{
    io_eff(CID(attach), ecs_attach_run);
}
#endif

#ifdef CID(detach)
Term ecs_detach_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    EcsEntitySlot* entity = NULL;
    uint32_t comp_id = (uint32_t)f[2];
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code == 0)
        code = ecs_lookup_entity(world, (uint32_t)f[1], &entity, NULL);
    if (code != 0 || !entity->active || entity->retired || comp_id >= 64)
        return ecs_result(e, w, 0, EINVAL);
    entity->component_mask &= ~(UINT64_C(1) << comp_id);
    return ecs_result(e, w, term_pak(CID(Unit), 0), 0);
}
static void __attribute__((constructor)) ecs_detach_use(void)
{
    io_eff(CID(detach), ecs_detach_run);
}
#endif

#ifdef CID(has)
Term ecs_has_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    EcsEntitySlot* entity = NULL;
    uint32_t comp_id = (uint32_t)f[2];
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code == 0)
        code = ecs_lookup_entity(world, (uint32_t)f[1], &entity, NULL);
    if (code != 0 || !entity->active || entity->retired || comp_id >= 64)
        return ecs_result(e, w, 0, EINVAL);
    return ecs_result(e, w, (Term)((entity->component_mask >> comp_id) & 1u), 0);
}
static void __attribute__((constructor)) ecs_has_use(void)
{
    io_eff(CID(has), ecs_has_run);
}
#endif

#ifdef CID(query_next)
Term ecs_query_next_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code != 0)
        return ecs_result(e, w, 0, code);
    uint32_t start_slot = (uint32_t)f[1];
    if (start_slot >= ECS_ENTITY_CAPACITY)
        return ecs_result(e, w, (Term)UINT32_MAX, 0);
    uint64_t required = ((uint64_t)(uint32_t)f[3] << 32) | (uint32_t)f[2];
    uint64_t excluded = ((uint64_t)(uint32_t)f[5] << 32) | (uint32_t)f[4];
    for (uint32_t i = start_slot; i < ECS_ENTITY_CAPACITY; ++i) {
        EcsEntitySlot* entity = &world->entities[i];
        if (entity->active && !entity->retired &&
            (entity->component_mask & required) == required &&
            (entity->component_mask & excluded) == 0)
            return ecs_result(e, w, (Term)i, 0);
    }
    return ecs_result(e, w, (Term)UINT32_MAX, 0);
}
static void __attribute__((constructor)) ecs_query_next_use(void)
{
    io_eff(CID(query_next), ecs_query_next_run);
}

#endif

#ifdef CID(query_tags)
Term ecs_query_tags_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code != 0)
        return ecs_result(e, w, 0, code);
    uint32_t start_slot = (uint32_t)f[1];
    if (start_slot >= ECS_ENTITY_CAPACITY)
        return ecs_result(e, w, (Term)UINT32_MAX, 0);
    uint64_t required = ((uint64_t)(uint32_t)f[3] << 32) | (uint32_t)f[2];
    uint64_t excluded = ((uint64_t)(uint32_t)f[5] << 32) | (uint32_t)f[4];
    for (uint32_t i = start_slot; i < ECS_ENTITY_CAPACITY; ++i) {
        EcsEntitySlot* entity = &world->entities[i];
        if (entity->active && !entity->retired &&
            (entity->tag_mask & required) == required &&
            (entity->tag_mask & excluded) == 0)
            return ecs_result(e, w, (Term)i, 0);
    }
    return ecs_result(e, w, (Term)UINT32_MAX, 0);
}
static void __attribute__((constructor)) ecs_query_tags_use(void)
{
    io_eff(CID(query_tags), ecs_query_tags_run);
}
#endif

#ifdef CID(set_tags)
Term ecs_set_tags_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    EcsEntitySlot* entity = NULL;
    uint32_t index = 0;
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code == 0)
        code = ecs_lookup_entity(world, (uint32_t)f[1], &entity, &index);
    if (code != 0 || !entity->active || entity->retired)
        return ecs_result(e, w, 0, EINVAL);
    entity->tag_mask = ((uint64_t)(uint32_t)f[3] << 32) | (uint32_t)f[2];
    return ecs_result(e, w, (Term)index, 0);
}
static void __attribute__((constructor)) ecs_set_tags_use(void)
{
    io_eff(CID(set_tags), ecs_set_tags_run);
}
#endif

#ifdef CID(sort_renderables)
Term ecs_sort_renderables_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code != 0)
        return ecs_result(e, w, 0, code);
    uint32_t count = 0;
    for (uint32_t i = 0; i < ECS_ENTITY_CAPACITY; ++i) {
        EcsEntitySlot* entity = &world->entities[i];
        if (entity->active && !entity->retired)
            ecs_renderable_slots[count++] = i;
    }
    for (uint32_t i = 1; i < count; ++i) {
        uint32_t slot = ecs_renderable_slots[i];
        uint64_t mask = world->entities[slot].tag_mask;
        uint32_t j = i;
        while (j > 0) {
            uint32_t prev = ecs_renderable_slots[j - 1u];
            uint64_t prev_mask = world->entities[prev].tag_mask;
            if (prev_mask < mask || (prev_mask == mask && prev < slot))
                break;
            ecs_renderable_slots[j] = prev;
            --j;
        }
        ecs_renderable_slots[j] = slot;
    }
    return ecs_result(e, w, (Term)count, 0);
}
static void __attribute__((constructor)) ecs_sort_renderables_use(void)
{
    io_eff(CID(sort_renderables), ecs_sort_renderables_run);
}
#endif

#ifdef CID(emit_event)
Term ecs_emit_event_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code != 0)
        return ecs_result(e, w, 0, code);
    if (ecs_event_count >= ECS_EVENT_CAPACITY)
        return ecs_result(e, w, 0, ENOSPC);
    ecs_events[ecs_event_count].kind = (uint32_t)f[1];
    ecs_events[ecs_event_count].payload = (uint32_t)f[2];
    ecs_event_count += 1u;
    return ecs_result(e, w, 1, 0);
}
static void __attribute__((constructor)) ecs_emit_event_use(void)
{
    io_eff(CID(emit_event), ecs_emit_event_run);
}
#endif

#ifdef CID(read_events)
Term ecs_read_events_run(Env e, Term* f, IoWork* w)
{
    uint32_t index = (uint32_t)f[0];
    if (index >= ecs_event_count)
        return ecs_result(e, w, (Term)UINT32_MAX, 0);
    uint32_t payload = ecs_events[index].payload;
    if ((uint32_t)f[1] != 0)
        ecs_event_count = 0;
    return ecs_result(e, w, (Term)payload, 0);
}
static void __attribute__((constructor)) ecs_read_events_use(void)
{
    io_eff(CID(read_events), ecs_read_events_run);
}
#endif

#ifdef CID(world_snapshot)
Term ecs_world_snapshot_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    uint32_t world_handle = (uint32_t)f[0];
    uint32_t world_slot = world_handle & ECS_SLOT_MASK;
    int code = ecs_lookup_world(world_handle, &world);
    if (code != 0)
        return ecs_result(e, w, 0, code);
    for (uint32_t i = 0; i < ECS_MAX_SNAPSHOTS; ++i) {
        EcsSnapshot* snapshot = &ecs_snapshots[i];
        if (!snapshot->active && !snapshot->retired) {
            if (snapshot->generation == 0)
                snapshot->generation = 1;
            snapshot->magic = ECS_SNAPSHOT_MAGIC;
            snapshot->version = ECS_SNAPSHOT_VERSION;
            snapshot->world_id = world_slot;
            snapshot->world_generation = world->generation;
            memcpy(snapshot->entities, world->entities, sizeof(EcsEntitySlot) * ECS_ENTITY_CAPACITY);
            snapshot->active = 1;
            uint32_t handle = (snapshot->generation << ECS_SNAPSHOT_SLOT_BITS) | (i + 1u);
            return ecs_result(e, w, (Term)handle, 0);
        }
    }
    return ecs_result(e, w, 0, ENOSPC);
}
static void __attribute__((constructor)) ecs_world_snapshot_use(void) { io_eff(CID(world_snapshot), ecs_world_snapshot_run); }
#endif

#ifdef CID(world_restore)
Term ecs_world_restore_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    uint32_t world_handle = (uint32_t)f[0];
    uint32_t snapshot_handle = (uint32_t)f[1];
    uint32_t slot_code = snapshot_handle & ECS_SNAPSHOT_SLOT_MASK;
    uint32_t generation = snapshot_handle >> ECS_SNAPSHOT_SLOT_BITS;
    if (snapshot_handle == 0 || slot_code == 0 || slot_code > ECS_MAX_SNAPSHOTS || generation == 0)
        return ecs_result(e, w, 0, EINVAL);
    EcsSnapshot* snapshot = &ecs_snapshots[slot_code - 1u];
    if (!snapshot->active || snapshot->generation != generation || snapshot->magic != ECS_SNAPSHOT_MAGIC || snapshot->version != ECS_SNAPSHOT_VERSION)
        return ecs_result(e, w, 0, EINVAL);
    int code = ecs_lookup_world(world_handle, &world);
    if (code != 0 || snapshot->world_id != (world_handle & ECS_SLOT_MASK) || snapshot->world_generation != world->generation)
        return ecs_result(e, w, 0, EINVAL);
    memcpy(world->entities, snapshot->entities, sizeof(EcsEntitySlot) * ECS_ENTITY_CAPACITY);
    ecs_event_count = 0;
    return ecs_result(e, w, term_pak(CID(Unit), 0), 0);
}
static void __attribute__((constructor)) ecs_world_restore_use(void) { io_eff(CID(world_restore), ecs_world_restore_run); }
#endif

#ifdef CID(snapshot_destroy)
Term ecs_snapshot_destroy_run(Env e, Term* f, IoWork* w)
{
    uint32_t handle = (uint32_t)f[0];
    uint32_t slot_code = handle & ECS_SNAPSHOT_SLOT_MASK;
    uint32_t generation = handle >> ECS_SNAPSHOT_SLOT_BITS;
    if (handle == 0 || slot_code == 0 || slot_code > ECS_MAX_SNAPSHOTS || generation == 0)
        return ecs_result(e, w, 0, EINVAL);
    EcsSnapshot* snapshot = &ecs_snapshots[slot_code - 1u];
    if (!snapshot->active || snapshot->generation != generation || snapshot->magic != ECS_SNAPSHOT_MAGIC || snapshot->version != ECS_SNAPSHOT_VERSION)
        return ecs_result(e, w, 0, EINVAL);
    snapshot->active = 0;
    snapshot->magic = 0;
    snapshot->version = 0;
    if (snapshot->generation == ECS_SNAPSHOT_GENERATION_MAX)
        snapshot->retired = 1;
    else
        snapshot->generation += 1;
    return ecs_result(e, w, term_pak(CID(Unit), 0), 0);
}
static void __attribute__((constructor)) ecs_snapshot_destroy_use(void) { io_eff(CID(snapshot_destroy), ecs_snapshot_destroy_run); }
#endif
#ifndef ECS_SNAPSHOT_MAGIC
#define ECS_SNAPSHOT_MAGIC 0x45435353u
#define ECS_SNAPSHOT_VERSION 1u
#endif

typedef struct EcsSnapshotHeader {
    uint32_t magic;
    uint32_t version;
    uint32_t world_generation;
    uint32_t entity_capacity;
    uint32_t crc32;
} EcsSnapshotHeader;

static uint32_t ecs_crc32_update(uint32_t crc, const void* data, size_t len)
{
    const uint8_t* bytes = (const uint8_t*)data;
    crc = ~crc;
    for (size_t i = 0; i < len; ++i) {
        crc ^= bytes[i];
        for (int b = 0; b < 8; ++b) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

static uint32_t ecs_snapshot_compute_crc(const EcsSnapshotHeader* hdr, const EcsEntitySlot* slots)
{
    EcsSnapshotHeader copy = *hdr;
    copy.crc32 = 0u;
    uint32_t crc = ecs_crc32_update(0u, &copy, sizeof(copy));
    crc = ecs_crc32_update(crc, slots, sizeof(EcsEntitySlot) * ECS_ENTITY_CAPACITY);
    return crc;
}

#ifdef CID(snapshot_save)
Term ecs_snapshot_save_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code != 0 || !world || !world->entities)
        return ecs_result(e, w, 0, code != 0 ? code : EINVAL);

    char path[256];
    snprintf(path, sizeof(path), "build/ecs_snap_%u.bin", (uint32_t)f[1]);

    FILE* fp = fopen(path, "wb");
    if (!fp)
        return ecs_result(e, w, 0, errno ? errno : EIO);

    EcsSnapshotHeader hdr;
    hdr.magic = ECS_SNAPSHOT_MAGIC;
    hdr.version = ECS_SNAPSHOT_VERSION;
    hdr.world_generation = world->generation;
    hdr.entity_capacity = ECS_ENTITY_CAPACITY;
    hdr.crc32 = ecs_snapshot_compute_crc(&hdr, world->entities);

    size_t n_hdr = fwrite(&hdr, 1, sizeof(hdr), fp);
    size_t n_slots = fwrite(world->entities, sizeof(EcsEntitySlot), ECS_ENTITY_CAPACITY, fp);
    int close_rc = fclose(fp);

    if (n_hdr != sizeof(hdr) || n_slots != ECS_ENTITY_CAPACITY || close_rc != 0)
        return ecs_result(e, w, 0, EIO);

    return ecs_result(e, w, (Term)(n_hdr + n_slots * sizeof(EcsEntitySlot)), 0);
}
static void __attribute__((constructor)) ecs_snapshot_save_use(void)
{
    io_eff(CID(snapshot_save), ecs_snapshot_save_run);
}
#endif

#ifdef CID(snapshot_load)
Term ecs_snapshot_load_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code != 0 || !world || !world->entities)
        return ecs_result(e, w, 0, code != 0 ? code : EINVAL);

    char path[256];
    snprintf(path, sizeof(path), "build/ecs_snap_%u.bin", (uint32_t)f[1]);

    FILE* fp = fopen(path, "rb");
    if (!fp)
        return ecs_result(e, w, 0, errno ? errno : EIO);

    EcsSnapshotHeader hdr;
    EcsEntitySlot* slots = malloc(sizeof(EcsEntitySlot) * ECS_ENTITY_CAPACITY);
    if (!slots) {
        fclose(fp);
        return ecs_result(e, w, 0, ENOMEM);
    }

    size_t n_hdr = fread(&hdr, 1, sizeof(hdr), fp);
    size_t n_slots = fread(slots, sizeof(EcsEntitySlot), ECS_ENTITY_CAPACITY, fp);
    fclose(fp);

    if (n_hdr != sizeof(hdr) || n_slots != ECS_ENTITY_CAPACITY) {
        free(slots);
        return ecs_result(e, w, 0, EIO);
    }
    if (hdr.magic != ECS_SNAPSHOT_MAGIC ||
        hdr.version != ECS_SNAPSHOT_VERSION ||
        hdr.entity_capacity != ECS_ENTITY_CAPACITY ||
        hdr.world_generation != world->generation) {
        free(slots);
        return ecs_result(e, w, 0, EINVAL);
    }
    if (ecs_snapshot_compute_crc(&hdr, slots) != hdr.crc32) {
        free(slots);
        return ecs_result(e, w, 0, EBADMSG);
    }

    memcpy(world->entities, slots, sizeof(EcsEntitySlot) * ECS_ENTITY_CAPACITY);
    memset(ecs_events, 0, sizeof(ecs_events));
    ecs_event_count = 0u;
    free(slots);
    return ecs_result(e, w, (Term)n_slots, 0);
}
static void __attribute__((constructor)) ecs_snapshot_load_use(void)
{
    io_eff(CID(snapshot_load), ecs_snapshot_load_run);
}
#endif
#ifndef ECS_BATCH_QUERY_MAX
#define ECS_BATCH_QUERY_MAX 1024u
#endif

_Static_assert((ECS_BATCH_QUERY_MAX * sizeof(uint32_t)) % 64u == 0u, "batch buf must be 64-byte aligned");
_Alignas(64) static uint32_t ecs_batch_query_buf[ECS_BATCH_QUERY_MAX];
static uint32_t ecs_batch_query_len;

#ifdef CID(batch_query_tags)
Term ecs_batch_query_tags_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code != 0 || !world || !world->entities)
        return ecs_result(e, w, 0, code != 0 ? code : EINVAL);

    uint32_t start_slot = (uint32_t)f[1];
    uint64_t req_mask = ((uint64_t)(uint32_t)f[3] << 32) | (uint64_t)(uint32_t)f[2];
    uint64_t exc_mask = ((uint64_t)(uint32_t)f[5] << 32) | (uint64_t)(uint32_t)f[4];
    uint32_t max_out = (uint32_t)f[6];
    if (max_out > ECS_BATCH_QUERY_MAX)
        max_out = ECS_BATCH_QUERY_MAX;

    uint32_t matched = 0u;
    for (uint32_t i = start_slot; i < ECS_ENTITY_CAPACITY && matched < max_out; ++i) {
        const EcsEntitySlot* slot = &world->entities[i];
        if (!slot->active || slot->retired)
            continue;
        if ((slot->tag_mask & req_mask) != req_mask)
            continue;
        if ((slot->tag_mask & exc_mask) != 0u)
            continue;
        ecs_batch_query_buf[matched++] = i;
    }
    ecs_batch_query_len = matched;
    return ecs_result(e, w, (Term)matched, 0);
}
static void __attribute__((constructor)) ecs_batch_query_tags_use(void)
{
    io_eff(CID(batch_query_tags), ecs_batch_query_tags_run);
}
#endif

#ifdef CID(batch_set_tags)
Term ecs_batch_set_tags_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code != 0 || !world || !world->entities)
        return ecs_result(e, w, 0, code != 0 ? code : EINVAL);

    uint32_t start_slot = (uint32_t)f[1];
    uint32_t count = (uint32_t)f[2];
    uint64_t tags = ((uint64_t)(uint32_t)f[4] << 32) | (uint64_t)(uint32_t)f[3];

    if (start_slot >= ECS_ENTITY_CAPACITY)
        return ecs_result(e, w, 0, EINVAL);

    uint32_t end_slot = start_slot + count;
    if (end_slot < start_slot || end_slot > ECS_ENTITY_CAPACITY)
        end_slot = ECS_ENTITY_CAPACITY;

    uint32_t updated = 0u;
    for (uint32_t i = start_slot; i < end_slot; ++i) {
        EcsEntitySlot* slot = &world->entities[i];
        if (!slot->active || slot->retired)
            continue;
        slot->tag_mask = tags;
        updated += 1u;
    }
    return ecs_result(e, w, (Term)updated, 0);
}
static void __attribute__((constructor)) ecs_batch_set_tags_use(void)
{
    io_eff(CID(batch_set_tags), ecs_batch_set_tags_run);
}
#endif

#ifdef CID(batch_integrate)
Term ecs_batch_integrate_run(Env e, Term* f, IoWork* w)
{
    EcsWorld* world = NULL;
    int code = ecs_lookup_world((uint32_t)f[0], &world);
    if (code != 0 || !world || !world->entities)
        return ecs_result(e, w, 0, code != 0 ? code : EINVAL);

    uint32_t count = (uint32_t)f[3];
    if (count == 0u || (size_t)count > SIZE_MAX / sizeof(float))
        return ecs_result(e, w, 0, EINVAL);

    void* pos_ptr = NULL;
    void* vel_ptr = NULL;
    size_t pos_size = 0u;
    size_t vel_size = 0u;
    uint32_t pos_stride = 0u;
    uint32_t vel_stride = 0u;
    if (bend_buffer_view((uint32_t)f[1], &pos_ptr, &pos_size, &pos_stride) != 0 ||
        bend_buffer_view((uint32_t)f[2], &vel_ptr, &vel_size, &vel_stride) != 0 ||
        !pos_ptr || !vel_ptr || pos_stride != sizeof(float) ||
        vel_stride != sizeof(float) ||
        pos_size / sizeof(float) < count ||
        vel_size / sizeof(float) < count)
        return ecs_result(e, w, 0, EINVAL);

    uint32_t dt_bits = (uint32_t)f[4];
    float dt = 0.0f;
    memcpy(&dt, &dt_bits, sizeof(dt));
    float* pos = (float*)pos_ptr;
    const float* vel = (const float*)vel_ptr;

#pragma clang loop vectorize(enable) interleave(enable)
    for (uint32_t i = 0; i < count; ++i)
        pos[i] += vel[i] * dt;

    return ecs_result(e, w, (Term)count, 0);
}
static void __attribute__((constructor)) ecs_batch_integrate_use(void)
{
    io_eff(CID(batch_integrate), ecs_batch_integrate_run);
}
#endif
#ifndef ECS_SPATIAL_BUCKETS
#define ECS_SPATIAL_BUCKETS 1024u
#endif
#ifndef ECS_SPATIAL_CELL_CAP
#define ECS_SPATIAL_CELL_CAP 16u
#endif

typedef struct EcsSpatialCell {
    uint32_t count;
    uint32_t slots[ECS_SPATIAL_CELL_CAP];
} EcsSpatialCell;

_Alignas(64) static EcsSpatialCell ecs_spatial_grid[ECS_SPATIAL_BUCKETS];

static uint32_t ecs_spatial_hash(int32_t cx, int32_t cy, int32_t cz)
{
    uint32_t h = (uint32_t)cx * 73856093u ^ (uint32_t)cy * 19349663u ^ (uint32_t)cz * 83492791u;
    return h & (ECS_SPATIAL_BUCKETS - 1u);
}

#ifdef CID(spatial_grid_clear)
Term ecs_spatial_grid_clear_run(Env e, Term* f, IoWork* w)
{
    (void)f;
    memset(ecs_spatial_grid, 0, sizeof(ecs_spatial_grid));
    return ecs_result(e, w, term_pak(CID(Unit), 0), 0);
}
static void __attribute__((constructor)) ecs_spatial_grid_clear_use(void)
{
    io_eff(CID(spatial_grid_clear), ecs_spatial_grid_clear_run);
}
#endif

#ifdef CID(spatial_grid_insert)
Term ecs_spatial_grid_insert_run(Env e, Term* f, IoWork* w)
{
    uint32_t slot = (uint32_t)f[0];
    uint32_t bucket = ecs_spatial_hash((int32_t)(uint32_t)f[1], (int32_t)(uint32_t)f[2], (int32_t)(uint32_t)f[3]);
    EcsSpatialCell* cell = &ecs_spatial_grid[bucket];
    if (cell->count >= ECS_SPATIAL_CELL_CAP)
        return ecs_result(e, w, 0, ENOSPC);
    cell->slots[cell->count++] = slot;
    return ecs_result(e, w, (Term)cell->count, 0);
}
static void __attribute__((constructor)) ecs_spatial_grid_insert_use(void)
{
    io_eff(CID(spatial_grid_insert), ecs_spatial_grid_insert_run);
}
#endif

#ifdef CID(spatial_grid_query)
Term ecs_spatial_grid_query_run(Env e, Term* f, IoWork* w)
{
    uint32_t bucket = ecs_spatial_hash((int32_t)(uint32_t)f[0], (int32_t)(uint32_t)f[1], (int32_t)(uint32_t)f[2]);
    uint32_t idx = (uint32_t)f[3];
    const EcsSpatialCell* cell = &ecs_spatial_grid[bucket];
    if (idx >= cell->count)
        return ecs_result(e, w, (Term)UINT32_MAX, 0);
    return ecs_result(e, w, (Term)cell->slots[idx], 0);
}
static void __attribute__((constructor)) ecs_spatial_grid_query_use(void)
{
    io_eff(CID(spatial_grid_query), ecs_spatial_grid_query_run);
}
#endif
