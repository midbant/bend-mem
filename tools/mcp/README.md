# bend-mem MCP server

A minimal [Model Context Protocol](https://modelcontextprotocol.io) server over stdio (JSON-RPC 2.0, newline-delimited). It uses only the Python 3 standard library and exposes four tools for building, testing, and inspecting bend-mem.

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

Every tool takes no arguments. Each one runs a fixed command with no shell.

| Tool | Command | Result |
| --- | --- | --- |
| `run_tests` | `make test` | `status`, `exit_code`, `duration_s`, tail of `stdout`/`stderr` |
| `build_shaders` | `make shaders` | `status`, tails, `artifacts` (SPIR-V files and sizes) |
| `inspect_gpu_limits` | reads `native/gpu_limits.h`, `native/particle_codec.h` | `constants`, `gpu_limits` fields and checks, `particle_layout` with `layout_valid` |
| `run_1m_parity` | `make gpu-1m-test` | `match`, `verdict`, `gpu_ms`, `device`, `exact_words`, `phase_mismatch`, `outside_tolerance` |

Command output is limited to the last 4000 characters per stream and each command is killed after 30 minutes. Tool failures (missing `make`, missing headers) return `isError: true`. Protocol errors use the standard JSON-RPC codes.

## Tests

The unit tests cover the protocol (`initialize`, `tools/list`, `tools/call`, error handling) and the tool parsers, with command runners mocked. They run as part of `make test`, or on their own:

```sh
make mcp-test
```
