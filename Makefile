CC = clang
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -O2
FREETYPE_CFLAGS ?= $(shell pkg-config --cflags freetype2)
FREETYPE_LIBS ?= $(shell pkg-config --libs freetype2)
BEND ?= bend
PYTHON ?= python3
BEND_CFLAGS ?= -std=c11 -O2
GLSLANG ?= glslangValidator
NATIVE_LIBS ?= -lpthread -lm
APP_CFLAGS ?= -ffunction-sections -fdata-sections
APP_LDFLAGS ?= -Wl,--gc-sections -s

.PHONY: all clean test mcp-test ai-chat-test bench app example-ecs example-gfx core io ecs full io-glfw gfx-gl gfx-vk gfx-fallback gfx-auto-test gpu-compute-100k gpu-compute-1m gpu-1m-test gpu-3d-test shaders particle-codec-test bflux-tests ui-demo ui-demo-vk asset-tests audio-tests headless-isolation workspace-test

all: build/mem_sys.o build/mem_handle.o build/ecs.o

build:
	mkdir -p build

build/ecs.o: src/ecs.c | build
	$(CC) $(CFLAGS) -I native -c src/ecs.c -o $@

build/mem_sys.o: native/mem_sys.c native/mem_sys.h | build
	$(CC) $(CFLAGS) -c native/mem_sys.c -o $@

build/mem_handle.o: native/mem_handle.c native/mem_handle.h native/mem_sys.h | build
	$(CC) $(CFLAGS) -I native -c native/mem_handle.c -o $@

build/io_bin.o: native/io_bin.c native/io_bin.h native/arena_bridge.h native/buffer_bridge.h | build
	$(CC) $(CFLAGS) -DIO_BIN_NO_BEND_FFI -I native -c native/io_bin.c -o $@

build/test_mem: tests/test_mem.bend src/mem.bend src/mem.c native/mem_handle.c native/mem_sys.c | build
	$(BEND) tests/test_mem.bend -o build/test_mem.c
	$(CC) $(BEND_CFLAGS) -I native build/test_mem.c native/mem_handle.c native/mem_sys.c $(NATIVE_LIBS) -o $@

build/test_arena: tests/test_arena.bend src/arena.bend src/arena.c native/mem_handle.c native/mem_sys.c | build
	$(BEND) tests/test_arena.bend -o build/test_arena.c
	$(CC) $(BEND_CFLAGS) -I native build/test_arena.c native/mem_handle.c native/mem_sys.c $(NATIVE_LIBS) -o $@

build/test_pool: tests/test_pool.bend src/pool.bend src/pool.c native/mem_handle.c native/mem_sys.c | build
	$(BEND) tests/test_pool.bend -o build/test_pool.c
	$(CC) $(BEND_CFLAGS) -I native build/test_pool.c native/mem_handle.c native/mem_sys.c $(NATIVE_LIBS) -o $@

build/test_buffer: tests/test_buffer.bend src/buffer.bend src/buffer.c native/mem_handle.c native/mem_sys.c | build
	$(BEND) tests/test_buffer.bend -o build/test_buffer.c
	$(CC) $(BEND_CFLAGS) -I native build/test_buffer.c native/mem_handle.c native/mem_sys.c $(NATIVE_LIBS) -o $@

build/test_core_api: tests/test_core.bend src/core.bend src/arena.bend src/pool.bend src/buffer.bend src/mem.bend src/math_mem.bend | build
	$(BEND) tests/test_core.bend -o build/test_core_api.c
	$(CC) $(BEND_CFLAGS) -I native build/test_core_api.c native/mem_handle.c native/mem_sys.c $(NATIVE_LIBS) -o $@

build/test_io_ring: tests/test_io_ring.bend src/io_ring.bend src/arena.bend src/buffer.bend src/arena.c src/buffer.c native/io_ring.c native/io_bin.h | build
	$(BEND) tests/test_io_ring.bend -o build/test_io_ring.c
	$(CC) $(BEND_CFLAGS) -I native build/test_io_ring.c native/mem_handle.c native/mem_sys.c $(NATIVE_LIBS) -o $@

