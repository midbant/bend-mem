import json
import io
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import bend_tools
import server
from bend_tools import CommandResult, OUTPUT_LIMIT


def fake_runner(returncode=0, stdout="", stderr="", timed_out=False, calls=None):
    def run(argv):
        if calls is not None:
            calls.append(list(argv))
        return CommandResult(None if timed_out else returncode, stdout, stderr, timed_out, 0.1)
    return run


def rpc(method, params=None, request_id=1):
    message = {"jsonrpc": "2.0", "id": request_id, "method": method}
    if params is not None:
        message["params"] = params
    return server.handle_message(message)


class ProtocolTests(unittest.TestCase):
    def test_initialize_echoes_supported_version(self):
        response = rpc("initialize", {"protocolVersion": "2025-03-26", "capabilities": {}})
        self.assertEqual(response["result"]["protocolVersion"], "2025-03-26")
        self.assertIn("tools", response["result"]["capabilities"])
        self.assertEqual(response["result"]["serverInfo"]["name"], "bend-mem")

    def test_initialize_falls_back_for_unknown_version(self):
        response = rpc("initialize", {"protocolVersion": "1999-01-01"})
        self.assertEqual(response["result"]["protocolVersion"], server.PROTOCOL_VERSION)

    def test_initialize_requires_protocol_version(self):
        response = rpc("initialize", {})
        self.assertEqual(response["error"]["code"], server.INVALID_PARAMS)

    def test_notification_gets_no_response(self):
        self.assertIsNone(server.handle_message({"jsonrpc": "2.0", "method": "notifications/initialized"}))
        self.assertIsNone(server.handle_line('{"jsonrpc":"2.0","method":"notifications/initialized"}'))

    def test_tools_list_exposes_all_roadmap_tools_with_schemas(self):
        tools = {t["name"]: t for t in rpc("tools/list")["result"]["tools"]}
        self.assertEqual(
            sorted(tools),
            ["build_app", "build_shaders", "inspect_gpu_limits", "inspect_ui_api", "read_sdk_docs",
             "run_1m_parity", "run_tests", "scan_assets", "verify_proofs"],
        )
        for name, tool in tools.items():
            self.assertEqual(tool["inputSchema"]["type"], "object", name)
            self.assertFalse(tool["inputSchema"]["additionalProperties"], name)
        self.assertEqual(tools["run_tests"]["inputSchema"]["properties"], {})
        self.assertEqual(tools["build_app"]["inputSchema"]["required"], ["target"])

    def test_unknown_method_and_invalid_request(self):
        self.assertEqual(rpc("tools/nope")["error"]["code"], server.METHOD_NOT_FOUND)
        self.assertEqual(server.handle_message([1, 2])["error"]["code"], server.INVALID_REQUEST)
        self.assertEqual(json.loads(server.handle_line("{not json"))["error"]["code"], server.PARSE_ERROR)

    def test_unknown_tool_and_arguments_are_rejected(self):
        self.assertEqual(rpc("tools/call", {"name": "rm_rf"})["error"]["code"], server.INVALID_PARAMS)
        response = rpc("tools/call", {"name": "run_tests", "arguments": {"cmd": "rm -rf /"}})
        self.assertEqual(response["error"]["code"], server.INVALID_PARAMS)

    def test_batch_returns_only_responses(self):
        batch = json.dumps([
            {"jsonrpc": "2.0", "method": "notifications/initialized"},
            {"jsonrpc": "2.0", "id": 7, "method": "ping"},
        ])
        self.assertEqual(json.loads(server.handle_line(batch)), [{"jsonrpc": "2.0", "id": 7, "result": {}}])

    def test_serve_loop_writes_one_line_per_response(self):
        stdin = io.StringIO(
            '{"jsonrpc":"2.0","id":1,"method":"ping"}\n'
            '\n'
            '{"jsonrpc":"2.0","method":"notifications/initialized"}\n'
        )
        stdout = io.StringIO()
        server.serve(stdin, stdout)
        self.assertEqual(stdout.getvalue(), '{"jsonrpc": "2.0", "id": 1, "result": {}}\n')


