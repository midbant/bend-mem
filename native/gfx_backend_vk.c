/*
 * Vulkan backend for the gfx_select dispatcher. The public gfx_* names are prefixed with vk_
 * so this translation unit can be linked next to the OpenGL fallback.
 *
 * The Bend runtime hooks used by gfx_vk.c are no-ops here: this build has no Bend program,
 * so the *_run wrappers are never called.
 */
#define GFX_BACKEND_PREFIX vk_
#include "gfx_backend_rename.h"
#include "gfx_vk.c"
