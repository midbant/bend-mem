# bend-mem MCP server

A minimal [Model Context Protocol](https://modelcontextprotocol.io) server over stdio (JSON-RPC 2.0, newline-delimited). It uses only the Python 3 standard library and exposes nine tools for building, testing, inspecting, and documenting bend-mem (see Tools).

## Run

From the repository root:

```sh
python3 tools/mcp/server.py
```

Example session (one JSON message per line):

```json
{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"example","version":"0"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}
{"jsonrpc":"2.0","id":2,"method":"tools/list"}
{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"inspect_gpu_limits","arguments":{}}}
```

Register it in an MCP client with a command of `python3` and args `["tools/mcp/server.py"]`, working directory set to the repository root.

## Tools

Arguments are checked against each tool's JSON schema (type, enum, required, maxLength); unknown arguments are rejected. Commands run from fixed argv lists with no shell. Paths are relative to the repository root.

| Tool | Arguments | Result |
| --- | --- | --- |
| `inspect_ui_api` | none | Read-only inventory of native and Bend UI Engine functions and text styles; explicitly reports that runtime control is not yet connected. |
| `run_tests` | none | runs `make test`: `status`, `exit_code`, `duration_s`, tail of `stdout`/`stderr` |
| `build_shaders` | none | runs `make shaders`: `status`, tails, `artifacts` (SPIR-V files and sizes) |
| `inspect_gpu_limits` | none | reads `native/gpu_limits.h`, `native/particle_codec.h`: constants, fields, `particle_layout` with `layout_valid` |
| `run_1m_parity` | none | runs `make gpu-1m-test`: `match`, `verdict`, `gpu_ms`, `device`, `exact_words`, `phase_mismatch`, `outside_tolerance` |
| `read_sdk_docs` | `topic`: `llms` (default), `readme`, `modules`, `examples`; `path` (only with `examples`, a `.bend` file under `examples/`) | `llms`/`readme`: text; `modules`: `defs` and `native_imports` per `src/*.bend`; `examples`: file list or one example |
| `scan_assets` | `path` (default `.`, a folder inside the repository) | `counts` and `assets` (`path`, `kind`, `bytes`) for `.glb`/`.gltf`/`.obj`, `.png`/`.jpg`/`.jpeg`/`.ktx`/`.dds`, `.wav`/`.ogg`/`.mp3`/`.flac`; skips `.git`, `build`, `node_modules` |
| `verify_proofs` | none | runs `bend PROOF.bend` (the `BEND` environment variable selects the compiler): `status`, tails |
| `build_app` | `target`: `app`, `ecs_turn_based`, `particles_bench` | runs `make app` or `make build/<target>`: `status`, `artifact`, `artifact_bytes`, bend/clang tails |

Limits: text from `read_sdk_docs` is capped at 20000 bytes, `scan_assets` lists at most 500 entries (counts cover all), and command output is limited to the last 4000 characters per stream. Each command is killed after 30 minutes. Paths that are absolute, contain `..`, or resolve outside the repository are rejected. The build target is chosen from a fixed list, so no source or output path can be passed to `make`.

Tool failures (missing `make`, bad path, unknown target) return `isError: true`; a failed build or proof run returns `status: failed` with the logs. Protocol errors use the standard JSON-RPC codes.

## Tests

The unit tests cover the protocol, argument validation, each tool (with command runners mocked and a temporary repository tree), and a stdio subprocess session. They run as part of `make test`, or on their own:

```sh
make mcp-test
```