class ToolTests(unittest.TestCase):
    def test_inspect_ui_api_reports_current_public_functions_and_styles(self):
        result = rpc("tools/call", {"name": "inspect_ui_api", "arguments": {}})["result"]
        self.assertFalse(result["isError"])
        data = result["structuredContent"]
        self.assertIn("ui_init", data["c_functions"])
        self.assertIn("ui_set_font", data["c_functions"])
        self.assertIn("set_font", data["bend_functions"])
        self.assertIn({"name": "BEND_UI_TEXT_BODY", "value": 1}, data["text_styles"])
        self.assertEqual(data["control_status"], "api_discovery_only")

    def test_inspect_gpu_limits_reads_real_headers(self):
        response = rpc("tools/call", {"name": "inspect_gpu_limits", "arguments": {}})
        result = response["result"]
        self.assertFalse(result["isError"])
        data = result["structuredContent"]
        self.assertEqual(data["constants"]["GPU_VRAM_BUDGET_PERCENT"], 80)
        self.assertEqual(data["constants"]["GPU_COMPUTE_WORKGROUP_X"], 256)
        self.assertEqual(data["constants"]["PARTICLE_COUNT_1M"], 1000000)
        self.assertAlmostEqual(data["constants"]["PARTICLE_VEL_MAX"], 0.02)
        self.assertIn("vram_budget", [f["name"] for f in data["gpu_limits"]["fields"]])
        self.assertIn("gpu_limits_check_dispatch", data["gpu_limits"]["checks"])
        self.assertTrue(data["particle_layout"]["layout_valid"], data["particle_layout"]["errors"])
        y_fields = [f for f in data["particle_layout"]["fields"] if f["word"] == "y"]
        vel_x = next(f for f in y_fields if f["name"] == "vel.x")
        self.assertEqual(vel_x["bits"], [8, 13])
        self.assertEqual(json.loads(result["content"][0]["text"]), data)

    def test_layout_validation_detects_gap(self):
        fields = [{"word": "x", "bits": [0, 14]}, {"word": "x", "bits": [16, 31]}]
        errors = bend_tools._layout_errors(fields)
        self.assertTrue(any("bit 15" in e for e in errors), errors)

    def test_run_tests_uses_allowlisted_argv_and_truncates_output(self):
        calls = []
        long_output = "x" * (OUTPUT_LIMIT * 3)
        with mock.patch.object(bend_tools, "run_command", fake_runner(0, long_output, "", False, calls)):
            result = rpc("tools/call", {"name": "run_tests"})["result"]
        self.assertEqual(calls, [["make", "test"]])
        data = result["structuredContent"]
        self.assertEqual(data["status"], "passed")
        self.assertEqual(data["exit_code"], 0)
        self.assertTrue(data["stdout"]["truncated"])
        self.assertEqual(len(data["stdout"]["text"]), OUTPUT_LIMIT)

    def test_run_tests_reports_failure_and_timeout(self):
        with mock.patch.object(bend_tools, "run_command", fake_runner(2, "", "boom")):
            data = bend_tools.run_tests()
        self.assertEqual((data["status"], data["exit_code"]), ("failed", 2))
        with mock.patch.object(bend_tools, "run_command", fake_runner(timed_out=True)):
            data = bend_tools.run_tests()
        self.assertEqual((data["status"], data["timed_out"]), ("failed", True))

    def test_missing_make_is_reported_as_tool_error(self):
        def missing(_argv):
            raise FileNotFoundError(2, "No such file or directory")
        with mock.patch.object(bend_tools, "run_command", missing):
            response = rpc("tools/call", {"name": "build_shaders"})
        self.assertTrue(response["result"]["isError"])
        self.assertIn("make shaders", response["result"]["content"][0]["text"])

    def test_build_shaders_runs_make_shaders(self):
        calls = []
        with mock.patch.object(bend_tools, "run_command", fake_runner(0, "", "", False, calls)):
            data = bend_tools.build_shaders()
        self.assertEqual(calls, [["make", "shaders"]])
        self.assertEqual(data["status"], "passed")

    def test_run_1m_parity_parses_pass(self):
        stdout = (
            'device="llvmpipe" vram_heap=7641 MiB\n'
            "particles=1000000 steps=4 groups=3907 gpu_ms=80.7 exact_words=1000000\n"
            "max_err pos_xy=0.000000 pos_z=0.000000 vel=0.000000 phase_mismatch=0 outside_tolerance=0\n"
            "gpu 1M uvec2 parity: PASS\n"
        )
        calls = []
        with mock.patch.object(bend_tools, "run_command", fake_runner(0, stdout, "", False, calls)):
            data = bend_tools.run_1m_parity()
        self.assertEqual(calls, [["make", "gpu-1m-test"]])
        self.assertTrue(data["match"])
        self.assertEqual((data["status"], data["verdict"]), ("passed", "PASS"))
        self.assertEqual(data["gpu_ms"], 80.7)
        self.assertEqual(data["exact_words"], 1000000)
        self.assertEqual(data["device"], "llvmpipe")

    def test_run_1m_parity_reports_mismatch(self):
        stdout = "particles=1000000 steps=4 gpu_ms=90.0 exact_words=10\ngpu 1M uvec2 parity: FAIL\n"
        with mock.patch.object(bend_tools, "run_command", fake_runner(1, stdout)):
            data = bend_tools.run_1m_parity()
        self.assertFalse(data["match"])
        self.assertEqual((data["status"], data["verdict"]), ("failed", "FAIL"))
        self.assertEqual(data["exit_code"], 1)

    def test_run_command_kills_process_on_timeout(self):
        result = bend_tools.run_command(
            ["python3", "-c", "import time; time.sleep(30)"], timeout=0.5
        )
        self.assertTrue(result.timed_out)
        self.assertIsNone(result.returncode)
        self.assertLess(result.duration_s, 10)


