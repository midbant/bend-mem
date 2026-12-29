# bend-SDK

Verifiable arena and fixed-size pool allocators for Bend 2, typed buffers, and a compact ECS core. Current target release: **2.0.0-alpha.2**.

## Migration from bend-mem

The project name for 2.0 is **bend-SDK**. The GitHub repository remains
[`midbant/bend-mem`](https://github.com/midbant/bend-mem); its URL and slug are
not changing. There is no separate package manifest or registry package name to
migrate.

Existing APIs and module paths remain compatible. For the convenience module,
prefer `src/bend_sdk.bend`; `src/bend_mem.bend` remains available as a deprecated
compatibility entrypoint. Import focused modules such as `src/core.bend`
directly when preferred. Native C symbols and `BEND_MEM_*` identifiers are
unchanged for compatibility.

## Release 1.3.2 — GPU and ECS showcase

- **GPU Compute 100k:** `examples/gpu_compute_100k` allocates 100,000 particle records in a typed `BufferMat4`, binds the same Vulkan buffer as a vertex-instance buffer and a `STORAGE_BUFFER`, and advances particle positions with a 256-thread compute shader each frame.
- **Live Debug Overlay:** the Vulkan scene draws a live FPS/frame-time readout and a rolling 64-sample frame-time graph using `draw_rect`, `draw_text`, and `draw_graph`.
- **Batch ECS:** the ECS exposes batch tag queries/updates and vectorized batch integration alongside tag queries, renderable sorting, and event-buffer operations.
- **Binary Snapshots CRC32:** press **S** to save the complete particle buffer to `build/particles_100k.bin`; press **L** to load it. The binary header records a format magic, version, payload size, and CRC32. Loading validates the header, exact payload size, trailing data, and checksum before mutating the live buffer.
- **Formal proofs:** `PROOF.bend` is run by `make test` and contains the checked mathematical laws and the GPU/snapshot layout equalities.

Build the showcase with `make gpu-compute-100k` (requires Bend 2.0.41, GLFW, Vulkan headers/loader, and `glslangValidator`). Run `./build/gpu_compute_100k_vk` to launch the Vulkan scene. The compute dispatch covers 100,000 particles with 391 workgroups of 256 invocations; the shader bounds-checks the final partial workgroup.

## Release 1.0 architecture

- `src/*.bend` exposes the Bend-facing APIs and pure mathematical helpers.
- `src/*.c` implements the C FFI for arena, pool, typed buffers, and memory operations.
- `native/mem_sys.c` provides the operating-system allocation layer.
- `native/mem_handle.c` owns the opaque numeric-handle table used by the C FFI.
- `tests/` contains Bend-level and native C tests.
- `LAWS.bend` states mathematical laws for the pure math module; `PROOF.bend` contains their Bend proofs.
- `examples/particles_bench.bend` measures allocation of a structure-of-arrays particle layout.

## APIs

- **Core modules:** `src/core.bend` exposes Arena, Pool, Buffer, Mem, and MathMem without graphics dependencies. Import `src/io_bin.bend` separately for raw file I/O and CRC-checked binary files. `src/io.bend` exposes a fixed-size FIFO ring buffer backed by Arena storage; each enqueue/dequeue is O(1), and destroying the ring releases its handle while the arena owns storage until reset/destroy. `make core`, `make io`, and `make ecs` build those layers without Vulkan, GLFW, or OpenGL; `make app` links the headless ECS demo with section garbage collection and stripping; `make gfx-vk` and `make full` add graphics backends.
- **Arena:** linear allocation with power-of-two alignment validation, checkpoint/restore, reset, and destruction.
- **Pool:** fixed-size slots, free-stack allocation, generational block handles, double-free protection, and generation retirement.
- **Typed buffers:** bounds-checked U32, F32, Vec3, and Mat4 component access.
- **Native memory:** raw allocation, zeroing, reading, writing, and freeing through opaque handles.
- **BFlux (CPU, `native/bflux.{h,c}`):** spatial hash grid (insert/update/remove, AABB and radius neighbour queries with fixed capacity, `BFLUX_ENOSPC` on overflow), particle collision against sphere, plane, AABB and capsule colliders with world bounds and restitution (`bflux_resolve`, `bflux_resolve_step`), and 3D raycast against sphere, plane and AABB. Headless tests: `make bflux-tests`. No GPU, OpenGL or Vulkan dependency; the GPU part is planned for a later release.

## ECS Module (v1.1)

The ECS keeps entity metadata (generation, lifecycle state, and component mask) in `src/ecs.c`. Component payloads are stored separately in typed `Buffer` instances, indexed by entity slot; this is a structure-of-arrays approach rather than storage of component payloads inside the ECS. Temporary per-tick data can be allocated from an `Arena`, as demonstrated by `examples/ecs_turn_based.bend`.

The Bend-facing API is declared in `src/ecs.bend`:

- `create_world()`, `flush_world(world)`, `destroy_world(world)`
- `spawn(world)`, `despawn(world, entity)`, `is_alive(world, entity)`, `slot(world, entity)`
- `attach(world, entity, comp_id)`, `detach(world, entity, comp_id)`, `has(world, entity, comp_id)`
- `query_next(world, start_slot, req_lo, req_hi, exc_lo, exc_hi)`

Limits and handle lifecycle:

- At most **16 worlds** can be active; each world supports **2048 entity slots** (slot indices 0–2047).
- Each entity has a **64-bit component mask**. Valid component IDs are **0–63**.
- Entity handles are 32-bit values split into **11 slot bits** (zero-based slot) and **21 generation bits**. Generation starts at **1**; handle **0** is invalid.
- `despawn` marks an entity pending-retired. It is no longer alive or returned by queries, and its slot is not reusable until `flush_world` processes retired entities.
- When an entity reaches the maximum 21-bit generation, flushing it makes its slot a permanent tombstone; it is not reused, preventing generation wraparound from making an old handle valid again.
- `query_next` scans from the supplied slot and returns the next matching slot, or `UINT32_MAX` when no match remains. Required and excluded masks are each passed as low/high 32-bit words.

These are implementation limits and lifecycle rules, not formal proofs of ECS correctness.

## Formal properties

The formal `LAWS`/`PROOF` suite covers only the pure mathematical core in `src/math_mem.bend` (`math_mem`): `checked_add`, `checked_mul`, `align_up`, `is_in_bounds`, and `is_power_of_two`. It proves the stated concrete laws for zero identities, aligned-value preservation, exact bounds, and power-of-two classification. Nonzero overflow and rounding behavior are covered by runtime unit tests, not claimed as universal theorems.

The proof suite is checked with **Bend 2.0.41** using `bend PROOF.bend`. The normal Bend proof checker accepts these exact laws. Bend 2.0.41's optional `--verdict` kernel currently reports `out of fuel` on the `checked_add` proof because of the U32 maximum constant; this release does not claim independent kernel verification. The laws do not prove ECS behavior, C FFI behavior, pointer validity, allocator correctness, operating-system calls, or physical memory availability. ECS, C FFI, and OS-facing behavior are checked with unit/integration tests and CI; they are not formally proven.

## Build and verification

- `make test`: native tests, Bend unit tests, the math proof checker, ECS tests (`test_ecs`), and the `example-ecs` build-and-run target (requires Bend 2.0.41).
- `make ui-demo`: build and run the immediate-mode UI demo on the GLFW/OpenGL fallback (requires GLFW, OpenGL, and Bend 2.0.41). The native UI behavior test is headless and runs as part of `make test`; `make core` and `make io` remain free of graphics dependencies.
- `make ui-demo-vk`: build and run the same UI over the existing Vulkan overlay path (requires GLFW, Vulkan, and Bend 2.0.41). `make core` and `make io` remain free of graphics dependencies.
- `make bench`: run the 100,000- and 1,000,000-particle allocation cases.
- `BEND_MEM_BENCH_50M=1 make bench`: additionally run the 50,000,000-particle case.
- `build.bat`: run native checks and the Bend suite through WSL.
- `build.bat bench`: run the particle benchmark through WSL; set `BEND_MEM_BENCH_50M=1` to include 50,000,000 particles.

The Makefile defaults to `CC=clang`; local Linux builds use Clang. The particle layout uses two `BufferVec3` buffers (positions and velocities), for a requested payload of 24 bytes per particle. The benchmark reports the requested payload size and allocation time; it is not a physical-RAM or throughput benchmark.

## Known limitations

- Formal proofs cover only the explicit pure math laws in `src/math_mem.bend`; they do not prove the whole allocator, ECS, C FFI, or OS layer.
- BFlux is CPU-only in v2.0: the GPU path is not implemented. Raycast does not support capsules, and particle resolution is a single pass without iterative solving for stacked contacts.
- ECS and native integration behavior is covered by tests and CI, not formal verification.
- The benchmark measures buffer allocation time and requested payload bytes, not particle simulation throughput or resident physical memory.
- Thread safety and multi-size pools are outside the current scope.
- Bend 2.0.41 is run in Linux CI; Windows uses WSL for Bend tests and proofs.
