"""Allowlisted tool implementations for the bend-mem MCP server (stdlib only).

Commands are fixed argv lists executed without a shell. Client arguments are validated
against each tool's JSON schema before they reach this module, and file paths are resolved
inside the repository root. Only the tools listed in TOOLS can be called.
"""

from __future__ import annotations

import os
import re
import signal
import subprocess
import time
from dataclasses import dataclass, field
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


def _execute(tool: str, runner: Optional[Runner], argv: Optional[tuple] = None) -> tuple[CommandResult, dict]:
    argv = list(argv if argv is not None else COMMANDS[tool])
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


DOC_LIMIT = 20000  # bytes returned by read_sdk_docs
ASSET_LIMIT = 500  # asset entries returned by scan_assets
LIST_LIMIT = 200  # example files returned by read_sdk_docs
SKIP_DIRS = frozenset({".git", "build", "__pycache__", "node_modules"})
ASSET_KINDS = {
    ".glb": "model", ".gltf": "model", ".obj": "model",
    ".png": "texture", ".jpg": "texture", ".jpeg": "texture", ".ktx": "texture", ".dds": "texture",
    ".wav": "audio", ".ogg": "audio", ".mp3": "audio", ".flac": "audio",
}
DOC_TOPICS = ("llms", "readme", "modules", "examples")
DOC_SOURCES = {"llms": "llms.txt", "readme": "README.md"}
# Build targets the client may request: Makefile target and the artifact it produces.
BUILD_TARGETS = {
    "app": ("app", "build/app"),
    "ecs_turn_based": ("build/ecs_turn_based", "build/ecs_turn_based"),
    "particles_bench": ("build/particles_bench", "build/particles_bench"),
}
_DEF = re.compile(r"^def\s+([A-Za-z_][A-Za-z0-9_]*)", re.MULTILINE)
_NATIVE_IMPORT = re.compile(r'import\s+"([^"]+)"')


def _inside(root: Path, relative: str) -> Path:
    """Resolve a client path under root; reject absolute paths, '..' and symlinks that escape."""
    if not isinstance(relative, str) or not relative.strip() or "\x00" in relative:
        raise ToolError("path must be a non-empty string")
    root = root.resolve()
    rel = Path(relative)
    if rel.is_absolute() or ".." in rel.parts:
        raise ToolError(f"path must be relative to the repository root and must not contain '..': {relative!r}")
    target = (root / rel).resolve()
    if target != root and root not in target.parents:
        raise ToolError(f"path escapes the repository: {relative!r}")
    return target


def _read_limited(path: Path) -> tuple[str, bool, int]:
    size = path.stat().st_size
    with path.open("rb") as handle:
        data = handle.read(DOC_LIMIT)
    return data.decode("utf-8", "replace"), size > DOC_LIMIT, size


def read_sdk_docs(topic: str = "llms", path: Optional[str] = None, root: Path = REPO_ROOT) -> dict:
    root = root.resolve()
    if topic not in DOC_TOPICS:
        raise ToolError(f"unknown topic {topic!r}; expected one of: {', '.join(DOC_TOPICS)}")
    if topic != "examples" and path is not None:
        raise ToolError("path is only valid with topic 'examples'")
    if topic in DOC_SOURCES:
        source = root / DOC_SOURCES[topic]
        if not source.is_file():
            raise ToolError(f"{DOC_SOURCES[topic]} is missing from the repository")
        text, truncated, size = _read_limited(source)
        return {"topic": topic, "source": DOC_SOURCES[topic], "size_bytes": size,
                "truncated": truncated, "text": text}
    if topic == "modules":
        modules = []
        for module in sorted((root / "src").glob("*.bend")):
            source_text = module.read_text(encoding="utf-8", errors="replace")
            modules.append({
                "source": module.relative_to(root).as_posix(),
                "defs": _DEF.findall(source_text),
                "native_imports": sorted(set(_NATIVE_IMPORT.findall(source_text))),
            })
        return {"topic": topic, "modules": modules}
    examples = root / "examples"
    if path is None:
        found = sorted(p.relative_to(root).as_posix() for p in examples.rglob("*.bend") if p.is_file())
        return {"topic": topic, "examples": found[:LIST_LIMIT], "truncated": len(found) > LIST_LIMIT}
    target = _inside(root, path)
    if target.suffix != ".bend" or not target.is_file() or examples.resolve() not in target.parents:
        raise ToolError("path must name a .bend file under examples/")
    text, truncated, size = _read_limited(target)
    return {"topic": topic, "source": target.relative_to(root).as_posix(), "size_bytes": size,
            "truncated": truncated, "text": text}


def scan_assets(path: str = ".", root: Path = REPO_ROOT) -> dict:
    root = root.resolve()
    base = root if path in (".", "") else _inside(root, path)
    if not base.is_dir():
        raise ToolError(f"not a directory: {path!r}")
    counts = {"model": 0, "texture": 0, "audio": 0}
    assets = []
    truncated = False
    for dirpath, dirnames, filenames in os.walk(base):
        dirnames[:] = sorted(d for d in dirnames if d not in SKIP_DIRS)
        for name in sorted(filenames):
            file = Path(dirpath) / name
            kind = ASSET_KINDS.get(file.suffix.lower())
            if kind is None or file.is_symlink():
                continue
            counts[kind] += 1
            if len(assets) < ASSET_LIMIT:
                assets.append({"path": file.relative_to(root).as_posix(), "kind": kind,
                               "bytes": file.stat().st_size})
            else:
                truncated = True
    return {"root": base.relative_to(root).as_posix(), "counts": counts,
            "assets": assets, "truncated": truncated}