class ArgumentValidationTests(unittest.TestCase):
    def call(self, name, arguments):
        return rpc("tools/call", {"name": name, "arguments": arguments})

    def test_schema_rejects_wrong_type_enum_and_missing_required(self):
        self.assertEqual(self.call("read_sdk_docs", {"topic": "secrets"})["error"]["code"], server.INVALID_PARAMS)
        self.assertEqual(self.call("read_sdk_docs", {"topic": 3})["error"]["code"], server.INVALID_PARAMS)
        self.assertEqual(self.call("build_app", {})["error"]["code"], server.INVALID_PARAMS)
        self.assertEqual(self.call("build_app", {"target": "../../etc"})["error"]["code"], server.INVALID_PARAMS)

    def test_client_cannot_inject_root_or_runner(self):
        self.assertEqual(self.call("scan_assets", {"root": "/"})["error"]["code"], server.INVALID_PARAMS)
        self.assertEqual(self.call("verify_proofs", {"runner": "x"})["error"]["code"], server.INVALID_PARAMS)


class RepoToolTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name).resolve()
        (self.root / "examples").mkdir()
        (self.root / "src").mkdir()
        (self.root / "assets").mkdir()
        (self.root / "build").mkdir()
        (self.root / "llms.txt").write_text("llms body", encoding="utf-8")
        (self.root / "README.md").write_text("readme body", encoding="utf-8")
        (self.root / "examples" / "demo.bend").write_text("def main():\n  1\n", encoding="utf-8")
        (self.root / "src" / "ui.bend").write_text('import "../native/ui.c"\ndef draw(x):\n  x\n', encoding="utf-8")
        for name, size in [("hero.glb", 10), ("ground.png", 20), ("theme.ogg", 5), ("notes.txt", 3)]:
            (self.root / "assets" / name).write_bytes(b"x" * size)
        (self.root / "build" / "skipped.glb").write_bytes(b"y")

    def test_inspect_ui_api_reads_public_headers(self):
        (self.root / "native").mkdir()
        (self.root / "native" / "ui.h").write_text(
            "typedef enum BendUiTextStyle { BEND_UI_TEXT_BODY = 1 } BendUiTextStyle;\\n"
            "int ui_init(uint32_t window, uint32_t *out_ui);\\n", encoding="utf-8"
        )
        (self.root / "src" / "ui.bend").write_text(
            "def init(window: U32):\\n  import \"../native/ui.c\"\\n"
            "def set_font(ui: U32):\\n  import \"../native/ui.c\"\\n", encoding="utf-8"
        )
        data = bend_tools.inspect_ui_api(root=self.root)
        self.assertEqual(data["c_functions"], ["ui_init"])
        self.assertEqual(data["bend_functions"], ["init", "set_font"])
        self.assertEqual(data["text_styles"], [{"name": "BEND_UI_TEXT_BODY", "value": 1}])

    def test_read_sdk_docs_topics(self):
        docs = bend_tools.read_sdk_docs(topic="llms", root=self.root)
        self.assertEqual((docs["source"], docs["text"], docs["truncated"]), ("llms.txt", "llms body", False))
        modules = bend_tools.read_sdk_docs(topic="modules", root=self.root)["modules"]
        self.assertEqual(modules[0]["defs"], ["draw"])
        self.assertEqual(modules[0]["native_imports"], ["../native/ui.c"])
        listed = bend_tools.read_sdk_docs(topic="examples", root=self.root)
        self.assertEqual(listed["examples"], ["examples/demo.bend"])
        example = bend_tools.read_sdk_docs(topic="examples", path="examples/demo.bend", root=self.root)
        self.assertIn("def main", example["text"])

    def test_read_sdk_docs_rejects_bad_paths(self):
        for bad in ["../secret.bend", "/etc/passwd", "src/ui.bend", "examples/missing.bend"]:
            with self.subTest(path=bad), self.assertRaises(bend_tools.ToolError):
                bend_tools.read_sdk_docs(topic="examples", path=bad, root=self.root)
        with self.assertRaises(bend_tools.ToolError):
            bend_tools.read_sdk_docs(topic="readme", path="examples/demo.bend", root=self.root)

    def test_read_sdk_docs_caps_output(self):
        (self.root / "llms.txt").write_text("a" * (bend_tools.DOC_LIMIT + 50), encoding="utf-8")
        docs = bend_tools.read_sdk_docs(topic="llms", root=self.root)
        self.assertTrue(docs["truncated"])
        self.assertEqual(len(docs["text"]), bend_tools.DOC_LIMIT)

    def test_scan_assets_reports_paths_sizes_and_skips_build(self):
        scan = bend_tools.scan_assets(root=self.root)
        paths = {a["path"]: a for a in scan["assets"]}
        self.assertEqual(set(paths), {"assets/hero.glb", "assets/ground.png", "assets/theme.ogg"})
        self.assertEqual(paths["assets/ground.png"], {"path": "assets/ground.png", "kind": "texture", "bytes": 20})
        self.assertEqual(scan["counts"], {"model": 1, "texture": 1, "audio": 1})
        sub = bend_tools.scan_assets(path="assets", root=self.root)
        self.assertEqual(sub["root"], "assets")
        self.assertEqual(len(sub["assets"]), 3)

    def test_scan_assets_rejects_escape_and_non_directories(self):
        with self.assertRaises(bend_tools.ToolError):
            bend_tools.scan_assets(path="../", root=self.root)
        with self.assertRaises(bend_tools.ToolError):
            bend_tools.scan_assets(path="llms.txt", root=self.root)

    def test_scan_assets_truncates_listing_but_counts_everything(self):
        with mock.patch.object(bend_tools, "ASSET_LIMIT", 2):
            scan = bend_tools.scan_assets(root=self.root)
        self.assertEqual(len(scan["assets"]), 2)
        self.assertTrue(scan["truncated"])
        self.assertEqual(sum(scan["counts"].values()), 3)

    def test_verify_proofs_runs_bend_proof_as_argv(self):
        calls = []
        data = bend_tools.verify_proofs(runner=fake_runner(0, "ok", calls=calls))
        self.assertEqual(calls, [[os.environ.get("BEND") or "bend", "PROOF.bend"]])
        self.assertEqual(data["status"], "passed")

    def test_build_app_only_accepts_allowlisted_targets(self):
        calls = []
        data = bend_tools.build_app("ecs_turn_based", runner=fake_runner(1, "", "clang: error", calls=calls))
        self.assertEqual(calls, [["make", "build/ecs_turn_based"]])
        self.assertEqual((data["status"], data["artifact"]), ("failed", None))
        self.assertIn("clang: error", data["stderr"]["text"])
        with self.assertRaises(bend_tools.ToolError):
            bend_tools.build_app("../evil", runner=fake_runner(calls=calls))


