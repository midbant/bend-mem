"""Console front end for the bend-mem AI chat: REPL and one-shot mode (stdlib only).

Usage (from the repository root):
    python3 tools/ai_chat/cli.py                  # interactive REPL
    python3 tools/ai_chat/cli.py run tests        # run one command and exit
    python3 tools/ai_chat/cli.py /limits          # slash commands work too
"""

from __future__ import annotations

import argparse
import sys
from typing import Any, Callable, List, Optional, TextIO

import router
from mcp_client import McpClient, McpError, McpTransportError
from protocol import (
    STATUS_ERROR,
    STATUS_OK,
    Message,
    assistant_message,
    tool_message,
    user_message,
)

SUMMARY_TAIL_LINES = 20
PROMPT = "bend-mem> "


def _text_of(result: dict) -> str:
    parts = [item.get("text", "") for item in result.get("content", []) if isinstance(item, dict)]
    return "\n".join(part for part in parts if part)


def _tail(text: str) -> str:
    lines = [line for line in text.splitlines() if line.strip()]
    return "\n".join(lines[-SUMMARY_TAIL_LINES:])


def _tool_outcome(name: str, result: dict) -> tuple:
    """Return (status, content, structured) for an MCP tools/call result."""
    text = _text_of(result)
    structured = result.get("structuredContent")
    if not isinstance(structured, dict):
        structured = None
    if result["isError"]:
        return STATUS_ERROR, text, structured
    if structured is None:
        return STATUS_OK, text, None
    if "status" in structured:
        passed = structured["status"] == "passed"
        header = f"{name}: {structured['status']}"
        if "exit_code" in structured:
            header += f" (exit {structured['exit_code']}, {structured.get('duration_s', 0)}s)"
        if passed:
            return STATUS_OK, header, structured
        output = structured.get("stderr", {}).get("text") or structured.get("stdout", {}).get("text", "")
        tail = _tail(output)
        return STATUS_ERROR, f"{header}\n{tail}" if tail else header, structured
    layout = structured.get("particle_layout")
    if isinstance(layout, dict):
        valid = layout.get("layout_valid") is True
        status = STATUS_OK if valid else STATUS_ERROR
        summary = (
            f"{name}: layout_valid={layout.get('layout_valid')}, "
            f"{len(structured.get('constants', {}))} constants, "
            f"{len(layout.get('fields', []))} layout fields"
        )
        errors = layout.get("errors", [])
        if errors:
            summary += "\n" + "\n".join(f"  - {error}" for error in errors)
        return status, summary, structured
    return STATUS_OK, text, structured


class ChatSession:
    """Routes user input to commands and keeps the dialogue history.

    The MCP client is created and initialized on the first tool call, and is
    dropped after a transport failure so the next call starts a fresh server.
    """

    def __init__(self, client_factory: Callable[[], Any] = McpClient):
        self._factory = client_factory
        self._client: Any = None
        self.history: List[Message] = []

    def submit(self, text: str) -> List[Message]:
        decision = router.route(text)
        if decision.kind == router.KIND_EMPTY:
            return []
        produced = [user_message(text.strip())]
        if decision.kind == router.KIND_TOOL:
            produced.append(self._run_tool(decision.tool))
        elif decision.kind == router.KIND_HELP:
            produced.append(assistant_message(router.help_text()))
        elif decision.kind == router.KIND_EXIT:
            produced.append(assistant_message("Bye."))
        else:
            produced.append(assistant_message(decision.text, status=STATUS_ERROR))
        self.history.extend(produced)
        return produced

    def close(self) -> None:
        if self._client is not None:
            self._client.close()
            self._client = None

    def _run_tool(self, name: str) -> Message:
        try:
            client = self._ensure_client()
            result = client.call_tool(name)
        except McpError as exc:
            if isinstance(exc, McpTransportError):
                self.close()
            return tool_message(
                name,
                f"{name} failed: {exc}",
                status=STATUS_ERROR,
                metadata={"error": type(exc).__name__},
            )
        status, content, structured = _tool_outcome(name, result)
        return tool_message(name, content, tool_result=structured, status=status)

    def _ensure_client(self) -> Any:
        if self._client is None:
            client = self._factory()
            try:
                client.initialize()
            except BaseException:
                client.close()
                raise
            self._client = client
        return self._client


def render_message(message: Message) -> str:
    if message.role == "user":
        return f"> {message.content}"
    if message.role == "tool":
        return f"[{message.tool_name}] {message.content}"
    if message.status == STATUS_ERROR:
        return f"error: {message.content}"
    return message.content


def run_once(session: ChatSession, text: str, out: TextIO) -> int:
    messages = session.submit(text)
    if not messages:
        out.write("nothing to run; give a command such as 'run tests' or /help\n")
        return 1
    for message in messages:
        if message.role != "user":
            out.write(render_message(message) + "\n")
    return 1 if any(m.status == STATUS_ERROR for m in messages) else 0


def repl(session: ChatSession, read: Callable[[str], str], out: TextIO) -> int:
    out.write("bend-mem AI chat. Type /help for commands, /exit to quit.\n")
    while True:
        try:
            line = read(PROMPT)
        except (EOFError, KeyboardInterrupt):
            out.write("\n")
            return 0
        if router.route(line).kind == router.KIND_EXIT:
            return 0
        for message in session.submit(line):
            if message.role != "user":
                out.write(render_message(message) + "\n")


def main(argv: Optional[List[str]] = None, *, out: TextIO = sys.stdout, read: Callable[[str], str] = input) -> int:
    parser = argparse.ArgumentParser(
        prog="bend-mem-chat",
        description="Console AI chat over the bend-mem MCP server. Without arguments starts a REPL.",
    )
    parser.add_argument("command", nargs="*", help="run a single command and exit, e.g. 'run tests' or '/limits'")
    args = parser.parse_args(argv)
    session = ChatSession()
    try:
        if args.command:
            return run_once(session, " ".join(args.command), out)
        return repl(session, read, out)
    except KeyboardInterrupt:
        out.write("\ninterrupted\n")
        return 130
    finally:
        session.close()


if __name__ == "__main__":
    sys.exit(main())
