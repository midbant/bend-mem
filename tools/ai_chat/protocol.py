"""Dialogue message contract for the bend-mem AI chat (stdlib only).

A message is a plain record that any front end (console, GUI, web) can render
without knowing how it was produced. Serialization is JSON-compatible.
"""

from __future__ import annotations

import json
from dataclasses import dataclass, field
from datetime import datetime, timezone
from typing import Any, Mapping, Optional

ROLE_USER = "user"
ROLE_ASSISTANT = "assistant"
ROLE_TOOL = "tool"
ROLES = (ROLE_USER, ROLE_ASSISTANT, ROLE_TOOL)

STATUS_OK = "ok"
STATUS_ERROR = "error"
STATUSES = (STATUS_OK, STATUS_ERROR)

_FIELDS = ("role", "content", "tool_name", "tool_result", "status", "timestamp", "metadata")


def utc_timestamp() -> str:
    return datetime.now(timezone.utc).isoformat(timespec="milliseconds")


@dataclass(frozen=True)
class Message:
    """One dialogue entry.

    Invariants: ``tool_name`` is set exactly for ``tool`` messages; ``tool_result``
    is only allowed on ``tool`` messages and must be a JSON object when present.
    """

    role: str
    content: str
    tool_name: Optional[str] = None
    tool_result: Optional[dict] = None
    status: str = STATUS_OK
    timestamp: str = field(default_factory=utc_timestamp)
    metadata: dict = field(default_factory=dict)

    def __post_init__(self) -> None:
        if self.role not in ROLES:
            raise ValueError(f"invalid role: {self.role!r}")
        if not isinstance(self.content, str):
            raise ValueError("content must be a string")
        if self.status not in STATUSES:
            raise ValueError(f"invalid status: {self.status!r}")
        if not isinstance(self.timestamp, str) or not self.timestamp:
            raise ValueError("timestamp must be a non-empty string")
        if not isinstance(self.metadata, dict):
            raise ValueError("metadata must be an object")
        if self.role == ROLE_TOOL:
            if not isinstance(self.tool_name, str) or not self.tool_name:
                raise ValueError("tool messages require tool_name")
        elif self.tool_name is not None:
            raise ValueError("tool_name is only allowed on tool messages")
        if self.tool_result is not None:
            if self.role != ROLE_TOOL:
                raise ValueError("tool_result is only allowed on tool messages")
            if not isinstance(self.tool_result, dict):
                raise ValueError("tool_result must be an object")

    def to_dict(self) -> dict:
        return {
            "role": self.role,
            "content": self.content,
            "tool_name": self.tool_name,
            "tool_result": self.tool_result,
            "status": self.status,
            "timestamp": self.timestamp,
            "metadata": dict(self.metadata),
        }

    def to_json(self) -> str:
        return json.dumps(self.to_dict(), ensure_ascii=False, sort_keys=True)


def message_from_dict(data: Mapping[str, Any]) -> Message:
    """Build a Message from a dict produced by ``Message.to_dict``.

    Unknown keys are rejected so that schema drift is detected early.
    """
    if not isinstance(data, Mapping):
        raise ValueError("message must be an object")
    unknown = set(data) - set(_FIELDS)
    if unknown:
        raise ValueError(f"unknown message fields: {sorted(unknown)}")
    if "role" not in data or "content" not in data:
        raise ValueError("message requires role and content")
    kwargs = {key: data[key] for key in _FIELDS if key in data}
    return Message(**kwargs)


def user_message(text: str, *, timestamp: Optional[str] = None, metadata: Optional[dict] = None) -> Message:
    return Message(
        role=ROLE_USER,
        content=text,
        timestamp=timestamp or utc_timestamp(),
        metadata=dict(metadata or {}),
    )


def assistant_message(
    text: str,
    *,
    status: str = STATUS_OK,
    timestamp: Optional[str] = None,
    metadata: Optional[dict] = None,
) -> Message:
    return Message(
        role=ROLE_ASSISTANT,
        content=text,
        status=status,
        timestamp=timestamp or utc_timestamp(),
        metadata=dict(metadata or {}),
    )


def tool_message(
    tool_name: str,
    content: str,
    *,
    tool_result: Optional[dict] = None,
    status: str = STATUS_OK,
    timestamp: Optional[str] = None,
    metadata: Optional[dict] = None,
) -> Message:
    return Message(
        role=ROLE_TOOL,
        content=content,
        tool_name=tool_name,
        tool_result=tool_result,
        status=status,
        timestamp=timestamp or utc_timestamp(),
        metadata=dict(metadata or {}),
    )
