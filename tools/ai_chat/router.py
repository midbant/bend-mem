"""Deterministic command router for the bend-mem AI chat (stdlib only).

Routing is table-driven and has no model or network dependency:
* slash commands (``/tests``) are matched exactly;
* plain phrases are scored by keyword overlap with each tool; ties are reported as ambiguous.
"""

from __future__ import annotations

import re
from dataclasses import dataclass
from typing import Optional

KIND_TOOL = "tool"
KIND_HELP = "help"
KIND_EXIT = "exit"
KIND_EMPTY = "empty"
KIND_UNKNOWN = "unknown"

HELP_PHRASES = frozenset({"help", "?", "помощь", "справка"})
EXIT_PHRASES = frozenset({"exit", "quit", "q", "bye", "выход"})
_TOKEN = re.compile(r"[0-9a-zа-яё_]+")


@dataclass(frozen=True)
class ToolSpec:
    name: str
    command: str
    aliases: tuple
    keywords: frozenset
    summary: str


@dataclass(frozen=True)
class Route:
    kind: str
    tool: Optional[str] = None
    text: str = ""


TOOL_SPECS = (
    ToolSpec(
        name="run_tests",
        command="/tests",
        aliases=("/test",),
        keywords=frozenset({"test", "tests", "testing", "тест", "тесты", "тестов"}),
        summary="run the full test suite (make test)",
    ),
    ToolSpec(
        name="build_shaders",
        command="/shaders",
        aliases=(),
        keywords=frozenset({"shader", "shaders", "glsl", "spirv", "шейдер", "шейдеры", "шейдеров"}),
        summary="compile GLSL shaders to SPIR-V (make shaders)",
    ),
    ToolSpec(
        name="inspect_gpu_limits",
        command="/limits",
        aliases=("/gpu",),
        keywords=frozenset({"limit", "limits", "gpu", "лимит", "лимиты"}),
        summary="show GPU budget, workgroup and particle layout",
    ),
    ToolSpec(
        name="run_1m_parity",
        command="/parity",
        aliases=(),
        keywords=frozenset({"parity", "паритет", "1m"}),
        summary="run the 1M uvec2 GPU parity check (make gpu-1m-test)",
    ),
)

_BY_NAME = {spec.name: spec for spec in TOOL_SPECS}
_SLASH = {}
for _spec in TOOL_SPECS:
    for _alias in (_spec.command, *_spec.aliases, f"/{_spec.name}"):
        _SLASH[_alias] = _spec.name


def tool_names() -> tuple:
    return tuple(spec.name for spec in TOOL_SPECS)


def route(raw: str) -> Route:
    text = raw.strip()
    if not text:
        return Route(KIND_EMPTY)
    lowered = text.lower()
    if lowered.startswith("/"):
        return _route_slash(lowered)
    if lowered in HELP_PHRASES:
        return Route(KIND_HELP)
    if lowered in EXIT_PHRASES:
        return Route(KIND_EXIT)
    return _route_phrase(lowered, text)


def _route_slash(lowered: str) -> Route:
    parts = lowered.split()
    command = parts[0]
    if len(parts) > 1:
        return Route(KIND_UNKNOWN, text=f"{command} takes no arguments. Type /help for the list of commands.")
    if command in ("/help", "/?"):
        return Route(KIND_HELP)
    if command in ("/exit", "/quit"):
        return Route(KIND_EXIT)
    if command in _SLASH:
        return Route(KIND_TOOL, tool=_SLASH[command])
    return Route(KIND_UNKNOWN, text=f"Unknown command {command!r}. Type /help for the list of commands.")


def _route_phrase(lowered: str, original: str) -> Route:
    tokens = set(_TOKEN.findall(lowered))
    scores = {spec.name: len(tokens & (spec.keywords | {spec.name})) for spec in TOOL_SPECS}
    best = max(scores.values())
    if best == 0:
        return Route(KIND_UNKNOWN, text=_unknown_text(original))
    winners = [name for name, score in scores.items() if score == best]
    if len(winners) > 1:
        options = ", ".join(_BY_NAME[name].command for name in winners)
        return Route(KIND_UNKNOWN, text=f"{original!r} is ambiguous; use one of: {options}.")
    return Route(KIND_TOOL, tool=winners[0])


def _unknown_text(original: str) -> str:
    return f"I don't understand {original!r}. Type /help for the list of commands."


def help_text() -> str:
    width = max(len(_command_label(spec)) for spec in TOOL_SPECS)
    lines = ["Commands:"]
    for spec in TOOL_SPECS:
        lines.append(f"  {_command_label(spec):<{width}}  {spec.summary}")
    lines.append(f"  {'/help':<{width}}  show this help")
    lines.append(f"  {'/exit':<{width}}  leave the chat")
    lines.append("")
    lines.append('Plain phrases work too, for example "run tests" or "gpu limits".')
    return "\n".join(lines)


def _command_label(spec: ToolSpec) -> str:
    return ", ".join((spec.command, *spec.aliases))
