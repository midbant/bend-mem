import json
import queue
import subprocess
import time
import unittest

from mcp_client import (
    PROTOCOL_VERSION,
    McpClient,
    McpProtocolError,
    McpRpcError,
    McpTimeoutError,
    McpTransportError,
)


class FakeStream:
    """Blocking line source; an empty string means EOF, like a closed pipe."""

    def __init__(self):
        self._lines = queue.Queue()

    def push(self, line):
        self._lines.put(line)

    def readline(self):
        return self._lines.get()

    def close(self):
        pass


class FakeStdin:
    def __init__(self, process):
        self._process = process
        self.closed = False
        self.written = []

    def write(self, data):
        if self.closed:
            raise ValueError("write to closed file")
        self.written.append(data)
        message = json.loads(data)
        if "id" in message:
            for line in self._process.responder(message):
                self._process.stdout.push(line)

    def flush(self):
        pass

    def close(self):
        self.closed = True
        if self._process.exit_on_stdin_close:
            self._process.exit(0)


class FakeProcess:
    """Stands in for subprocess.Popen; ``responder`` scripts the server's replies."""

    def __init__(self, responder=None, exit_on_stdin_close=True, exit_on_terminate=True):
        self.responder = responder or (lambda message: [])
        self.exit_on_stdin_close = exit_on_stdin_close
        self.exit_on_terminate = exit_on_terminate
        self.stdout = FakeStream()
        self.stderr = FakeStream()
        self.stdin = FakeStdin(self)
        self.returncode = None
        self.signals = []

    def exit(self, code):
        self.returncode = code
        self.stdout.push("")
        self.stderr.push("")

    def poll(self):
        return self.returncode

    def wait(self, timeout=None):
        if self.returncode is None:
            raise subprocess.TimeoutExpired("fake-server", timeout)
        return self.returncode

    def terminate(self):
        self.signals.append("terminate")
        if self.exit_on_terminate:
            self.exit(-15)

    def kill(self):
        self.signals.append("kill")
        self.exit(-9)


def reply(message, result):
    return json.dumps({"jsonrpc": "2.0", "id": message["id"], "result": result}) + "\n"


def error_reply(message, code, text):
    return json.dumps({"jsonrpc": "2.0", "id": message["id"], "error": {"code": code, "message": text}}) + "\n"


def launcher_for(process):
    calls = []

    def launch(argv, **kwargs):
        calls.append((argv, kwargs))
        return process

    return launch, calls


def default_responder(message):
    method = message["method"]
    if method == "initialize":
        return [reply(message, {"protocolVersion": PROTOCOL_VERSION, "capabilities": {}})]
    if method == "tools/list":
        return [reply(message, {"tools": [{"name": "inspect_gpu_limits", "inputSchema": {}}]})]
    if method == "tools/call":
        return [reply(message, {"content": [{"type": "text", "text": "ok"}], "isError": False})]
    return []