build/test_ecs: tests/test_ecs.bend src/ecs.bend src/ecs.c src/buffer.bend src/buffer.c native/mem_handle.c native/mem_sys.c | build
	$(BEND) tests/test_ecs.bend -o build/test_ecs.c
	$(CC) $(BEND_CFLAGS) -I native build/test_ecs.c native/mem_handle.c native/mem_sys.c $(NATIVE_LIBS) -o $@

core: build/test_core_api build/test_mem build/test_arena build/test_pool build/test_buffer

build/test_io_bin_api: tests/test_io_bin.bend src/core.bend src/io_bin.bend src/arena.bend src/buffer.bend src/arena.c src/buffer.c native/io_bin.c native/io_bin.h | build
	$(BEND) tests/test_io_bin.bend -o build/test_io_bin_api.c
	$(CC) $(BEND_CFLAGS) -I native build/test_io_bin_api.c native/mem_handle.c native/mem_sys.c $(NATIVE_LIBS) -o $@

io: core build/io_bin.o build/test_io_bin_native build/test_io_bin_api build/test_io_ring

ecs: core build/test_ecs

full: core io ecs gfx-vk gfx-gl

build/test_handle: tests/test_handle.c build/mem_handle.o build/mem_sys.o
	$(CC) $(CFLAGS) -I native $^ -o $@

build/test_io_bin_native: tests/test_io_bin.c native/io_bin.c native/io_bin.h | build
	$(CC) $(CFLAGS) -DIO_BIN_NO_BEND_FFI -I native tests/test_io_bin.c native/io_bin.c -o $@

build/test_sys: tests/test_sys.c build/mem_sys.o
	$(CC) $(CFLAGS) -I native $^ -o $@

build/test_io_headless: tests/test_io_headless.c native/io_bus.c native/io_bus.h native/arena_bridge.h | build
	$(CC) $(CFLAGS) -I native tests/test_io_headless.c native/io_bus.c -o $@

build/test_ui_workspace: tests/test_ui_workspace.c native/ui_workspace.c native/ui_workspace.h | build
	$(CC) $(CFLAGS) -I native tests/test_ui_workspace.c native/ui_workspace.c -o $@

workspace-test: build/test_ui_workspace
	./build/test_ui_workspace

build/test_ui_theme: tests/test_ui_theme.c native/ui_theme.c native/ui_theme.h | build
	$(CC) $(CFLAGS) -I native tests/test_ui_theme.c native/ui_theme.c -lm -o $@

build/test_ui_font_atlas: tests/test_ui_font_atlas.c native/ui_font_atlas.h native/gfx_font8x8.h | build
	$(CC) $(CFLAGS) -I native tests/test_ui_font_atlas.c -o $@

build/test_ui_font_freetype: tests/test_ui_font_freetype.c native/ui_font_freetype.c native/ui_font_freetype.h | build
	$(CC) $(CFLAGS) $(FREETYPE_CFLAGS) -I native tests/test_ui_font_freetype.c native/ui_font_freetype.c $(FREETYPE_LIBS) -o $@

build/test_ui_native: tests/test_ui_native.c native/ui.c native/ui_theme.c native/ui_font_freetype.c native/ui_font_freetype.h native/ui.h native/ui_theme.h native/ui_io_bridge.h native/gfx.h native/ui_font_atlas.h native/gfx_font8x8.h native/io_glfw_bridge.h native/mem_handle.c native/mem_sys.c | build
	$(CC) $(CFLAGS) $(FREETYPE_CFLAGS) -I native tests/test_ui_native.c native/ui.c native/ui_theme.c native/ui_font_freetype.c native/mem_handle.c native/mem_sys.c $(FREETYPE_LIBS) -lm -o $@

build/io_glfw.o: native/io_glfw.c native/io_bus.h | build
	$(CC) $(CFLAGS) -I native -c native/io_glfw.c -o $@

build/io_bus.o: native/io_bus.c native/io_bus.h native/arena_bridge.h | build
	$(CC) $(CFLAGS) -I native -c native/io_bus.c -o $@

