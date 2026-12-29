"""Allowlisted tool implementations for the bend-mem MCP server (stdlib only).

Commands are fixed argv lists executed without a shell. Tools take no arguments,
so client input never reaches a command line.
"""

from __future__ import annotations

import os
import re
import signal
import subprocess
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, Optional

REPO_ROOT = Path(__file__).resolve().parents[2]
OUTPUT_LIMIT = 4000  # characters kept per stream; the tail is kept because failures print last
TOOL_TIMEOUT = 1800  # seconds


class ToolError(Exception):
    """Failure reported to the client as an MCP tool result with isError=true."""


@dataclass(frozen=True)
class CommandResult:
    returncode: Optional[int]
    stdout: str
    stderr: str
    timed_out: bool
    duration_s: float


Runner = Callable[[list], CommandResult]


def run_command(argv: list, cwd: Path = REPO_ROOT, timeout: float = TOOL_TIMEOUT) -> CommandResult:
    start = time.monotonic()
    proc = subprocess.Popen(
        argv,
        cwd=cwd,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        start_new_session=True,
    )
    timed_out = False
    try:
        out, err = proc.communicate(timeout=timeout)
    except subprocess.TimeoutExpired:
        timed_out = True
        try:
            os.killpg(proc.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        out, err = proc.communicate()
    return CommandResult(
        returncode=None if timed_out else proc.returncode,
        stdout=out.decode("utf-8", "replace"),
        stderr=err.decode("utf-8", "replace"),
        timed_out=timed_out,
        duration_s=round(time.monotonic() - start, 3),
    )


# Tool name -> fixed argv. Nothing else is ever executed.
COMMANDS = {
    "run_tests": ("make", "test"),
    "build_shaders": ("make", "shaders"),
    "run_1m_parity": ("make", "gpu-1m-test"),
}


def _tail(text: str) -> dict:
    truncated = len(text) > OUTPUT_LIMIT
    return {"text": text[-OUTPUT_LIMIT:] if truncated else text, "truncated": truncated}


def _execute(tool: str, runner: Optional[Runner]) -> tuple[CommandResult, dict]:
    argv = list(COMMANDS[tool])
    try:
        result = (runner or run_command)(argv)
    except OSError as exc:
        raise ToolError(f"cannot start '{' '.join(argv)}': {exc.strerror or exc}") from exc
    base = {
        "tool": tool,
        "command": " ".join(argv),
        "exit_code": result.returncode,
        "timed_out": result.timed_out,
        "duration_s": result.duration_s,
        "stdout": _tail(result.stdout),
        "stderr": _tail(result.stderr),
    }
    return result, base


def _passed(result: CommandResult) -> bool:
    return result.returncode == 0 and not result.timed_out


def run_tests(runner: Optional[Runner] = None) -> dict:
    result, base = _execute("run_tests", runner)
    return {**base, "status": "passed" if _passed(result) else "failed"}


def build_shaders(runner: Optional[Runner] = None) -> dict:
    result, base = _execute("build_shaders", runner)
    passed = _passed(result)
    artifacts = {}
    if passed:
        for spv in sorted((REPO_ROOT / "build").glob("*.spv")):
            artifacts[spv.name] = spv.stat().st_size
    return {**base, "status": "passed" if passed else "failed", "artifacts": artifacts}


_PARITY_VERDICT = re.compile(r"gpu 1M uvec2 parity: (PASS|FAIL)")
_PARITY_FIELDS = {
    "device": re.compile(r'device="([^"]*)"'),
    "particles": re.compile(r"particles=(\d+)"),
    "steps": re.compile(r"steps=(\d+)"),
    "gpu_ms": re.compile(r"gpu_ms=([\d.]+)"),
    "exact_words": re.compile(r"exact_words=(\d+)"),
    "phase_mismatch": re.compile(r"phase_mismatch=(\d+)"),
    "outside_tolerance": re.compile(r"outside_tolerance=(\d+)"),
}


def _parse_parity_metric(key: str, value: str):
    if key == "device":
        return value
    if key == "gpu_ms":
        return float(value)
    return int(value)


def run_1m_parity(runner: Optional[Runner] = None) -> dict:
    result, base = _execute("run_1m_parity", runner)
    verdict_match = _PARITY_VERDICT.search(result.stdout)
    verdict = verdict_match.group(1) if verdict_match else None
    metrics = {}
    for key, pattern in _PARITY_FIELDS.items():
        found = pattern.search(result.stdout)
        if found:
            metrics[key] = _parse_parity_metric(key, found.group(1))
    match = _passed(result) and verdict == "PASS"
    return {
        **base,
        **metrics,
        "status": "passed" if match else "failed",
        "verdict": verdict,
        "match": match,
    }


_DEFINE = re.compile(r"^\s*#define\s+([A-Z][A-Z0-9_]*)\s+(\S+)\s*$", re.M)
_REQUIRED_CONSTANTS = (
    "GPU_VRAM_BUDGET_PERCENT",
    "GPU_COMPUTE_WORKGROUP_X",
    "PARTICLE_COUNT_1M",
    "PARTICLE_WORKGROUP_SIZE",
    "PARTICLE_BYTES",
    "PARTICLE_VEL_MAX",
)
_STRUCT_BODY = re.compile(r"typedef\s+struct\s+GpuLimits\s*\{(.*?)\}\s*GpuLimits\s*;", re.S)
_STRUCT_FIELD = re.compile(r"^\s*(\w+)\s+(\w+)(?:\[(\d+)\])?\s*;", re.M)
_CHECK_FUNCS = re.compile(r"static inline int (gpu_limits_check_\w+)\(")
_WORD_HEADER = re.compile(r"^\s*\*\s+([xy])\s+\((?:lo|hi)\):")
_LAYOUT_BITS = re.compile(r"^\s*\*(?:\s+[xy]\s+\((?:lo|hi)\):)?\s+bits\s+(\d+)\.\.(\d+)\s+(\S+)\s+(.*?)\s*$")


def _parse_number(raw: str):
    text = raw.rstrip("uUlL")
    if text.endswith(("f", "F")) and not text.lower().startswith("0x"):
        text = text[:-1]
    for convert in (lambda s: int(s, 0), float):
        try:
            return convert(text)
        except ValueError:
            continue
    return raw


def _read_source(relative: str) -> str:
    path = REPO_ROOT / relative
    if not path.is_file():
        raise ToolError(f"missing source: {relative}")
    return path.read_text(encoding="utf-8")


def _layout_errors(fields: list) -> list:
    errors = []
    for word in ("x", "y"):
        spans = sorted(f["bits"] for f in fields if f["word"] == word)
        expected = 0
        for lo, hi in spans:
            if lo != expected:
                errors.append(f"word {word}: bit {expected} unassigned or overlapped at bit {lo}")
            expected = hi + 1
        if expected != 32:
            errors.append(f"word {word}: layout ends at bit {expected - 1}, expected 31")
    return errors


def inspect_gpu_limits() -> dict:
    limits_src = _read_source("native/gpu_limits.h")
    codec_src = _read_source("native/particle_codec.h")

    constants = {}
    for source in (limits_src, codec_src):
        for name, raw in _DEFINE.findall(source):
            constants[name] = _parse_number(raw)
    missing = [name for name in _REQUIRED_CONSTANTS if name not in constants]
    if missing:
        raise ToolError(f"missing constants: {', '.join(missing)}")

    body = _STRUCT_BODY.search(limits_src)
    if not body:
        raise ToolError("GpuLimits struct not found in native/gpu_limits.h")
    struct_fields = [
        {"name": name, "type": ctype, "array_size": int(size) if size else None}
        for ctype, name, size in _STRUCT_FIELD.findall(body.group(1))
    ]

    layout = []
    word = None
    for line in codec_src.splitlines():
        header = _WORD_HEADER.match(line)
        if header:
            word = header.group(1)
        match = _LAYOUT_BITS.match(line)
        if match and word:
            lo, hi, name, description = match.groups()
            layout.append({
                "word": word,
                "bits": [int(lo), int(hi)],
                "name": name,
                "description": description,
            })
    errors = _layout_errors(layout)
    if not layout:
        errors.append("no layout fields parsed from native/particle_codec.h")
    if constants["PARTICLE_BYTES"] != 8:
        errors.append(f"PARTICLE_BYTES={constants['PARTICLE_BYTES']}, expected 8 for uvec2 of uint32")

    return {
        "sources": ["native/gpu_limits.h", "native/particle_codec.h"],
        "constants": constants,
        "gpu_limits": {
            "struct": "GpuLimits",
            "fields": struct_fields,
            "checks": _CHECK_FUNCS.findall(limits_src),
        },
        "particle_layout": {
            "word_type": "uvec2",
            "fields": layout,
            "layout_valid": not errors,
            "errors": errors,
        },
    }


@dataclass(frozen=True)
class Tool:
    description: str
    handler: Callable[..., dict]


TOOLS = {
    "run_tests": Tool(
        "Run `make test` (Bend tests, native tests, PROOF, MCP unit tests). Returns status, exit code, and tail of stdout/stderr.",
        run_tests,
    ),
    "build_shaders": Tool(
        "Run `make shaders` to compile GLSL shaders with glslangValidator. Returns status and produced SPIR-V artifacts.",
        build_shaders,
    ),
    "inspect_gpu_limits": Tool(
        "Read native/gpu_limits.h and native/particle_codec.h and return GPU budget/workgroup constants, GpuLimits fields, and the uvec2 particle bit layout with validation.",
        inspect_gpu_limits,
    ),
    "run_1m_parity": Tool(
        "Run `make gpu-1m-test`: headless Vulkan parity check of 1M uvec2 particles against the CPU reference. Returns match, verdict, timing, and metrics.",
        run_1m_parity,
    ),
}