class McpClientTests(unittest.TestCase):
    def make_client(self, responder=default_responder, **process_kwargs):
        process = FakeProcess(responder, **process_kwargs)
        launch, calls = launcher_for(process)
        client = McpClient(["fake-server", "--stdio"], launcher=launch, timeout=2.0)
        self.addCleanup(client.close)
        return client, process, calls

    def test_starts_subprocess_as_argv_list_without_shell(self):
        client, _, calls = self.make_client()
        client.start()
        argv, kwargs = calls[0]
        self.assertEqual(argv, ["fake-server", "--stdio"])
        self.assertIs(kwargs["shell"], False)
        self.assertEqual(kwargs["stdin"], subprocess.PIPE)

    def test_initialize_sends_handshake_and_initialized_notification(self):
        client, process, _ = self.make_client()
        result = client.initialize()
        self.assertEqual(result["protocolVersion"], PROTOCOL_VERSION)
        sent = [json.loads(line) for line in process.stdin.written]
        self.assertEqual([m["method"] for m in sent], ["initialize", "notifications/initialized"])
        self.assertNotIn("id", sent[1])

    def test_list_tools_and_call_tool_return_server_payloads(self):
        client, process, _ = self.make_client()
        tools = client.list_tools()
        self.assertEqual([tool["name"] for tool in tools], ["inspect_gpu_limits"])
        result = client.call_tool("inspect_gpu_limits", {})
        self.assertFalse(result["isError"])
        call = json.loads(process.stdin.written[-1])
        self.assertEqual(call["params"], {"name": "inspect_gpu_limits", "arguments": {}})

    def test_json_rpc_error_is_raised_with_code(self):
        def responder(message):
            return [error_reply(message, -32602, "unknown tool")]

        client, _, _ = self.make_client(responder)
        with self.assertRaises(McpRpcError) as ctx:
            client.call_tool("nope")
        self.assertEqual(ctx.exception.code, -32602)
        self.assertIn("unknown tool", str(ctx.exception))

    def test_skips_notifications_and_stale_responses(self):
        def responder(message):
            stale = json.dumps({"jsonrpc": "2.0", "id": 999, "result": {}}) + "\n"
            note = json.dumps({"jsonrpc": "2.0", "method": "notifications/message"}) + "\n"
            return [note, stale, reply(message, {"tools": []})]

        client, _, _ = self.make_client(responder)
        self.assertEqual(client.list_tools(), [])

    def test_request_times_out_when_server_is_silent(self):
        client, _, _ = self.make_client(lambda message: [])
        with self.assertRaises(McpTimeoutError):
            client.request("tools/list", timeout=0.05)

    def test_server_eof_is_transport_error_and_includes_stderr_tail(self):
        process = FakeProcess(lambda message: [])
        launch, _ = launcher_for(process)
        client = McpClient(["fake-server"], launcher=launch, timeout=2.0)
        self.addCleanup(client.close)
        client.start()
        process.stderr.push("make: not found\n")
        deadline = time.monotonic() + 2.0
        while not client._stderr and time.monotonic() < deadline:
            time.sleep(0.01)
        process.exit(127)
        with self.assertRaises(McpTransportError) as ctx:
            client.list_tools()
        self.assertIn("make: not found", str(ctx.exception))
        with self.assertRaises(McpTransportError):
            client.list_tools()

    def test_malformed_output_is_protocol_error(self):
        client, _, _ = self.make_client(lambda message: ["not json\n"])
        with self.assertRaises(McpProtocolError):
            client.list_tools()

    def test_malformed_result_shape_is_protocol_error(self):
        client, _, _ = self.make_client(lambda message: [reply(message, {"tools": "nope"})])
        with self.assertRaises(McpProtocolError):
            client.list_tools()

    def test_start_failure_is_transport_error(self):
        def launch(argv, **kwargs):
            raise FileNotFoundError("no such interpreter")

        client = McpClient(["missing-binary"], launcher=launch)
        with self.assertRaises(McpTransportError):
            client.start()

    def test_close_asks_server_to_exit_gracefully(self):
        client, process, _ = self.make_client()
        client.initialize()
        client.close()
        self.assertTrue(process.stdin.closed)
        self.assertEqual(process.signals, [])
        self.assertEqual(process.returncode, 0)

    def test_close_escalates_to_terminate_then_kill(self):
        client, process, _ = self.make_client(exit_on_stdin_close=False, exit_on_terminate=False)
        client.start()
        client.close()
        self.assertEqual(process.signals, ["terminate", "kill"])
        self.assertEqual(process.returncode, -9)

    def test_closed_client_refuses_new_requests(self):
        client, _, _ = self.make_client()
        client.close()
        with self.assertRaises(McpTransportError):
            client.list_tools()

    def test_rejects_empty_argv_and_bad_timeouts(self):
        with self.assertRaises(ValueError):
            McpClient([])
        with self.assertRaises(ValueError):
            McpClient(["x"], timeout=0)


if __name__ == "__main__":
    unittest.main()
