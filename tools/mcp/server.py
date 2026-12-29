#!/usr/bin/env python3
"""Minimal MCP server (stdio, JSON-RPC 2.0) exposing bend-mem build and GPU tools.

Messages are newline-delimited JSON on stdin/stdout. Logs never go to stdout.
"""

from __future__ import annotations

import json
import sys
from typing import IO, Optional

from bend_tools import TOOLS, ToolError

PROTOCOL_VERSION = "2025-06-18"
SUPPORTED_VERSIONS = ("2025-06-18", "2025-03-26", "2024-11-05")
SERVER_INFO = {"name": "bend-mem", "version": "2.0.0"}

PARSE_ERROR = -32700
INVALID_REQUEST = -32600
METHOD_NOT_FOUND = -32601
INVALID_PARAMS = -32602
INTERNAL_ERROR = -32603


class RpcError(Exception):
    def __init__(self, code: int, message: str):
        super().__init__(message)
        self.code = code
        self.message = message


def _initialize(params: dict) -> dict:
    requested = params.get("protocolVersion")
    if not isinstance(requested, str):
        raise RpcError(INVALID_PARAMS, "initialize requires string protocolVersion")
    version = requested if requested in SUPPORTED_VERSIONS else PROTOCOL_VERSION
    return {
        "protocolVersion": version,
        "capabilities": {"tools": {}},
        "serverInfo": SERVER_INFO,
    }


def _list_tools(_params: dict) -> dict:
    return {
        "tools": [
            {
                "name": name,
                "description": tool.description,
                "inputSchema": {"type": "object", "properties": {}, "additionalProperties": False},
            }
            for name, tool in TOOLS.items()
        ]
    }


def _call_tool(params: dict) -> dict:
    name = params.get("name")
    if not isinstance(name, str) or name not in TOOLS:
        raise RpcError(INVALID_PARAMS, f"unknown tool: {name!r}")
    arguments = params.get("arguments", {})
    if not isinstance(arguments, dict) or arguments:
        raise RpcError(INVALID_PARAMS, f"tool {name} takes no arguments")
    try:
        result = TOOLS[name].handler()
    except ToolError as exc:
        return {"content": [{"type": "text", "text": str(exc)}], "isError": True}
    return {
        "content": [{"type": "text", "text": json.dumps(result, ensure_ascii=False)}],
        "structuredContent": result,
        "isError": False,
    }


METHODS = {
    "initialize": _initialize,
    "ping": lambda _params: {},
    "tools/list": _list_tools,
    "tools/call": _call_tool,
}


def handle_message(message) -> Optional[dict]:
    """Return a JSON-RPC response for a request, or None for notifications."""
    if not isinstance(message, dict) or message.get("jsonrpc") != "2.0" or not isinstance(message.get("method"), str):
        return _error(None, INVALID_REQUEST, "invalid JSON-RPC request")
    is_notification = "id" not in message
    request_id = message.get("id")
    method = message["method"]
    params = message.get("params", {})
    if not isinstance(params, dict):
        return None if is_notification else _error(request_id, INVALID_PARAMS, "params must be an object")
    handler = METHODS.get(method)
    if handler is None:
        return None if is_notification else _error(request_id, METHOD_NOT_FOUND, f"method not found: {method}")
    try:
        result = handler(params)
    except RpcError as exc:
        return None if is_notification else _error(request_id, exc.code, exc.message)
    except Exception as exc:  # noqa: BLE001 - never crash the stdio loop on a handler bug
        return None if is_notification else _error(request_id, INTERNAL_ERROR, f"internal error: {exc}")
    if is_notification:
        return None
    return {"jsonrpc": "2.0", "id": request_id, "result": result}


def _error(request_id, code: int, message: str) -> dict:
    return {"jsonrpc": "2.0", "id": request_id, "error": {"code": code, "message": message}}


def handle_line(line: str) -> Optional[str]:
    """Process one stdin line (single message or batch) and return the encoded response."""
    try:
        payload = json.loads(line)
    except json.JSONDecodeError:
        return json.dumps(_error(None, PARSE_ERROR, "parse error"))
    if isinstance(payload, list):
        if not payload:
            return json.dumps(_error(None, INVALID_REQUEST, "empty batch"))
        responses = [r for r in (handle_message(m) for m in payload) if r is not None]
        return json.dumps(responses) if responses else None
    response = handle_message(payload)
    return json.dumps(response) if response is not None else None


def serve(stdin: IO[str], stdout: IO[str]) -> None:
    for line in stdin:
        line = line.strip()
        if not line:
            continue
        response = handle_line(line)
        if response is not None:
            stdout.write(response + "\n")
            stdout.flush()


if __name__ == "__main__":
    serve(sys.stdin, sys.stdout)