build/gfx_gl.o: native/gfx_gl.c native/gfx_gl_api.h native/gfx.h native/buffer_bridge.h native/io_glfw_bridge.h | build
	$(CC) $(CFLAGS) -I native -c native/gfx_gl.c -o $@

build/io_glfw_gfx.o: native/io_glfw.c native/io_bus.h native/io_glfw_bridge.h | build
	$(CC) $(CFLAGS) -I native -c native/io_glfw.c -o $@

gfx-gl: build/gfx_gl.o build/io_glfw_gfx.o build/io_bus.o

io-glfw: build/io_glfw.o build/io_bus.o

# Backend selection: Vulkan when the window was created for Vulkan, otherwise the OpenGL fallback.
# gfx-fallback is a Vulkan-free binary (BEND_GFX_NO_VULKAN); gfx-auto-test links both backends.
GFX_UI_SRC = tests/test_gfx_auto.c native/gfx_select.c native/io_glfw_auto.c native/bend_io_stubs.c native/ui.c native/ui_theme.c native/ui_font_freetype.c native/ui_font_freetype.h native/ui.h native/ui_theme.h native/gfx.h native/gfx_font8x8.h native/mem_handle.c native/mem_sys.c

build/test_gfx_auto: $(GFX_UI_SRC) native/gfx_backend_vk.c native/gfx_backend_gl.c native/gfx_backend_rename.h native/gfx_vk.c native/gfx_gl.c native/gfx_select.h native/camera3d.c native/camera3d.h | build
	$(CC) $(CFLAGS) $(FREETYPE_CFLAGS) -I native tests/test_gfx_auto.c native/gfx_select.c native/io_glfw_auto.c native/gfx_backend_vk.c native/gfx_backend_gl.c native/bend_io_stubs.c native/ui.c native/ui_theme.c native/ui_font_freetype.c native/camera3d.c native/mem_handle.c native/mem_sys.c $(FREETYPE_LIBS) -lglfw -lvulkan -lGL -ldl -lpthread -lm -o $@

build/test_gfx_fallback: $(GFX_UI_SRC) native/gfx_backend_gl.c native/gfx_backend_rename.h native/gfx_gl.c native/gfx_select.h | build
	$(CC) $(CFLAGS) $(FREETYPE_CFLAGS) -DBEND_GFX_NO_VULKAN -I native tests/test_gfx_auto.c native/gfx_select.c native/io_glfw_auto.c native/gfx_backend_gl.c native/bend_io_stubs.c native/ui.c native/ui_theme.c native/ui_font_freetype.c native/mem_handle.c native/mem_sys.c $(FREETYPE_LIBS) -lglfw -lGL -ldl -lpthread -lm -o $@

gfx-fallback: build/test_gfx_fallback

gfx-auto-test: build/test_gfx_auto build/test_gfx_fallback
	BEND_GFX=fallback BEND_EXPECT_BACKEND=opengl-fallback ./build/test_gfx_auto
	BEND_EXPECT_BACKEND=opengl-fallback ./build/test_gfx_fallback
	VK_ICD_FILENAMES=/nonexistent BEND_EXPECT_BACKEND=opengl-fallback ./build/test_gfx_auto
	./build/test_gfx_auto

build/ui_gfx_gl.o: native/gfx_gl.c native/gfx_gl_api.h native/gfx.h native/buffer_bridge.h native/io_glfw_bridge.h | build
	$(CC) $(CFLAGS) -DBEND_GFX_GL_NO_BEND_FFI -I native -c native/gfx_gl.c -o $@

