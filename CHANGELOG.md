# Changelog

All notable changes to bend-SDK are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to Semantic Versioning (https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Changed

- Prepare the 2.0 public name migration from bend-mem to bend-SDK without
  changing the GitHub repository slug or existing native C identifiers.

### Deprecated

- Mark `src/bend_mem.bend` as a compatibility entrypoint; prefer
  `src/bend_sdk.bend`.

### Added

- Baseline project license, changelog, and `llms.txt` documentation.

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
