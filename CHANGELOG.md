# Changelog

All notable changes to bend-SDK are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to Semantic Versioning (https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- UI v2 widgets in `native/ui.{h,c}` and `src/ui.bend`: horizontal layout (`ui_row_begin`/`ui_row_end`/`ui_same_line`, plus row-placed `ui_layout_input_f32`/`ui_layout_dropdown`/`ui_layout_text`/`ui_layout_tab`/`ui_layout_input_text`), editable `ui_input_text`/`ui_input_f32` fields (click to focus, Backspace, Enter to commit, Ctrl+V paste, clicking away after release cancels; `ui_input_text_draft_byte` reads the live draft), and `ui_dropdown` whose open list is drawn in a deferred overlay pass.
- BFlux CPU module `native/bflux.{h,c}` (no GPU/OpenGL/Vulkan dependency): spatial hash grid with insert/update/remove and AABB/radius neighbour queries, particle collision against sphere, plane, AABB and capsule colliders (`bflux_resolve`, `bflux_resolve_step`), and 3D raycast against sphere, plane and AABB.
- Headless tests `tests/test_bflux.c` and `make bflux-tests`, covering grid neighbours, collision outcomes, raycast hits/misses/edge cases, and `EINVAL`/`ENOSPC` error paths.
- BFlux is CPU-only in this release; the GPU path is planned for a later release and raycast does not support capsules yet.

### Changed

- `examples/ui_demo.bend` is now the 4-zone dark graphite editor layout (top bar, project tree and compute pipeline sidebars, viewport with live overlay, bottom tab panel, and an Inspector / Diagnostics / AI Chat right sidebar), built on the row layout, editable inputs, and dropdown widgets.
- `GFX_OVERLAY_MAX_RECTS` in `native/gfx_font8x8.h` raised from 4096 to 16384 so the full editor layout fits in one frame; text beyond the cap was previously dropped silently.
- Prepare the 2.0 public name migration from bend-mem to bend-SDK without
  changing the GitHub repository slug or existing native C identifiers.
- v2.0 scope is up to 1,000,000 particles (8-byte `uvec2`). 100M–200M particles,
  `vkCmdDrawIndirect`, frames-in-flight, and compressed 800 MB–1.6 GB snapshots move to v2.1+.
  UI redesign, the AI panel, and the `ui_inspector` demo are deferred to the final v2.0 polish.
- `examples/gpu_compute_1m` now draws its particles as 3D points with an orbit camera
  instead of the 64-byte instanced path.

### Deprecated

- Mark `src/bend_mem.bend` as a compatibility entrypoint; prefer
  `src/bend_sdk.bend`.

### Added

- Optional asset loaders (not linked by `core`/`io`/`ecs`): glTF 2.0 and OBJ meshes in `native/asset_mesh.c`, PNG/JPEG to RGBA8 or grey in `native/asset_image.c`, with root-relative path checks, size limits (`ENOSPC`), and tests in `tests/test_asset_loaders.c` (`make asset-tests`).
- Optional audio module `native/audio.c` (decode to float32, fire-and-forget playback, headless engine rendering) with tests in `tests/test_audio.c` (`make audio-tests`). Device playback is not verified in CI.
- Vendored single-file libraries under `third_party/`: cgltf, stb_image, and miniaudio, pinned to upstream commits recorded in each `*_impl.c` header.
- `make headless-isolation` verifies that the core, io, and ecs test binaries link no asset or audio symbols.
- Console AI chat over the MCP server in `tools/ai_chat/` (stdlib only): stdio JSON-RPC client, message contract, deterministic command router, and REPL/one-shot CLI (`make ai-chat-test`).
- Baseline project license, changelog, and `llms.txt` documentation.
- Graphics backend selection (`native/gfx_select.c`): Vulkan when the window was created for Vulkan and the probe passes, otherwise the OpenGL fallback. Select with `--gfx=auto|vk|fallback` or `BEND_GFX`.
- Light Vulkan probe before window creation (`gfx_vulkan_probe`, `native/io_glfw_auto.c`): no logical device, swapchain, or buffers are created before the choice.
- OpenGL fallback backend build (`make gfx-fallback`, `BEND_GFX_NO_VULKAN`): no Vulkan symbols or libvulkan link.
- UI check on the dispatcher (`tests/test_gfx_auto.c`, `make gfx-auto-test`): panel, text, button, slider, and progress bar on both backends.
- MCP tools `read_sdk_docs`, `scan_assets`, `verify_proofs`, and `build_app` in `tools/mcp/`, with JSON-schema argument validation, repository-relative path checks, and a stdio subprocess test.
>- 1M-particle uvec2 layout (8 bytes per particle, 64-bit word): C11 codec and CPU reference in `native/particle_codec.c`, with unit tests in `tests/test_particle_codec.c`.
- GLSL compute passes for 1M particles in `examples/gpu_compute_1m/particles_1m.comp` (`PARTICLE_PASS_INIT` / `PARTICLE_PASS_STEP`), workgroup size 256.
- Headless Vulkan parity test `tests/test_gpu_compute_1m.c` (`make gpu-1m-test`), comparing the GPU result with the CPU reference over 1M particles.
- GPU limit checks in `native/gpu_limits.h`: VRAM budget at 80% of the largest device-local heap, `maxStorageBufferRange`, `minStorageBufferOffsetAlignment`, `maxComputeWorkGroupSize` (256), and dispatch group limits in all three axes. Enforced in `native/gfx_vk.c`.
- `src/particles.bend` constants, exported through `src/lib.bend`; `gpu-compute-1m` example.
- CI validates shaders with `glslangValidator` (`make shaders`) and runs the 1M parity test on lavapipe.
- 3D points path in `native/gfx_vk.c`: depth attachment (D32_SFLOAT) in the render pass, `gfx_create_points_pipeline` with vertex pulling from a storage buffer (`POINT_LIST`, view-projection push constant), `gfx_draw_points`, and `gfx_set_orbit_camera` / `gfx_set_free_camera`.
- Camera math in `native/camera3d.{c,h}` (perspective with Vulkan depth 0..1 and Y-down NDC, look-at, orbit and free view-projection), with `tests/test_camera3d.c` in `make test`.
- Shaders `examples/gpu_compute_1m/points_1m.vert` and `points_1m.frag`.
- Headless 3D check `tests/test_gfx_3d_vk.c` (`make gpu-3d-test`): 1M points with depth, a free-camera frame, a resize that rebuilds the swapchain, and the legacy 2D instanced path. Validated on lavapipe with `VK_LAYER_KHRONOS_validation`: 0 errors, 0 warnings.
- Bend bindings `create_points_pipeline`, `set_orbit_camera`, and `draw_points` in `src/gfx_vk.bend`.

### Fixed

- `native/io_glfw.c` and `native/gpu_snapshot.c`: `#ifdef CID(name)` replaced by `#if CID(name)` so `make io-glfw` builds with `-Werror`; Bend's CID rewriting is unchanged.
- `gfx_bind_instance_buffer` rejected the 8-byte particle stride, so `examples/gpu_compute_1m` failed at startup. 8-byte instances now stay device-resident.
- The 8-byte particle buffer was overwritten each frame by a stale host copy, discarding compute results. The per-frame host upload now runs only for 64-byte instances.
- Swapchain recreation on resize now rebuilds the depth target and the points pipeline together with the render pass.

## [1.1.0]

### Added

- ECS core in `src/ecs.c` and Bend API declarations in `src/ecs.bend`, including generation-checked world/entity handles, 64-bit component masks, pending-retired entities finalized by `flush_world`, and `query_next`.
- ECS coverage in `tests/test_ecs.bend`, including world/entity capacity, component ID boundaries, query masks, stale handles, and retired-slot reuse.
- Turn-based ECS integration example in `examples/ecs_turn_based.bend`, using typed buffers for component data and an arena for temporary tick data.
- Makefile and CI integration for the ECS test and `example-ecs` build/run target.

## [1.0.0-draft]

### Scope

- `README.md` describes the planned v1.0 scope: verifiable arena and pool
  allocators for Bend 2, a native system layer, buffer APIs, diagnostics, and
  testing.
- `native/mem_sys.h` defines the C API for raw allocation, deallocation, and
  zeroing, along with `BendMemStatus` result codes.
- PR #2 added `native/mem_sys.c` with platform-specific raw allocation and
  release for Windows and POSIX, plus memory zeroing.
- PR #2 added `Makefile` to build `build/mem_sys.o` and clean the build
  directory, and `build.bat` to build with MSVC or GCC on Windows.