build/ui_demo: examples/ui_demo.bend src/ui.bend native/ui.c native/ui_theme.c native/ui_font_freetype.c native/ui_font_freetype.h native/ui_theme.h native/ui_font_atlas.h native/ui.h native/ui_io_bridge.h src/io.bend src/arena.bend src/arena.c src/buffer.bend src/buffer.c native/io_glfw.c native/io_bus.c native/io_bus.h native/io_glfw_bridge.h native/gfx_font8x8.h native/mem_handle.c native/mem_sys.c build/ui_gfx_gl.o | build
	$(BEND) examples/ui_demo.bend -o build/ui_demo.c
	$(CC) $(BEND_CFLAGS) $(FREETYPE_CFLAGS) -I native build/ui_demo.c build/ui_gfx_gl.o native/ui_theme.c native/ui_font_freetype.c native/io_bus.c native/mem_handle.c native/mem_sys.c $(FREETYPE_LIBS) -lglfw -lGL -ldl -lpthread -lm -o $@

ui-demo: build/ui_demo
	./build/ui_demo

build/ui_demo_vk: examples/ui_demo_vk.bend examples/ui_demo.bend src/ui.bend native/ui.c native/ui_theme.c native/ui_font_freetype.c native/ui_font_freetype.h native/ui_theme.h native/ui_font_atlas.h native/ui.h native/ui_io_bridge.h native/gfx_font8x8.h src/io.bend src/gfx_vk.bend native/gfx_vk.c native/camera3d.c native/camera3d.h native/gfx.h native/io_glfw.c native/io_glfw_bridge.h native/io_bus.c native/io_bus.h src/arena.bend src/arena.c src/buffer.bend src/buffer.c native/mem_handle.c native/mem_sys.c | build
	$(BEND) examples/ui_demo_vk.bend -o build/ui_demo_vk.c
	$(CC) $(BEND_CFLAGS) $(FREETYPE_CFLAGS) -I native build/ui_demo_vk.c native/ui_theme.c native/ui_font_freetype.c native/camera3d.c native/io_bus.c native/mem_handle.c native/mem_sys.c $(FREETYPE_LIBS) -lglfw -lvulkan -ldl -lpthread -lm -o $@

ui-demo-vk: build/ui_demo_vk
	./build/ui_demo_vk

build/gfx_ecs_demo: examples/gfx_ecs_demo.bend src/ecs.bend src/ecs.c src/buffer.bend src/buffer.c src/arena.bend src/arena.c src/io.bend src/io_ring.bend native/io_ring.c src/gfx.bend native/gfx_gl.c native/gfx_gl_api.h native/io_glfw.c native/io_bus.c native/mem_handle.c native/mem_sys.c examples/gfx_ecs.vert examples/gfx_ecs.frag | build
	$(BEND) examples/gfx_ecs_demo.bend -o build/gfx_ecs_demo.c
	$(CC) $(BEND_CFLAGS) -U_GNU_SOURCE -D_GNU_SOURCE -DGL_GLEXT_PROTOTYPES -I native -include native/gfx_gl_api.h build/gfx_ecs_demo.c native/io_bus.c native/mem_handle.c native/mem_sys.c -lglfw -lGL -ldl -lpthread -lm -o $@


build/gfx_ecs_vk.vert.spv: examples/gfx_ecs_vk.vert | build
	$(GLSLANG) -V --target-env vulkan1.0 $< -o $@

build/gfx_ecs_vk.frag.spv: examples/gfx_ecs_vk.frag | build
	$(GLSLANG) -V --target-env vulkan1.0 $< -o $@

build/gfx_ecs_demo_vk: examples/gfx_ecs_demo_vk.bend build/gfx_ecs_vk.vert.spv build/gfx_ecs_vk.frag.spv src/gfx_vk.bend src/ecs.bend src/ecs.c src/buffer.bend src/buffer.c src/arena.bend src/arena.c src/io.bend src/io_ring.bend native/io_ring.c native/gfx_vk.c native/camera3d.c native/camera3d.h native/gfx.h native/buffer_bridge.h native/io_glfw.c native/io_bus.c native/mem_handle.c native/mem_sys.c | build
	$(BEND) examples/gfx_ecs_demo_vk.bend -o build/gfx_ecs_demo_vk.c
	$(CC) $(BEND_CFLAGS) -I native build/gfx_ecs_demo_vk.c native/camera3d.c native/io_bus.c native/mem_handle.c native/mem_sys.c -lglfw -lvulkan -ldl -lpthread -lm -o $@

