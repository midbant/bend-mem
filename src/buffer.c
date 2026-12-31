#include "mem_handle.h"

#include <errno.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <string.h>

#define BUFFER_SLOT_BITS 11u
#define BUFFER_SLOT_MASK ((1u << BUFFER_SLOT_BITS) - 1u)
#define BUFFER_GENERATION_MAX (UINT32_MAX >> BUFFER_SLOT_BITS)

typedef struct BufferEntry {
    BendMemHandle memory;
    uint32_t components;
    uint32_t generation;
    uint32_t kind;
    int active;
    int retired;
} BufferEntry;

static BufferEntry buffer_table[BEND_MEM_HANDLE_CAPACITY];

static Term buffer_result(Env e, IoWork* w, Term value, int code)
{
    w->code = code;
    w->text = NULL;
    return io_res(e, w, value);
}

static int buffer_lookup(uint32_t handle, BufferEntry** out)
{
    uint32_t slot = handle & BUFFER_SLOT_MASK;
    uint32_t generation = handle >> BUFFER_SLOT_BITS;
    if (slot == 0 || slot > BEND_MEM_HANDLE_CAPACITY || generation == 0)
        return EINVAL;
    BufferEntry* entry = &buffer_table[slot - 1];
    if (!entry->active || entry->generation != generation)
        return EINVAL;
    *out = entry;
    return 0;
}

static uint32_t buffer_width(uint32_t kind)
{
    switch (kind) {
        case 0: return 1;
        case 1: return 1;
        case 2: return 3;
        case 3: return 16;
        case 4: return 2;
        default: return 0;
    }
}

#ifdef CID(create)
Term buffer_create_run(Env e, Term* f, IoWork* w)
{
    uint32_t kind = 0;
    if (f[0] == term_pak(CID(BufferU32), 0))
        kind = 0;
    else if (f[0] == term_pak(CID(BufferF32), 0))
        kind = 1;
    else if (f[0] == term_pak(CID(BufferVec3), 0))
        kind = 2;
    else if (f[0] == term_pak(CID(BufferMat4), 0))
        kind = 3;
    else if (f[0] == term_pak(CID(BufferUVec2), 0))
        kind = 4;
    else
        return buffer_result(e, w, 0, EINVAL);
    uint32_t count = (uint32_t)f[1];
    uint32_t width = buffer_width(kind);
    if (width == 0 || count == 0 || count > UINT32_MAX / width)
        return buffer_result(e, w, 0, EINVAL);
    uint32_t components = count * width;
    if ((size_t)components > SIZE_MAX / sizeof(uint32_t))
        return buffer_result(e, w, 0, EOVERFLOW);
    size_t slot = BEND_MEM_HANDLE_CAPACITY;
    for (size_t i = 0; i < BEND_MEM_HANDLE_CAPACITY; ++i) {
        if (!buffer_table[i].active && !buffer_table[i].retired) {
            slot = i;
            break;
        }
    }
    if (slot == BEND_MEM_HANDLE_CAPACITY)
        return buffer_result(e, w, 0, ENOMEM);
    BendMemHandle memory = 0;
    BendMemStatus status = bend_mem_handle_alloc((size_t)components * sizeof(uint32_t), &memory);
    if (status != BEND_MEM_OK)
        return buffer_result(e, w, 0, status == BEND_MEM_ERR_OUT_OF_MEMORY ? ENOMEM : EINVAL);
    BufferEntry* entry = &buffer_table[slot];
    if (entry->generation == 0)
        entry->generation = 1;
    entry->memory = memory;
    entry->components = components;
    entry->kind = kind;
    entry->active = 1;
    uint32_t handle = (entry->generation << BUFFER_SLOT_BITS) | (uint32_t)(slot + 1);
    return buffer_result(e, w, (Term)handle, 0);
}
static void __attribute__((constructor)) buffer_create_use(void) { io_eff(CID(create), buffer_create_run); }
#endif

#ifdef CID(read_word)
Term buffer_read_word_run(Env e, Term* f, IoWork* w)
{
    BufferEntry* entry = NULL;
    int code = buffer_lookup((uint32_t)f[0], &entry);
    uint32_t index = (uint32_t)f[1];
    if (code != 0)
        return buffer_result(e, w, 0, code);
    if (index >= entry->components)
        return buffer_result(e, w, 0, EINVAL);
    uint32_t value = 0;
    BendMemStatus status = bend_mem_handle_read(entry->memory, (size_t)index * sizeof(value), &value, sizeof(value));
    if (status != BEND_MEM_OK)
        return buffer_result(e, w, 0, EIO);
    return buffer_result(e, w, (Term)value, 0);
}
static void __attribute__((constructor)) buffer_read_word_use(void) { io_eff(CID(read_word), buffer_read_word_run); }
#endif

