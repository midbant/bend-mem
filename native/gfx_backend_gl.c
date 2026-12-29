/*
 * OpenGL fallback backend for the gfx_select dispatcher (window, UI and 2D only; no compute).
 * The public gfx_* names are prefixed with gl_ so this translation unit can be linked next to
 * the Vulkan backend. The Bend FFI section is disabled.
 */
#define BEND_GFX_GL_NO_BEND_FFI
#define GFX_BACKEND_PREFIX gl_
#include "gfx_backend_rename.h"
#include "gfx_gl.c"