gfx-vk: build/gfx_ecs_demo_vk

build/gpu_compute_100k.comp.spv: examples/gpu_compute_100k/particles.comp | build
	$(GLSLANG) -V --target-env vulkan1.0 $< -o $@

build/gpu_compute_100k.vert.spv: examples/gpu_compute_100k/particles.vert | build
	$(GLSLANG) -V --target-env vulkan1.0 $< -o $@

build/gpu_compute_100k.frag.spv: examples/gpu_compute_100k/particles.frag | build
	$(GLSLANG) -V --target-env vulkan1.0 $< -o $@

build/gpu_compute_100k_vk: examples/gpu_compute_100k/main.bend examples/gpu_compute_100k/snapshot.bend native/gpu_snapshot.c native/io_bin.h build/io_bin.o build/gpu_compute_100k.comp.spv build/gpu_compute_100k.vert.spv build/gpu_compute_100k.frag.spv src/gfx_vk.bend src/buffer.bend src/buffer.c src/arena.bend src/arena.c src/io.bend src/io_ring.bend native/io_ring.c native/gfx_vk.c native/camera3d.c native/camera3d.h native/gfx.h native/buffer_bridge.h native/io_glfw.c native/io_bus.c native/mem_handle.c native/mem_sys.c | build
	$(BEND) examples/gpu_compute_100k/main.bend -o build/gpu_compute_100k.c
	$(CC) $(BEND_CFLAGS) -I native build/gpu_compute_100k.c build/io_bin.o native/camera3d.c native/io_bus.c native/mem_handle.c native/mem_sys.c -lglfw -lvulkan -ldl -lpthread -lm -o $@

gpu-compute-100k: build/gpu_compute_100k_vk

GPU1M_SHADER = examples/gpu_compute_1m/particles_1m.comp

build/gpu_1m_init.comp.spv: $(GPU1M_SHADER) | build
	$(GLSLANG) -V --target-env vulkan1.0 -DPARTICLE_PASS_INIT=1 $< -o $@

build/gpu_1m_step.comp.spv: $(GPU1M_SHADER) | build
	$(GLSLANG) -V --target-env vulkan1.0 -DPARTICLE_PASS_STEP=1 $< -o $@

shaders: build/gpu_1m_init.comp.spv build/gpu_1m_step.comp.spv build/gpu_compute_100k.comp.spv build/gpu_compute_100k.vert.spv build/gpu_compute_100k.frag.spv build/gfx_ecs_vk.vert.spv build/gfx_ecs_vk.frag.spv build/gpu_1m_points.vert.spv build/gpu_1m_points.frag.spv

build/gpu_1m_points.vert.spv: examples/gpu_compute_1m/points_1m.vert | build
	$(GLSLANG) -V --target-env vulkan1.0 $< -o $@

build/gpu_1m_points.frag.spv: examples/gpu_compute_1m/points_1m.frag | build
	$(GLSLANG) -V --target-env vulkan1.0 $< -o $@

build/test_camera3d: tests/test_camera3d.c native/camera3d.c native/camera3d.h | build
	$(CC) $(CFLAGS) -I native tests/test_camera3d.c native/camera3d.c -lm -o $@

build/test_gpu_compute_1m: tests/test_gpu_compute_1m.c native/particle_codec.c native/particle_codec.h native/gpu_limits.h | build
	$(CC) $(CFLAGS) -I native tests/test_gpu_compute_1m.c native/particle_codec.c -lvulkan -lm -o $@

gpu-1m-test: build/test_gpu_compute_1m build/gpu_1m_init.comp.spv build/gpu_1m_step.comp.spv
	./build/test_gpu_compute_1m build/gpu_1m_init.comp.spv build/gpu_1m_step.comp.spv 4

