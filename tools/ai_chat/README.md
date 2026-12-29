# bend-mem AI chat (console)

A console chat layer over the bend-mem MCP server (`tools/mcp/server.py`). It is stdlib-only, has no GUI and no LLM dependency: input is routed deterministically to the four MCP tools.

## Run

From the repository root:

```sh
python3 tools/ai_chat/cli.py                 # interactive REPL
python3 tools/ai_chat/cli.py run tests       # one command, then exit
python3 tools/ai_chat/cli.py /limits         # slash commands work in both modes
```

Example REPL session:

```text
bend-mem AI chat. Type /help for commands, /exit to quit.
bend-mem> gpu limits
[inspect_gpu_limits] inspect_gpu_limits: layout_valid=True, 6 constants, 7 layout fields
bend-mem> make coffee
error: I don't understand 'make coffee'. Type /help for the list of commands.
bend-mem> /exit
```

Exit status of one-shot mode: `0` on success, `1` if the command is unknown or the tool failed.

## Commands

| Command | Phrases | Tool |
| --- | --- | --- |
| `/tests`, `/test`, `/run_tests` | "run tests" | `run_tests` (`make test`) |
| `/shaders`, `/build_shaders` | "build shaders" | `build_shaders` (`make shaders`) |
| `/limits`, `/gpu`, `/inspect_gpu_limits` | "gpu limits" | `inspect_gpu_limits` |
| `/parity`, `/run_1m_parity` | "run 1m parity" | `run_1m_parity` (`make gpu-1m-test`) |
| `/help`, `/exit` | `help`, `exit` | — |

Plain phrases are matched by keyword overlap. A phrase that matches two tools equally well is reported as ambiguous, and the user is asked to use a slash command.

## Modules

- `mcp_client.py`: `McpClient` speaks newline-delimited JSON-RPC 2.0 over the server's stdin/stdout. It starts the process with an argv list and no shell, and provides `initialize`, `list_tools`, `call_tool`, and `close`. Reads run on a background thread, so every request has a deadline (`McpTimeoutError`). Server exit raises `McpTransportError` with the tail of stderr. `close()` closes stdin, then terminates and kills the server if it does not exit.
- `protocol.py`: the dialogue contract (`Message`). Front ends render these records without knowing how they were produced.
- `router.py`: the command table and phrase scoring.
- `cli.py`: `ChatSession` (routing, lazy server start, history) and the REPL and one-shot front ends.

## Message format

Every entry is a `Message` with these fields. `Message.to_dict()` and `message_from_dict()` convert to and from a JSON object.

| Field | Type | Notes |
| --- | --- | --- |
| `role` | `"user"`, `"assistant"`, `"tool"` | required |
| `content` | string | text to display; for tools, a short summary |
| `tool_name` | string or null | required for `tool`, forbidden otherwise |
| `tool_result` | object or null | the MCP `structuredContent`; only on `tool` messages |
| `status` | `"ok"` or `"error"` | failed tool runs and unknown commands are `error` |
| `timestamp` | ISO 8601 UTC string | set at creation |
| `metadata` | object | free-form extras, `{}` by default |

Example tool message:

```json
{"content": "run_tests: passed (exit 0, 42.1s)", "metadata": {}, "role": "tool", "status": "ok", "timestamp": "2026-01-01T00:00:00.000+00:00", "tool_name": "run_tests", "tool_result": {"status": "passed", "exit_code": 0}}
```

## Tests

```sh
make ai-chat-test
```

The tests cover the message contract, router, client behaviour (mocked subprocess: handshake, JSON-RPC errors, timeouts, EOF, shutdown escalation), session and CLI logic, and one smoke test against the real `tools/mcp/server.py`. `make test` runs them too.
