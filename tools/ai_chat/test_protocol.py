import json
import unittest

from protocol import (
    ROLE_ASSISTANT,
    ROLE_TOOL,
    ROLE_USER,
    STATUS_ERROR,
    Message,
    assistant_message,
    message_from_dict,
    tool_message,
    user_message,
)

TS = "2026-01-01T00:00:00.000+00:00"


class MessageContractTests(unittest.TestCase):
    def test_round_trips_through_dict_and_json(self):
        original = tool_message(
            "run_tests",
            "run_tests: failed",
            tool_result={"status": "failed", "exit_code": 2},
            status=STATUS_ERROR,
            timestamp=TS,
            metadata={"source": "test"},
        )
        data = original.to_dict()
        self.assertEqual(
            set(data),
            {"role", "content", "tool_name", "tool_result", "status", "timestamp", "metadata"},
        )
        self.assertEqual(message_from_dict(data), original)
        self.assertEqual(message_from_dict(json.loads(original.to_json())), original)

    def test_user_and_assistant_messages_carry_no_tool_fields(self):
        user = user_message("run tests", timestamp=TS)
        assistant = assistant_message("done", timestamp=TS)
        self.assertEqual((user.role, user.tool_name, user.tool_result), (ROLE_USER, None, None))
        self.assertEqual((assistant.role, assistant.status), (ROLE_ASSISTANT, "ok"))

    def test_rejects_invalid_role_and_status(self):
        with self.assertRaises(ValueError):
            Message(role="system", content="x")
        with self.assertRaises(ValueError):
            Message(role=ROLE_USER, content="x", status="pending")

    def test_tool_message_requires_tool_name_and_others_forbid_it(self):
        with self.assertRaises(ValueError):
            Message(role=ROLE_TOOL, content="x")
        with self.assertRaises(ValueError):
            Message(role=ROLE_USER, content="x", tool_name="run_tests")

    def test_tool_result_is_only_allowed_on_tool_messages_and_must_be_object(self):
        with self.assertRaises(ValueError):
            Message(role=ROLE_ASSISTANT, content="x", tool_result={})
        with self.assertRaises(ValueError):
            Message(role=ROLE_TOOL, content="x", tool_name="run_tests", tool_result=["not", "object"])

    def test_from_dict_rejects_unknown_fields_and_missing_keys(self):
        with self.assertRaises(ValueError):
            message_from_dict({"role": "user", "content": "x", "extra": 1})
        with self.assertRaises(ValueError):
            message_from_dict({"role": "user"})


if __name__ == "__main__":
    unittest.main()
