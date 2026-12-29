#ifndef BEND_GFX_BACKEND_RENAME_H
#define BEND_GFX_BACKEND_RENAME_H

/*
 * Renames the public gfx API for one backend translation unit, so the Vulkan and OpenGL
 * backends can be linked into the same binary. Define GFX_BACKEND_PREFIX (for example vk_)
 * before including this header, then include the backend source. native/gfx_select.c
 * provides the unprefixed names that dispatch to the chosen backend.
 */

#ifndef GFX_BACKEND_PREFIX
#error "define GFX_BACKEND_PREFIX before including gfx_backend_rename.h"
#endif

#define GFX_BACKEND_PASTE2(prefix, name) prefix##name
#define GFX_BACKEND_PASTE(prefix, name) GFX_BACKEND_PASTE2(prefix, name)

#define gfx_init GFX_BACKEND_PASTE(GFX_BACKEND_PREFIX, gfx_init)
#define gfx_begin_frame GFX_BACKEND_PASTE(GFX_BACKEND_PREFIX, gfx_begin_frame)
#define gfx_create_shader GFX_BACKEND_PASTE(GFX_BACKEND_PREFIX, gfx_create_shader)
#define gfx_bind_instance_buffer GFX_BACKEND_PASTE(GFX_BACKEND_PREFIX, gfx_bind_instance_buffer)
#define gfx_draw_instanced GFX_BACKEND_PASTE(GFX_BACKEND_PREFIX, gfx_draw_instanced)
#define gfx_end_frame GFX_BACKEND_PASTE(GFX_BACKEND_PREFIX, gfx_end_frame)
#define gfx_shutdown GFX_BACKEND_PASTE(GFX_BACKEND_PREFIX, gfx_shutdown)
#define gfx_create_compute_pipeline GFX_BACKEND_PASTE(GFX_BACKEND_PREFIX, gfx_create_compute_pipeline)
#define gfx_bind_compute_buffer GFX_BACKEND_PASTE(GFX_BACKEND_PREFIX, gfx_bind_compute_buffer)
#define gfx_dispatch_compute GFX_BACKEND_PASTE(GFX_BACKEND_PREFIX, gfx_dispatch_compute)
#define gfx_sync_compute_buffer GFX_BACKEND_PASTE(GFX_BACKEND_PREFIX, gfx_sync_compute_buffer)
#define gfx_draw_rect GFX_BACKEND_PASTE(GFX_BACKEND_PREFIX, gfx_draw_rect)
#define gfx_draw_text GFX_BACKEND_PASTE(GFX_BACKEND_PREFIX, gfx_draw_text)
#define gfx_draw_graph GFX_BACKEND_PASTE(GFX_BACKEND_PREFIX, gfx_draw_graph)

#endif
