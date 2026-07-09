from pathlib import Path
import unittest


APP_JS = Path(__file__).resolve().parents[2] / "dashboard" / "static" / "app.js"
INDEX_HTML = Path(__file__).resolve().parents[2] / "dashboard" / "static" / "index.html"


class DashboardFrontendStaticTests(unittest.TestCase):
    def test_scene_response_is_precomputed_once_per_node_before_heatmap_loop(self):
        source = APP_JS.read_text(encoding="utf-8")

        self.assertIn("function spatialResponsesByNode(nodes)", source)
        self.assertIn("const responses = spatialResponsesByNode(nodes);", source)
        self.assertIn("const response = responses.get(node.node);", source)

    def test_websocket_snapshots_are_coalesced_before_rendering(self):
        source = APP_JS.read_text(encoding="utf-8")

        self.assertIn("function scheduleRender()", source)
        self.assertIn("scheduleRender();", source)
        self.assertNotIn("if (message.kind === \"snapshot\") snapshot = message.data;\n    render();", source)

    def test_event_timing_is_formatted_in_event_list_and_evidence(self):
        source = APP_JS.read_text(encoding="utf-8")

        self.assertIn("function formatClockMs(ms)", source)
        self.assertIn("function formatDurationMs(ms)", source)
        self.assertIn("confirmation_latency_ms", source)
        self.assertIn("首次检测", source)
        self.assertIn("确认耗时", source)

    def test_snapshot_polling_fallback_keeps_page_alive_without_websocket(self):
        source = APP_JS.read_text(encoding="utf-8")

        self.assertIn("const snapshotPollIntervalMs", source)
        self.assertIn("function loadSnapshotScript()", source)
        self.assertIn("function startSnapshotPolling()", source)
        self.assertIn("/api/snapshot.js?", source)
        self.assertIn("setInterval(loadSnapshotScript, snapshotPollIntervalMs)", source)
        self.assertIn("startSnapshotPolling();", source)

    def test_node_status_uses_audience_facing_metric_labels(self):
        source = APP_JS.read_text(encoding="utf-8")

        self.assertIn("质量", source)
        self.assertIn("响应", source)
        self.assertNotIn("Q=", source)
        self.assertNotIn("P=", source)

    def test_node_panel_explains_response_is_not_an_alarm(self):
        source = INDEX_HTML.read_text(encoding="utf-8")

        self.assertIn("响应=相对基线变化", source)
        self.assertIn("不等同报警", source)


if __name__ == "__main__":
    unittest.main()