# Headless 3D points check: needs a display (run under xvfb-run) and a Vulkan ICD such as lavapipe.
build/test_gfx_3d_vk: tests/test_gfx_3d_vk.c native/gfx_vk.c native/gfx.h native/camera3d.c native/camera3d.h native/gpu_limits.h native/io_glfw_bridge.h native/buffer_bridge.h native/particle_codec.h | build
	$(CC) $(CFLAGS) -I native tests/test_gfx_3d_vk.c native/gfx_vk.c native/camera3d.c -lglfw -lvulkan -ldl -lpthread -lm -o $@

gpu-3d-test: build/test_gfx_3d_vk build/gpu_1m_init.comp.spv build/gpu_1m_step.comp.spv build/gpu_1m_points.vert.spv build/gpu_1m_points.frag.spv build/gpu_compute_100k.vert.spv build/gpu_compute_100k.frag.spv
	./build/test_gfx_3d_vk build/gpu_1m_init.comp.spv build/gpu_1m_step.comp.spv build/gpu_1m_points.vert.spv build/gpu_1m_points.frag.spv 3 build/gpu_compute_100k.vert.spv build/gpu_compute_100k.frag.spv

build/gpu_compute_1m_vk: examples/gpu_compute_1m/main.bend src/particles.bend build/gpu_1m_init.comp.spv build/gpu_1m_step.comp.spv build/gpu_1m_points.vert.spv build/gpu_1m_points.frag.spv src/gfx_vk.bend src/buffer.bend src/buffer.c src/arena.bend src/arena.c src/io.bend src/io_ring.bend native/io_ring.c native/gfx_vk.c native/camera3d.c native/camera3d.h native/gpu_limits.h native/gfx.h native/buffer_bridge.h native/io_glfw.c native/io_bus.c native/mem_handle.c native/mem_sys.c | build
	$(BEND) examples/gpu_compute_1m/main.bend -o build/gpu_compute_1m.c
	$(CC) $(BEND_CFLAGS) -I native build/gpu_compute_1m.c native/camera3d.c native/io_bus.c native/mem_handle.c native/mem_sys.c -lglfw -lvulkan -ldl -lpthread -lm -o $@

gpu-compute-1m: build/gpu_compute_1m_vk


example-gfx: build/gfx_ecs_demo
	./build/gfx_ecs_demo

test: all build/test_handle build/test_sys build/test_io_headless build/test_ui_workspace build/test_ui_native build/test_ui_theme build/test_ui_font_atlas build/test_ui_font_freetype build/test_io_bin_native build/test_io_bin_api build/test_core_api build/test_io_ring build/test_mem build/test_arena build/test_pool build/test_buffer build/test_ecs build/test_particle_codec build/test_camera3d bflux-tests mcp-test ai-chat-test
	test "$(shell $(BEND) version)" = "bend 2.0.41"
	$(BEND) tests/test_math.bend
	$(BEND) PROOF.bend
	./build/test_handle
	./build/test_sys
	./build/test_io_headless
	./build/test_ui_workspace
	./build/test_ui_native
	./build/test_ui_theme
	./build/test_ui_font_atlas
	./build/test_ui_font_freetype
	./build/test_io_bin_native
	./build/test_io_bin_api
	./build/test_core_api
	./build/test_io_ring
	./build/test_mem
	./build/test_arena
	./build/test_pool
	./build/test_buffer
	./build/test_ecs
	./build/test_particle_codec
	./build/test_camera3d
	$(MAKE) example-ecs

build/app: examples/ecs_turn_based.bend src/ecs.bend src/ecs.c src/buffer.bend src/buffer.c src/arena.bend src/arena.c native/mem_handle.c native/mem_sys.c | build
	$(BEND) examples/ecs_turn_based.bend -o build/app.c
	$(CC) $(BEND_CFLAGS) $(APP_CFLAGS) -I native build/app.c native/mem_handle.c native/mem_sys.c $(NATIVE_LIBS) $(APP_LDFLAGS) -o $@

app: build/app

build/ecs_turn_based: examples/ecs_turn_based.bend src/ecs.bend src/ecs.c src/buffer.bend src/buffer.c src/arena.bend src/arena.c native/mem_handle.c native/mem_sys.c | build
	$(BEND) examples/ecs_turn_based.bend -o build/ecs_turn_based.c
	$(CC) $(BEND_CFLAGS) -I native build/ecs_turn_based.c native/mem_handle.c native/mem_sys.c $(NATIVE_LIBS) -o $@

