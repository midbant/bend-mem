import unittest

import router
from router import KIND_EMPTY, KIND_EXIT, KIND_HELP, KIND_TOOL, KIND_UNKNOWN, route


class RouterTests(unittest.TestCase):
    def test_slash_commands_map_to_tools(self):
        cases = {
            "/tests": "run_tests",
            "/test": "run_tests",
            "/run_tests": "run_tests",
            "/shaders": "build_shaders",
            "/limits": "inspect_gpu_limits",
            "/gpu": "inspect_gpu_limits",
            "/parity": "run_1m_parity",
        }
        for command, tool in cases.items():
            with self.subTest(command=command):
                decision = route(command)
                self.assertEqual((decision.kind, decision.tool), (KIND_TOOL, tool))

    def test_natural_phrases_map_to_tools_case_insensitively(self):
        cases = {
            "Run the tests": "run_tests",
            "build shaders, please": "build_shaders",
            "show GPU limits": "inspect_gpu_limits",
            "run 1M parity": "run_1m_parity",
            "запусти тесты": "run_tests",
        }
        for phrase, tool in cases.items():
            with self.subTest(phrase=phrase):
                self.assertEqual(route(phrase).tool, tool)

    def test_help_exit_and_empty_input(self):
        self.assertEqual(route("/help").kind, KIND_HELP)
        self.assertEqual(route("?").kind, KIND_HELP)
        self.assertEqual(route("/exit").kind, KIND_EXIT)
        self.assertEqual(route("quit").kind, KIND_EXIT)
        self.assertEqual(route("   ").kind, KIND_EMPTY)

    def test_unknown_slash_command_and_arguments_are_explained(self):
        unknown = route("/deploy")
        self.assertEqual(unknown.kind, KIND_UNKNOWN)
        self.assertIn("'/deploy'", unknown.text)
        self.assertIn("/help", unknown.text)
        with_args = route("/tests now")
        self.assertEqual(with_args.kind, KIND_UNKNOWN)
        self.assertIn("takes no arguments", with_args.text)

    def test_unrelated_and_ambiguous_phrases_are_not_routed(self):
        self.assertEqual(route("make coffee").kind, KIND_UNKNOWN)
        ambiguous = route("tests and shaders")
        self.assertEqual(ambiguous.kind, KIND_UNKNOWN)
        self.assertIn("ambiguous", ambiguous.text)

    def test_more_specific_keywords_win_over_single_shared_word(self):
        self.assertEqual(route("run 1m parity tests").tool, "run_1m_parity")

    def test_specs_cover_exactly_the_four_mcp_tools(self):
        self.assertEqual(
            set(router.tool_names()),
            {"run_tests", "build_shaders", "inspect_gpu_limits", "run_1m_parity"},
        )

    def test_help_text_lists_every_command(self):
        text = router.help_text()
        for spec in router.TOOL_SPECS:
            self.assertIn(spec.command, text)
        self.assertIn("/help", text)


if __name__ == "__main__":
    unittest.main()