#ifdef CID(write_word)
Term buffer_write_word_run(Env e, Term* f, IoWork* w)
{
    BufferEntry* entry = NULL;
    int code = buffer_lookup((uint32_t)f[0], &entry);
    uint32_t index = (uint32_t)f[1];
    uint32_t value = (uint32_t)f[2];
    if (code != 0)
        return buffer_result(e, w, 0, code);
    if (index >= entry->components)
        return buffer_result(e, w, 0, EINVAL);
    BendMemStatus status = bend_mem_handle_write(entry->memory, (size_t)index * sizeof(value), &value, sizeof(value));
    if (status != BEND_MEM_OK)
        return buffer_result(e, w, 0, EIO);
    return buffer_result(e, w, term_pak(CID(Unit), 0), 0);
}
static void __attribute__((constructor)) buffer_write_word_use(void) { io_eff(CID(write_word), buffer_write_word_run); }
#endif

#ifdef CID(read_f32)
Term buffer_read_f32_run(Env e, Term* f, IoWork* w)
{
    BufferEntry* entry = NULL;
    int code = buffer_lookup((uint32_t)f[0], &entry);
    uint32_t index = (uint32_t)f[1];
    if (code != 0)
        return buffer_result(e, w, 0, code);
    if (entry->kind != 1 || index >= entry->components)
        return buffer_result(e, w, 0, EINVAL);
    uint32_t value = 0;
    BendMemStatus status = bend_mem_handle_read(entry->memory, (size_t)index * sizeof(value), &value, sizeof(value));
    if (status != BEND_MEM_OK)
        return buffer_result(e, w, 0, EIO);
    return buffer_result(e, w, (Term)value, 0);
}
static void __attribute__((constructor)) buffer_read_f32_use(void) { io_eff(CID(read_f32), buffer_read_f32_run); }
#endif

#ifdef CID(write_f32)
Term buffer_write_f32_run(Env e, Term* f, IoWork* w)
{
    BufferEntry* entry = NULL;
    int code = buffer_lookup((uint32_t)f[0], &entry);
    uint32_t index = (uint32_t)f[1];
    uint32_t value = (uint32_t)f[2];
    if (code != 0)
        return buffer_result(e, w, 0, code);
    if (entry->kind != 1 || index >= entry->components)
        return buffer_result(e, w, 0, EINVAL);
    BendMemStatus status = bend_mem_handle_write(entry->memory, (size_t)index * sizeof(value), &value, sizeof(value));
    if (status != BEND_MEM_OK)
        return buffer_result(e, w, 0, EIO);
    return buffer_result(e, w, term_pak(CID(Unit), 0), 0);
}
static void __attribute__((constructor)) buffer_write_f32_use(void) { io_eff(CID(write_f32), buffer_write_f32_run); }
#endif

#ifdef CID(read_vec3_component)
Term buffer_read_vec3_component_run(Env e, Term* f, IoWork* w)
{
    BufferEntry* entry = NULL;
    int code = buffer_lookup((uint32_t)f[0], &entry);
    uint32_t element = (uint32_t)f[1];
    uint32_t component = (uint32_t)f[2];
    if (code != 0)
        return buffer_result(e, w, 0, code);
    if (entry->kind != 2 || component >= 3 || element >= entry->components / 3)
        return buffer_result(e, w, 0, EINVAL);
    uint32_t value = 0;
    size_t index = (size_t)element * 3u + component;
    BendMemStatus status = bend_mem_handle_read(entry->memory, index * sizeof(value), &value, sizeof(value));
    if (status != BEND_MEM_OK)
        return buffer_result(e, w, 0, EIO);
    return buffer_result(e, w, (Term)value, 0);
}
static void __attribute__((constructor)) buffer_read_vec3_component_use(void) { io_eff(CID(read_vec3_component), buffer_read_vec3_component_run); }
#endif

#ifdef CID(write_vec3_component)
Term buffer_write_vec3_component_run(Env e, Term* f, IoWork* w)
{
    BufferEntry* entry = NULL;
    int code = buffer_lookup((uint32_t)f[0], &entry);
    uint32_t element = (uint32_t)f[1];
    uint32_t component = (uint32_t)f[2];
    uint32_t value = (uint32_t)f[3];
    if (code != 0)
        return buffer_result(e, w, 0, code);
    if (entry->kind != 2 || component >= 3 || element >= entry->components / 3)
        return buffer_result(e, w, 0, EINVAL);
    size_t index = (size_t)element * 3u + component;
    BendMemStatus status = bend_mem_handle_write(entry->memory, index * sizeof(value), &value, sizeof(value));
    if (status != BEND_MEM_OK)
        return buffer_result(e, w, 0, EIO);
    return buffer_result(e, w, term_pak(CID(Unit), 0), 0);
}
static void __attribute__((constructor)) buffer_write_vec3_component_use(void) { io_eff(CID(write_vec3_component), buffer_write_vec3_component_run); }
#endif

