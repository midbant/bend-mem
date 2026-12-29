# Changelog

All notable changes to bend-SDK are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to Semantic Versioning (https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- BFlux CPU module `native/bflux.{h,c}` (no GPU/OpenGL/Vulkan dependency): spatial hash grid with insert/update/remove and AABB/radius neighbour queries, particle collision against sphere, plane, AABB and capsule colliders (`bflux_resolve`, `bflux_resolve_step`), and 3D raycast against sphere, plane and AABB.
- Headless tests `tests/test_bflux.c` and `make bflux-tests`, covering grid neighbours, collision outcomes, raycast hits/misses/edge cases, and `EINVAL`/`ENOSPC` error paths.
- BFlux is CPU-only in this release; the GPU path is planned for a later release and raycast does not support capsules yet.

### Changed

- Prepare the 2.0 public name migration from bend-mem to bend-SDK without
  changing the GitHub repository slug or existing native C identifiers.

### Deprecated

- Mark `src/bend_mem.bend` as a compatibility entrypoint; prefer
  `src/bend_sdk.bend`.

### Added

- Baseline project license, changelog, and `llms.txt` documentation.
- 1M-particle uvec2 layout (8 bytes per particle, 64-bit word): C11 codec and CPU reference in `native/particle_codec.c`, with unit tests in `tests/test_particle_codec.c`.
- GLSL compute passes for 1M particles in `examples/gpu_compute_1m/particles_1m.comp` (`PARTICLE_PASS_INIT` / `PARTICLE_PASS_STEP`), workgroup size 256.
- Headless Vulkan parity test `tests/test_gpu_compute_1m.c` (`make gpu-1m-test`), comparing the GPU result with the CPU reference over 1M particles.
- GPU limit checks in `native/gpu_limits.h`: VRAM budget at 80% of the largest device-local heap, `maxStorageBufferRange`, `minStorageBufferOffsetAlignment`, `maxComputeWorkGroupSize` (256), and dispatch group limits in all three axes. Enforced in `native/gfx_vk.c`.
- `src/particles.bend` constants, exported through `src/lib.bend`; `gpu-compute-1m` example scaffold.
- CI validates shaders with `glslangValidator` (`make shaders`) and runs the 1M parity test on lavapipe.

### Fixed

- `native/io_glfw.c` and `native/gpu_snapshot.c`: `#ifdef CID(name)` replaced by `#if CID(name)` so `make io-glfw` builds with `-Werror`; Bend's CID rewriting is unchanged.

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