class StdioSmokeTest(unittest.TestCase):
    """Runs tools/mcp/server.py as a subprocess over stdio, as an MCP client would."""

    def test_stdio_session_lists_tools_and_reads_docs(self):
        messages = [
            {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-06-18"}},
            {"jsonrpc": "2.0", "method": "notifications/initialized"},
            {"jsonrpc": "2.0", "id": 2, "method": "tools/list"},
            {"jsonrpc": "2.0", "id": 3, "method": "tools/call",
             "params": {"name": "read_sdk_docs", "arguments": {"topic": "llms"}}},
            {"jsonrpc": "2.0", "id": 4, "method": "tools/call",
             "params": {"name": "scan_assets", "arguments": {"path": "../"}}},
        ]
        payload = "\n".join(json.dumps(m) for m in messages) + "\n"
        env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1")
        proc = subprocess.run(
            [sys.executable, str(Path(__file__).with_name("server.py"))],
            input=payload, capture_output=True, text=True, timeout=60, env=env,
        )
        self.assertEqual(proc.returncode, 0, proc.stderr)
        replies = {r["id"]: r for r in map(json.loads, proc.stdout.splitlines())}
        self.assertEqual(len(replies), 4)
        names = [t["name"] for t in replies[2]["result"]["tools"]]
        self.assertIn("scan_assets", names)
        docs = json.loads(replies[3]["result"]["content"][0]["text"])
        self.assertEqual(docs["source"], "llms.txt")
        self.assertFalse(replies[3]["result"]["isError"])
        self.assertTrue(replies[4]["result"]["isError"])
        self.assertIn("must not contain '..'", replies[4]["result"]["content"][0]["text"])


if __name__ == "__main__":
    unittest.main()
