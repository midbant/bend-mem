"""Stdio JSON-RPC 2.0 client for the bend-mem MCP server (stdlib only).

The server is started as a subprocess without a shell. A reader thread moves
stdout lines into a queue so every request can honour a deadline. Stderr is
drained in the background and its tail is attached to transport errors.
"""

from __future__ import annotations

import collections
import itertools
import json
import queue
import subprocess
import sys
import threading
import time
from pathlib import Path
from typing import Any, Callable, Optional, Sequence

REPO_ROOT = Path(__file__).resolve().parents[2]
SERVER_PATH = REPO_ROOT / "tools" / "mcp" / "server.py"
PROTOCOL_VERSION = "2025-06-18"
CLIENT_INFO = {"name": "bend-mem-ai-chat", "version": "2.0.0"}
DEFAULT_TIMEOUT = 30.0
# The server kills each build/test command after 1800 s, so allow a margin on top.
DEFAULT_TOOL_TIMEOUT = 1860.0
CLOSE_GRACE_S = 5.0
STDERR_TAIL_LINES = 20

Launcher = Callable[..., Any]


class McpError(Exception):
    """Base class for all client failures."""


class McpTransportError(McpError):
    """The server process cannot be started, written to, or has exited."""


class McpTimeoutError(McpError):
    """The server did not answer within the deadline."""


class McpProtocolError(McpError):
    """The server sent something that is not a valid JSON-RPC response."""


class McpRpcError(McpError):
    """The server answered with a JSON-RPC error object."""

    def __init__(self, code: int, message: str, data: Any = None):
        super().__init__(f"JSON-RPC error {code}: {message}")
        self.code = code
        self.message = message
        self.data = data


