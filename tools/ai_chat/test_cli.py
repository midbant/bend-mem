import io
import unittest

import cli
from mcp_client import McpTransportError
from protocol import STATUS_ERROR, STATUS_OK


def text_result(text, *, is_error=False, structured=None):
    result = {"content": [{"type": "text", "text": text}], "isError": is_error}
    if structured is not None:
        result["structuredContent"] = structured
    return result


class FakeClient:
    def __init__(self, results=None, fail_with=None):
        self.results = list(results or [])
        self.fail_with = fail_with
        self.initialized = 0
        self.calls = []
        self.closed = False

    def initialize(self):
        self.initialized += 1
        return {"protocolVersion": "2025-06-18"}

    def call_tool(self, name, arguments=None):
        self.calls.append(name)
        if self.fail_with is not None:
            raise self.fail_with
        return self.results.pop(0)

    def close(self):
        self.closed = True


class SessionTests(unittest.TestCase):
    def make_session(self, *clients):
        pending = list(clients)
        created = []

        def factory():
            client = pending.pop(0)
            created.append(client)
            return client

        session = cli.ChatSession(factory)
        self.addCleanup(session.close)
        return session, created

    def test_tool_call_produces_user_and_tool_messages_and_reuses_client(self):
        passed = {"tool": "run_tests", "status": "passed", "exit_code": 0, "duration_s": 1.5, "stdout": {"text": ""}, "stderr": {"text": ""}}
        client = FakeClient([text_result("{}", structured=passed), text_result("{}", structured=passed)])
        session, created = self.make_session(client)

        messages = session.submit("/tests")
        session.submit("run tests")

        self.assertEqual([m.role for m in messages], ["user", "tool"])
        tool = messages[1]
        self.assertEqual((tool.tool_name, tool.status), ("run_tests", STATUS_OK))
        self.assertEqual(tool.tool_result, passed)
        self.assertEqual(client.initialized, 1)
        self.assertEqual(client.calls, ["run_tests", "run_tests"])
        self.assertEqual(len(created), 1)
        self.assertEqual(len(session.history), 4)

    def test_failed_build_is_reported_as_error_with_output_tail(self):
        failed = {"tool": "build_shaders", "status": "failed", "exit_code": 1, "duration_s": 0.2,
                  "stdout": {"text": ""}, "stderr": {"text": "line1\nerror: bad shader"}}
        session, _ = self.make_session(FakeClient([text_result("{}", structured=failed)]))
        tool = session.submit("/shaders")[1]
        self.assertEqual(tool.status, STATUS_ERROR)
        self.assertIn("error: bad shader", tool.content)

    def test_gpu_limits_summary_reports_layout_validity(self):
        structured = {"constants": {"A": 1, "B": 2}, "particle_layout": {"layout_valid": True, "fields": [{}, {}], "errors": []}}
        session, _ = self.make_session(FakeClient([text_result("{}", structured=structured)]))
        tool = session.submit("/limits")[1]
        self.assertEqual(tool.status, STATUS_OK)
        self.assertIn("layout_valid=True, 2 constants, 2 layout fields", tool.content)

    def test_tool_error_result_is_error_message(self):
        session, _ = self.make_session(FakeClient([text_result("missing header", is_error=True)]))
        tool = session.submit("/limits")[1]
        self.assertEqual((tool.status, tool.content), (STATUS_ERROR, "missing header"))

    def test_unknown_input_never_starts_the_server(self):
        session, created = self.make_session()
        messages = session.submit("make coffee")
        self.assertEqual(created, [])
        self.assertEqual(messages[1].status, STATUS_ERROR)
        self.assertIn("/help", messages[1].content)

    def test_transport_failure_is_reported_and_next_call_restarts_server(self):
        broken = FakeClient(fail_with=McpTransportError("server closed its output"))
        healthy = FakeClient([text_result("{}", structured={"status": "passed"})])
        session, created = self.make_session(broken, healthy)

        failure = session.submit("/tests")[1]
        self.assertEqual(failure.status, STATUS_ERROR)
        self.assertIn("server closed its output", failure.content)
        self.assertTrue(broken.closed)

        recovered = session.submit("/tests")[1]
        self.assertEqual(recovered.status, STATUS_OK)
        self.assertEqual(len(created), 2)

    def test_empty_input_produces_no_messages(self):
        session, _ = self.make_session()
        self.assertEqual(session.submit("   "), [])
        self.assertEqual(session.history, [])


class CliTests(unittest.TestCase):
    def test_one_shot_prints_tool_result_and_returns_zero_on_success(self):
        session = cli.ChatSession(lambda: FakeClient([text_result("{}", structured={"status": "passed"})]))
        out = io.StringIO()
        code = cli.run_once(session, "run tests", out)
        self.assertEqual(code, 0)
        self.assertIn("[run_tests] run_tests: passed", out.getvalue())

    def test_one_shot_returns_nonzero_for_unknown_command(self):
        session = cli.ChatSession(lambda: FakeClient())
        out = io.StringIO()
        self.assertEqual(cli.run_once(session, "deploy everything", out), 1)
        self.assertIn("error: I don't understand", out.getvalue())

    def test_repl_stops_on_exit_and_renders_help(self):
        session = cli.ChatSession(lambda: FakeClient())
        inputs = iter(["/help", "/exit", "/tests"])
        out = io.StringIO()
        code = cli.repl(session, lambda prompt: next(inputs), out)
        self.assertEqual(code, 0)
        self.assertIn("Commands:", out.getvalue())
        self.assertNotIn("[run_tests]", out.getvalue())

    def test_repl_ends_cleanly_on_end_of_input(self):
        session = cli.ChatSession(lambda: FakeClient())

        def read(prompt):
            raise EOFError

        self.assertEqual(cli.repl(session, read, io.StringIO()), 0)


if __name__ == "__main__":
    unittest.main()