example-ecs: build/ecs_turn_based
	./build/ecs_turn_based

build/particle_codec.o: native/particle_codec.c native/particle_codec.h | build
	$(CC) $(CFLAGS) -c native/particle_codec.c -o $@

build/test_particle_codec: tests/test_particle_codec.c native/particle_codec.c native/particle_codec.h | build
	$(CC) $(CFLAGS) -I native tests/test_particle_codec.c native/particle_codec.c -lm -o $@

particle-codec-test: build/test_particle_codec
	./build/test_particle_codec

build/test_bflux: tests/test_bflux.c native/bflux.c native/bflux.h | build
	$(CC) $(CFLAGS) -I native tests/test_bflux.c native/bflux.c -lm -o $@

bflux-tests: build/test_bflux
	./build/test_bflux

# Optional asset and audio modules. Vendored single-file libraries live in third_party/
# and are compiled only by the targets below; core, io and ecs never depend on them.
build/cgltf_impl.o: third_party/cgltf/cgltf_impl.c third_party/cgltf/cgltf.h | build
	$(CC) $(CFLAGS) -I third_party/cgltf -c $< -o $@

build/stb_image_impl.o: third_party/stb/stb_image_impl.c third_party/stb/stb_image.h | build
	$(CC) $(CFLAGS) -I third_party/stb -c $< -o $@

build/miniaudio_impl.o: third_party/miniaudio/miniaudio_impl.c third_party/miniaudio/miniaudio.h | build
	$(CC) $(CFLAGS) -I third_party/miniaudio -c $< -o $@

build/test_asset_loaders: tests/test_asset_loaders.c native/asset_io.c native/asset_io.h native/asset_mesh.c native/asset_mesh.h native/asset_image.c native/asset_image.h build/cgltf_impl.o build/stb_image_impl.o | build
	$(CC) $(CFLAGS) -I native -I third_party/cgltf -I third_party/stb tests/test_asset_loaders.c native/asset_io.c native/asset_mesh.c native/asset_image.c build/cgltf_impl.o build/stb_image_impl.o -lm -o $@

asset-tests: build/test_asset_loaders
	./build/test_asset_loaders

build/test_audio: tests/test_audio.c native/audio.c native/audio.h native/asset_io.c native/asset_io.h build/miniaudio_impl.o | build
	$(CC) $(CFLAGS) -I native -I third_party/miniaudio tests/test_audio.c native/audio.c native/asset_io.c build/miniaudio_impl.o -lpthread -ldl -lm -o $@

audio-tests: build/test_audio
	./build/test_audio

# Fails if any headless target links asset or audio symbols.
headless-isolation: core io ecs build/test_io_headless
	@for b in build/test_core_api build/test_io_ring build/test_ecs build/test_io_headless build/test_io_bin_native; do \
	  if nm $$b | grep -Eq ' (ma_|cgltf_|stbi_|asset_|audio_)'; then echo "FAIL: $$b links asset/audio code"; exit 1; fi; \
	done; echo "headless targets link no miniaudio/cgltf/stb/asset code"

mcp-test:
	PYTHONDONTWRITEBYTECODE=1 $(PYTHON) -m unittest discover -s tools/mcp -p "test_*.py"

ai-chat-test:
	PYTHONDONTWRITEBYTECODE=1 $(PYTHON) -m unittest discover -s tools/ai_chat -p "test_*.py"

build/particles_bench: examples/particles_bench.bend src/buffer.bend src/buffer.c native/mem_handle.c native/mem_sys.c | build
	$(BEND) examples/particles_bench.bend -o build/particles_bench.c
	$(CC) $(BEND_CFLAGS) -I native build/particles_bench.c native/mem_handle.c native/mem_sys.c $(NATIVE_LIBS) -o $@

bench: build/particles_bench
	./build/particles_bench

clean:
	rm -rf build