def verify_proofs(runner: Optional[Runner] = None) -> dict:
    bend = os.environ.get("BEND") or "bend"
    result, base = _execute("verify_proofs", runner, (bend, "PROOF.bend"))
    return {**base, "status": "passed" if _passed(result) else "failed"}


def build_app(target: str, runner: Optional[Runner] = None) -> dict:
    if target not in BUILD_TARGETS:
        raise ToolError(f"unknown target {target!r}; expected one of: {', '.join(BUILD_TARGETS)}")
    make_target, artifact = BUILD_TARGETS[target]
    result, base = _execute("build_app", runner, ("make", make_target))
    artifact_path = REPO_ROOT / artifact
    built = _passed(result) and artifact_path.is_file()
    return {
        **base,
        "target": target,
        "status": "passed" if _passed(result) else "failed",
        "artifact": artifact if built else None,
        "artifact_bytes": artifact_path.stat().st_size if built else None,
    }


_C_UI_FUNCTION = re.compile(r"^int\\s+(ui_[A-Za-z0-9_]+)\\s*\\(", re.MULTILINE)
_BEND_UI_FUNCTION = re.compile(r"^def\\s+([A-Za-z_][A-Za-z0-9_]*)\\s*\\(", re.MULTILINE)
_UI_STYLE = re.compile(r"^\\s*(BEND_UI_TEXT_[A-Z]+)\\s*=\\s*(\\d+)", re.MULTILINE)


def inspect_ui_api(root: Path = REPO_ROOT) -> dict:
    root = root.resolve()
    header = _inside(root, "native/ui.h")
    bend_api = _inside(root, "src/ui.bend")
    if not header.is_file() or not bend_api.is_file():
        raise ToolError("UI API sources are missing: expected native/ui.h and src/ui.bend")
    header_text = header.read_text(encoding="utf-8", errors="replace")
    bend_text = bend_api.read_text(encoding="utf-8", errors="replace")
    c_functions = sorted(set(_C_UI_FUNCTION.findall(header_text)))
    bend_functions = sorted(set(_BEND_UI_FUNCTION.findall(bend_text)))
    styles = [{"name": name, "value": int(value)} for name, value in _UI_STYLE.findall(header_text)]
    return {
        "sources": ["native/ui.h", "src/ui.bend"],
        "c_functions": c_functions,
        "bend_functions": bend_functions,
        "text_styles": styles,
        "counts": {
            "c_functions": len(c_functions),
            "bend_functions": len(bend_functions),
            "text_styles": len(styles),
        },
        "control_status": "api_discovery_only",
        "control_note": "This tool describes the current UI API. It does not mutate the running editor; runtime control requires an authenticated editor bridge.",
    }


NO_ARGUMENTS = {"type": "object", "properties": {}, "additionalProperties": False}


@dataclass(frozen=True)
class Tool:
    description: str
    handler: Callable[..., dict]
    schema: dict = field(default_factory=lambda: dict(NO_ARGUMENTS))


TOOLS = {
    "inspect_ui_api": Tool(
        "Inspect the public UI Engine API from native/ui.h and src/ui.bend, including available C/Bend functions and text styles. Read-only; does not control a running editor.",
        inspect_ui_api,
    ),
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
    "read_sdk_docs": Tool(
        "Read SDK documentation. topic=llms returns llms.txt, readme returns README.md, modules lists src/*.bend defs and native imports, examples lists examples/*.bend or returns one example when path is given. Text is capped at 20000 bytes.",
        read_sdk_docs,
        {
            "type": "object",
            "properties": {
                "topic": {"type": "string", "enum": list(DOC_TOPICS)},
                "path": {"type": "string", "maxLength": 200},
            },
            "additionalProperties": False,
        },
    ),
    "scan_assets": Tool(
        "List .glb/.gltf/.obj models, .png/.jpg/.jpeg/.ktx/.dds textures and .wav/.ogg/.mp3/.flac audio under a folder of the repository, with paths and sizes. Skips .git, build and node_modules; returns at most 500 entries.",
        scan_assets,
        {
            "type": "object",
            "properties": {"path": {"type": "string", "maxLength": 200}},
            "additionalProperties": False,
        },
    ),
    "verify_proofs": Tool(
        "Run `bend PROOF.bend` (the BEND environment variable selects the compiler). Returns status and the tail of stdout/stderr.",
        verify_proofs,
    ),
    "build_app": Tool(
        "Build an example with make: app, ecs_turn_based, or particles_bench. Returns status, the artifact path and size, and the tail of the bend/clang output.",
        build_app,
        {
            "type": "object",
            "properties": {"target": {"type": "string", "enum": list(BUILD_TARGETS)}},
            "required": ["target"],
            "additionalProperties": False,
        },
    ),
}
