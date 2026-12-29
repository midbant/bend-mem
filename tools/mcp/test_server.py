import json
import io
import unittest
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

    def test_tools_list_exposes_four_tools_without_arguments(self):
        tools = rpc("tools/list")["result"]["tools"]
        self.assertEqual(
            sorted(t["name"] for t in tools),
            ["build_shaders", "inspect_gpu_limits", "run_1m_parity", "run_tests"],
        )
        for tool in tools:
            self.assertEqual(tool["inputSchema"]["type"], "object")
            self.assertFalse(tool["inputSchema"]["additionalProperties"])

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


if __name__ == "__main__":
    unittest.main()