class McpClient:
    def __init__(
        self,
        argv: Optional[Sequence[str]] = None,
        *,
        cwd: Path = REPO_ROOT,
        timeout: float = DEFAULT_TIMEOUT,
        tool_timeout: float = DEFAULT_TOOL_TIMEOUT,
        launcher: Launcher = subprocess.Popen,
    ):
        if argv is None:
            argv = (sys.executable, str(SERVER_PATH))
        argv = tuple(argv)
        if not argv or not all(isinstance(part, str) for part in argv):
            raise ValueError("argv must be a non-empty sequence of strings")
        if timeout <= 0 or tool_timeout <= 0:
            raise ValueError("timeouts must be positive")
        self._argv = argv
        self._cwd = cwd
        self._timeout = timeout
        self._tool_timeout = tool_timeout
        self._launcher = launcher
        self._proc: Any = None
        self._lines: queue.Queue = queue.Queue()
        self._stderr: collections.deque = collections.deque(maxlen=STDERR_TAIL_LINES)
        self._threads: list = []
        self._ids = itertools.count(1)
        self._eof = False
        self._closed = False

    def __enter__(self) -> "McpClient":
        self.start()
        return self

    def __exit__(self, *exc_info) -> None:
        self.close()

    def start(self) -> None:
        if self._closed:
            raise McpTransportError("client is closed")
        if self._proc is not None:
            return
        try:
            proc = self._launcher(
                list(self._argv),
                cwd=str(self._cwd),
                stdin=subprocess.PIPE,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                shell=False,
                encoding="utf-8",
                errors="replace",
                bufsize=1,
            )
        except OSError as exc:
            raise McpTransportError(f"cannot start server {' '.join(self._argv)!r}: {exc}") from exc
        self._proc = proc
        self._lines = queue.Queue()
        self._threads = [
            threading.Thread(target=self._pump_stdout, args=(proc, self._lines), daemon=True),
            threading.Thread(target=self._pump_stderr, args=(proc,), daemon=True),
        ]
        for thread in self._threads:
            thread.start()

    def initialize(self) -> dict:
        result = self.request(
            "initialize",
            {"protocolVersion": PROTOCOL_VERSION, "capabilities": {}, "clientInfo": CLIENT_INFO},
        )
        if not isinstance(result, dict) or not isinstance(result.get("protocolVersion"), str):
            raise McpProtocolError("initialize result lacks protocolVersion")
        self.notify("notifications/initialized")
        return result

    def list_tools(self) -> list:
        result = self.request("tools/list")
        tools = result.get("tools") if isinstance(result, dict) else None
        if not isinstance(tools, list) or not all(
            isinstance(tool, dict) and isinstance(tool.get("name"), str) for tool in tools
        ):
            raise McpProtocolError("tools/list result is malformed")
        return tools

    def call_tool(self, name: str, arguments: Optional[dict] = None) -> dict:
        if not isinstance(name, str) or not name:
            raise ValueError("tool name must be a non-empty string")
        result = self.request(
            "tools/call",
            {"name": name, "arguments": dict(arguments or {})},
            timeout=self._tool_timeout,
        )
        if not (
            isinstance(result, dict)
            and isinstance(result.get("content"), list)
            and isinstance(result.get("isError"), bool)
        ):
            raise McpProtocolError(f"tools/call result for {name!r} is malformed")
        return result

    def request(self, method: str, params: Optional[dict] = None, *, timeout: Optional[float] = None) -> Any:
        self.start()
        self._ensure_alive()
        request_id = next(self._ids)
        message: dict = {"jsonrpc": "2.0", "id": request_id, "method": method}
        if params is not None:
            message["params"] = params
        self._send(message)
        limit = self._timeout if timeout is None else timeout
        deadline = time.monotonic() + limit
        while True:
            remaining = max(deadline - time.monotonic(), 0.0)
            try:
                line = self._lines.get(timeout=remaining)
            except queue.Empty:
                raise McpTimeoutError(f"no response to {method!r} within {limit:g}s") from None
            if line is None:
                self._eof = True
                raise McpTransportError(f"server closed its output during {method!r}{self._stderr_detail()}")
            if not line.strip():
                continue
            response = self._parse(line)
            # Notifications and responses to requests that already timed out are skipped.
            if response.get("id") != request_id:
                continue
            if "error" in response:
                error = response["error"]
                if not isinstance(error, dict) or not isinstance(error.get("code"), int):
                    raise McpProtocolError("malformed JSON-RPC error object")
                raise McpRpcError(error["code"], str(error.get("message", "")), error.get("data"))
            if "result" not in response:
                raise McpProtocolError(f"response to {method!r} has neither result nor error")
            return response["result"]

    def notify(self, method: str, params: Optional[dict] = None) -> None:
        self.start()
        self._ensure_alive()
        message: dict = {"jsonrpc": "2.0", "method": method}
        if params is not None:
            message["params"] = params
        self._send(message)

    def close(self) -> None:
        """Ask the server to exit by closing stdin, then escalate if it does not."""
        if self._closed:
            return
        self._closed = True
        proc = self._proc
        if proc is None:
            return
        try:
            proc.stdin.close()
        except (OSError, ValueError):
            pass
        try:
            proc.wait(timeout=CLOSE_GRACE_S)
        except subprocess.TimeoutExpired:
            proc.terminate()
            try:
                proc.wait(timeout=CLOSE_GRACE_S)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
        for thread in self._threads:
            thread.join(timeout=CLOSE_GRACE_S)
        for stream in (proc.stdout, proc.stderr):
            try:
                stream.close()
            except (OSError, ValueError):
                pass

    def _ensure_alive(self) -> None:
        proc = self._proc
        if self._eof or proc.poll() is not None:
            raise McpTransportError(f"server is not running{self._stderr_detail()}")

    def _send(self, message: dict) -> None:
        data = json.dumps(message, ensure_ascii=False) + "\n"
        try:
            self._proc.stdin.write(data)
            self._proc.stdin.flush()
        except (OSError, ValueError) as exc:
            raise McpTransportError(f"cannot write to server: {exc}{self._stderr_detail()}") from exc

    def _parse(self, line: str) -> dict:
        try:
            response = json.loads(line)
        except json.JSONDecodeError as exc:
            raise McpProtocolError(f"invalid JSON from server: {line.strip()[:200]!r}") from exc
        if not isinstance(response, dict) or response.get("jsonrpc") != "2.0":
            raise McpProtocolError(f"not a JSON-RPC 2.0 message: {line.strip()[:200]!r}")
        return response

    def _stderr_detail(self) -> str:
        tail = "\n".join(self._stderr)
        return f"; server stderr:\n{tail}" if tail else ""

    @staticmethod
    def _pump_stdout(proc: Any, lines: queue.Queue) -> None:
        try:
            for line in iter(proc.stdout.readline, ""):
                lines.put(line)
        except (OSError, ValueError):
            pass
        finally:
            lines.put(None)

    def _pump_stderr(self, proc: Any) -> None:
        try:
            for line in iter(proc.stderr.readline, ""):
                self._stderr.append(line.rstrip())
        except (OSError, ValueError):
            pass
