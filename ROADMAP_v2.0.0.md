# Roadmap: bend-SDK v2.0.0

Status legend: `[x]` done in the repository, `[~]` partly done, `[ ]` not done, `[>]` moved to v2.1+, `[?]` not in the current scope, needs a decision.

## Scope decision

- **v2.0 target:** up to **1,000,000 particles** in the 8-byte `uvec2` layout, Vulkan 3D points with depth and camera, Immediate Mode UI, binary I/O, headless tests.
- **v2.1+:** 100M–200M particles, `vkCmdDrawIndirect`, frames-in-flight, GPU culling and software rasterizer, GPU timestamps, compressed snapshots of 800 MB–1.6 GB buffers.
- **Final v2.0 polish:** UI redesign, AI panel, `ui_inspector` demo. The current Immediate Mode UI and the headless tests are not changed.
- **Not yet assigned:** glTF/textures/shadows/post-processing, BFlux physics, miniaudio. These belong to the original rc.1 step and need a decision on whether they are in v2.0.
- **Performance claims:** no FPS or VRAM figures are stated until they are measured on target hardware.

## Step 1 — modularity, memory, binary I/O (alpha.1)

- [~] Split modules: `core.bend`, `io.bend`, `io_bin.bend`, `ecs.bend` exist. `gfx/fallback` is missing. `make shared` and `make app SRC=… OUT=…` are missing.
- [x] `make core`, `make io`, `make ecs` build without Vulkan or GLFW (requires Bend 2.0.41 in CI).
- [~] No Vulkan headers in the shared headers: `gfx.h` and `ui.h` are clean; the Vulkan types stay in `native/gfx_vk.c`.
- [x] Binary I/O: CRC32, file read/write into arena, ring buffer, boundary tests (`tests/test_io_bin.*`, `tests/test_io_ring.bend`).
- [x] Formal proofs for the explicit math laws (`PROOF.bend`).

## Step 2 — desktop SDK, Immediate Mode UI (alpha.2)

- [x] Immediate Mode UI in `native/ui.c`: panel, button, checkbox, slider, progress bar, tab, console, hex view, inspector function.
- [x] Idle wait with `ui_needs_redraw` and `ui_wait_events`.
- [ ] stb_truetype atlas (currently an 8x8 bitmap font in `native/gfx_font8x8.h`).
- [ ] Text input with clipboard.
- [ ] `gfx/fallback` backend and automatic backend selection.
- [ ] Native file dialogs.
- [?] `ui_inspector` demo and UI redesign: deferred to the final v2.0 polish.

## Step 3 — GPU adaptation, 3D Vulkan, 1M particles (alpha.3)

- [x] VRAM budget at 80%, `minStorageBufferOffsetAlignment`, `maxStorageBufferRange`, `maxComputeWorkGroupSize` 256 (`native/gpu_limits.h`).
- [ ] Capability detection for `shaderInt64` and `VK_EXT_shader_image_atomic_int64` (needed only for the v2.1 rasterizer).
- [x] Depth attachment (D32_SFLOAT) in the render pass, rebuilt on resize (`native/gfx_vk.c`).
- [x] View/projection, orbit and free camera (`native/camera3d.c`, math checked by `tests/test_camera3d.c`).
- [x] Vertex pulling from a storage buffer with `POINT_LIST` (`examples/gpu_compute_1m/points_1m.{vert,frag}`).
- [x] 8-byte `uvec2` packing, shared between the compute and render passes without a host round-trip for each frame.
- [~] Bit-layout checks: the CPU codec and the C test (`tests/test_particle_codec.c`) cover the layout. The bit masks are not proved in `PROOF.bend` yet.
- [x] Headless validation on lavapipe with the validation layer: 0 errors, 0 warnings (`make gpu-3d-test`).
- [~] `examples/gpu_compute_1m` (Bend side): wired to the new bindings; not built in this environment because the Bend 2.0.41 compiler is not available.
- [ ] 60+ FPS on RX 550: not measured.

## Step 4 — GPU-driven pipeline (beta.1)

- [>] Frames-in-flight, `vkCmdDrawIndirect`, GPU culling, software rasterizer, GPU timestamps, streaming and compressed snapshots. Moved to v2.1+.

## Step 5 — 3D engine, physics, audio, AI (rc.1)

- [ ] glTF loader, textures, shadows, post-processing: [?] needs a decision.
- [ ] BFlux physics: [?] needs a decision.
- [ ] miniaudio: [?] needs a decision.
- [~] MCP server: `tools/mcp/server.py` exposes four build and GPU tools (`run_tests`, `build_shaders`, `inspect_gpu_limits`, `run_1m_parity`). The planned tools (`read_sdk_docs`, `scan_assets`, `verify_proofs`, `build_app`) are not implemented.
- [ ] AI panel in the UI: [?] deferred to the final v2.0 polish.
- [>] 100M and 200M stress demos: moved to v2.1+.

## Final checklist for v2.0.0

- [~] `-std=c11 -O2 -Wall -Wextra -Werror` on the C layer: checked for `gfx_vk.c`, `camera3d.c`, and the test harnesses.
- [ ] `make core` and `make io` pass on a machine without Vulkan (CI covers this; not run here).
- [x] Vulkan validation: the 3D points path and the legacy 2D path show 0 errors on lavapipe.
- [ ] VRAM limit tests at 2 GB, 4 GB, and 8 GB: not done.
- [ ] `ui_inspector` on a machine without Vulkan: deferred.
- [~] MCP server works; the AI chat is only a console prototype (`tools/ai_chat`, separate branch); no UI chat.
- [~] Proofs: explicit math laws only (see Step 1).
- [ ] README: public positioning, BFlux, performance table, GPU matrix, binary sizes. Scope and build notes are updated.
- [ ] `llms.txt` updated for the new APIs.
- [ ] Tags `v2.0.0-alpha.1` … `rc.1` and the signed `v2.0.0` tag.

## Progress

Estimated share of the original checklist: about 40%. This is a rough count of the items above, not a measured figure. Steps 1 and 3 are the most complete. Step 4 is moved out of v2.0.