#ifdef CID(read_mat4_component)
Term buffer_read_mat4_component_run(Env e, Term* f, IoWork* w)
{
    BufferEntry* entry = NULL;
    int code = buffer_lookup((uint32_t)f[0], &entry);
    uint32_t element = (uint32_t)f[1];
    uint32_t component = (uint32_t)f[2];
    if (code != 0)
        return buffer_result(e, w, 0, code);
    if (entry->kind != 3 || component >= 16 || element >= entry->components / 16)
        return buffer_result(e, w, 0, EINVAL);
    uint32_t value = 0;
    size_t index = (size_t)element * 16u + component;
    BendMemStatus status = bend_mem_handle_read(entry->memory, index * sizeof(value), &value, sizeof(value));
    if (status != BEND_MEM_OK)
        return buffer_result(e, w, 0, EIO);
    return buffer_result(e, w, (Term)value, 0);
}
static void __attribute__((constructor)) buffer_read_mat4_component_use(void) { io_eff(CID(read_mat4_component), buffer_read_mat4_component_run); }
#endif

#ifdef CID(write_mat4_component)
Term buffer_write_mat4_component_run(Env e, Term* f, IoWork* w)
{
    BufferEntry* entry = NULL;
    int code = buffer_lookup((uint32_t)f[0], &entry);
    uint32_t element = (uint32_t)f[1];
    uint32_t component = (uint32_t)f[2];
    uint32_t value = (uint32_t)f[3];
    if (code != 0)
        return buffer_result(e, w, 0, code);
    if (entry->kind != 3 || component >= 16 || element >= entry->components / 16)
        return buffer_result(e, w, 0, EINVAL);
    size_t index = (size_t)element * 16u + component;
    BendMemStatus status = bend_mem_handle_write(entry->memory, index * sizeof(value), &value, sizeof(value));
    if (status != BEND_MEM_OK)
        return buffer_result(e, w, 0, EIO);
    return buffer_result(e, w, term_pak(CID(Unit), 0), 0);
}
static void __attribute__((constructor)) buffer_write_mat4_component_use(void) { io_eff(CID(write_mat4_component), buffer_write_mat4_component_run); }
#endif

#ifdef CID(copy)
Term buffer_copy_run(Env e, Term* f, IoWork* w)
{
    BufferEntry* destination = NULL;
    BufferEntry* source = NULL;
    int code = buffer_lookup((uint32_t)f[0], &destination);
    if (code != 0)
        return buffer_result(e, w, 0, code);
    code = buffer_lookup((uint32_t)f[1], &source);
    if (code != 0)
        return buffer_result(e, w, 0, code);
    if (destination->kind != source->kind || destination->components != source->components)
        return buffer_result(e, w, 0, EINVAL);
    void* destination_ptr = NULL;
    void* source_ptr = NULL;
    size_t destination_size = 0;
    size_t source_size = 0;
    if (bend_mem_handle_view(destination->memory, &destination_ptr, &destination_size) != BEND_MEM_OK ||
        bend_mem_handle_view(source->memory, &source_ptr, &source_size) != BEND_MEM_OK ||
        !destination_ptr || !source_ptr || destination_size != source_size)
        return buffer_result(e, w, 0, EIO);
    memcpy(destination_ptr, source_ptr, source_size);
    return buffer_result(e, w, term_pak(CID(Unit), 0), 0);
}
static void __attribute__((constructor)) buffer_copy_use(void) { io_eff(CID(copy), buffer_copy_run); }
#endif

#ifdef CID(destroy)
Term buffer_destroy_run(Env e, Term* f, IoWork* w)
{
    BufferEntry* entry = NULL;
    int code = buffer_lookup((uint32_t)f[0], &entry);
    if (code != 0)
        return buffer_result(e, w, 0, code);
    BendMemStatus status = bend_mem_handle_free(entry->memory);
    if (status != BEND_MEM_OK)
        return buffer_result(e, w, 0, EIO);
    entry->memory = 0;
    entry->components = 0;
    entry->active = 0;
    entry->kind = 0;
    if (entry->generation == BUFFER_GENERATION_MAX)
        entry->retired = 1;
    else
        entry->generation += 1;
    return buffer_result(e, w, term_pak(CID(Unit), 0), 0);
}
static void __attribute__((constructor)) buffer_destroy_use(void) { io_eff(CID(destroy), buffer_destroy_run); }
#endif

int bend_buffer_view(uint32_t handle, void **out_ptr, size_t *out_size, uint32_t *out_stride)
{
    BufferEntry *entry = NULL;
    void *ptr = NULL;
    size_t size = 0;
    if (!out_ptr || !out_size || !out_stride) return EINVAL;
    *out_ptr = NULL; *out_size = 0; *out_stride = 0;
    if (buffer_lookup(handle, &entry) != 0) return EINVAL;
    if (bend_mem_handle_view(entry->memory, &ptr, &size) != BEND_MEM_OK || !ptr) return EINVAL;
    uint32_t width = buffer_width(entry->kind);
    if (!width || size != (size_t)entry->components * sizeof(uint32_t)) return EINVAL;
    *out_ptr = ptr; *out_size = size; *out_stride = width * (uint32_t)sizeof(uint32_t);
    return 0;
}
