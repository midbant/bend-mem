import unittest

import router
from mcp_client import McpClient


class ServerSmokeTest(unittest.TestCase):
    """Runs the real tools/mcp/server.py over stdio; inspect_gpu_limits only reads headers."""

    def test_initialize_list_tools_and_inspect_gpu_limits(self):
        with McpClient(timeout=20.0) as client:
            info = client.initialize()
            self.assertEqual(info["serverInfo"]["name"], "bend-mem")
            self.assertTrue(set(router.tool_names()).issubset({tool["name"] for tool in client.list_tools()}))
            result = client.call_tool("inspect_gpu_limits")
        self.assertFalse(result["isError"])
        self.assertTrue(result["structuredContent"]["particle_layout"]["layout_valid"])


if __name__ == "__main__":
    unittest.main()
