import asyncio
import json
import unittest
from unittest import mock

from aiohttp.test_utils import TestClient, TestServer

from dashboard.server import create_app, main


class FakeSource:
    mode = "replay"

    def __init__(self):
        self.publish = None
        self.controls = []
        self.started = asyncio.Event()
        self.stop = asyncio.Event()

    async def run(self, publish):
        self.publish = publish
        self.started.set()
        await self.stop.wait()

    def pause(self):
        self.controls.append(("pause", None))

    def resume(self):
        self.controls.append(("resume", None))

    def set_speed(self, speed):
        self.controls.append(("speed", speed))


class DashboardServerTests(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.source = FakeSource()
        self.now_ms = 1_500
        self.app = create_app(
            source=self.source,
            clock_ms=lambda: self.now_ms,
            snapshot_interval=0.01,
        )
        self.client = TestClient(TestServer(self.app))
        await self.client.start_server()
        await asyncio.wait_for(self.source.started.wait(), timeout=1)

    async def asyncTearDown(self):
        self.source.stop.set()
        await self.client.close()

    async def receive_snapshot(self, socket, predicate=lambda _snapshot: True):
        for _ in range(50):
            message = await asyncio.wait_for(socket.receive_json(), timeout=1)
            if message["kind"] == "snapshot" and predicate(message["data"]):
                return message["data"]
        self.fail("matching snapshot was not received")

    async def test_serves_dashboard_and_snapshot(self):
        page = await self.client.get("/")
        snapshot = await self.client.get("/api/snapshot")

        self.assertEqual(page.status, 200)
        text = await page.text()
        self.assertIn("Wi-Fi 感知实验台", text)
        self.assertIn("相对空间扰动（定性）", text)
        payload = await snapshot.json()
        self.assertEqual(payload["schema"], 1)
        self.assertEqual(payload["audience_verdict"], "感知数据不可用")

    async def test_serves_jsonp_snapshot_for_script_tag_fallback(self):
        response = await self.client.get("/api/snapshot.js")

        self.assertEqual(response.status, 200)
        self.assertEqual(response.content_type, "application/javascript")
        text = await response.text()
        self.assertIn("window.__dashboardSnapshot", text)
        self.assertIn('"schema": 1', text)

    async def test_websocket_gets_snapshot_then_periodic_updated_snapshot(self):
        socket = await self.client.ws_connect("/ws")
        initial = await socket.receive_json()

        self.assertEqual(initial["kind"], "snapshot")
        await self.source.publish(
            {
                "schema": 1,
                "kind": "fusion",
                "source": "replay",
                "received_at_ms": 1_400,
                "device_ms": 100,
                "data": {"motion": 0.05, "presence": 0.2, "impact": 0.1},
            }
        )
        published = await self.receive_snapshot(
            socket, lambda snapshot: snapshot.get("fusion", {}).get("motion") == 0.05
        )

        self.assertEqual(published["fusion"]["motion"], 0.05)
        snapshot = await (await self.client.get("/api/snapshot")).json()
        self.assertEqual(snapshot["audience_verdict"], "环境稳定")
        await socket.close()

    async def test_periodic_snapshot_marks_silent_live_source_stale(self):
        socket = await self.client.ws_connect("/ws")
        await socket.receive_json()
        await self.source.publish(
            {
                "schema": 1,
                "kind": "fusion",
                "source": "serial",
                "received_at_ms": 1_500,
                "device_ms": 100,
                "data": {"motion": 0.05, "presence": 0.2, "impact": 0.1},
            }
        )
        await self.receive_snapshot(socket, lambda snapshot: not snapshot["source"]["stale"])

        self.now_ms = 5_000
        stale = await self.receive_snapshot(socket, lambda snapshot: snapshot["source"]["stale"])

        self.assertTrue(stale["source"]["stale"])
        await socket.close()

    async def test_replay_controls_are_validated(self):
        socket = await self.client.ws_connect("/ws")
        await socket.receive_json()

        await socket.send_json({"action": "pause"})
        await socket.send_json({"action": "resume"})
        await socket.send_json({"action": "speed", "value": 4})
        await socket.send_json({"action": "speed", "value": 3})
        await socket.send_json({"action": "erase"})
        await asyncio.sleep(0.05)

        self.assertEqual(
            self.source.controls,
            [("pause", None), ("resume", None), ("speed", 4)],
        )
        await socket.close()

    async def test_closed_socket_does_not_stop_publication(self):
        socket = await self.client.ws_connect("/ws")
        await socket.receive_json()
        await socket.close()

        await self.source.publish(
            {
                "schema": 1,
                "kind": "fusion",
                "source": "replay",
                "received_at_ms": 1_400,
                "device_ms": None,
                "data": {"motion": 0.05, "presence": 0.2, "impact": 0.1},
            }
        )

        snapshot = await (await self.client.get("/api/snapshot")).json()
        self.assertEqual(snapshot["fusion"]["motion"], 0.05)

    async def test_browser_snapshots_are_history_sampled(self):
        sampled_source = FakeSource()
        sampled_app = create_app(
            source=sampled_source,
            clock_ms=lambda: self.now_ms,
            snapshot_interval=0.01,
            browser_history_samples=5,
        )
        sampled_client = TestClient(TestServer(sampled_app))
        await sampled_client.start_server()
        await asyncio.wait_for(sampled_source.started.wait(), timeout=1)
        try:
            for index in range(12):
                await sampled_source.publish(
                    {
                        "schema": 1,
                        "kind": "fusion",
                        "source": "replay",
                        "received_at_ms": index,
                        "device_ms": index,
                        "data": {
                            "motion": 0.05,
                            "presence": 0.2,
                            "impact": 0.1,
                            "node1_motion": 0.1,
                            "node1_presence": 0.2,
                            "node1_impact": 0.3,
                            "node1_weight": 0.9,
                        },
                    }
                )

            snapshot = await (await sampled_client.get("/api/snapshot")).json()

            self.assertLessEqual(len(snapshot["histories"]["fusion"]), 5)
            self.assertLessEqual(len(snapshot["histories"]["nodes"]["1"]), 5)
        finally:
            sampled_source.stop.set()
            await sampled_client.close()


class DashboardCliTests(unittest.TestCase):
    def test_cli_requires_exactly_one_source(self):
        for args in ([], ["--port", "COM3", "--replay", "capture.jsonl"]):
            with self.subTest(args=args), mock.patch("sys.stderr"), self.assertRaises(
                SystemExit
            ):
                main(args)

    def test_cli_constructs_replay_server(self):
        with mock.patch("dashboard.server.ReplaySource") as source_class, mock.patch(
            "dashboard.server.web.run_app"
        ) as run_app:
            source_class.return_value.mode = "replay"

            result = main(
                [
                    "--replay",
                    "capture.jsonl",
                    "--host",
                    "0.0.0.0",
                    "--port-http",
                    "9000",
                ]
            )

        self.assertEqual(result, 0)
        source_class.assert_called_once()
        run_app.assert_called_once()
        self.assertEqual(run_app.call_args.kwargs["host"], "0.0.0.0")
        self.assertEqual(run_app.call_args.kwargs["port"], 9000)

    def test_cli_constructs_replay_server_with_speed(self):
        with mock.patch("dashboard.server.ReplaySource") as source_class, mock.patch(
            "dashboard.server.web.run_app"
        ):
            source_class.return_value.mode = "replay"

            result = main(["--replay", "capture.jsonl", "--replay-speed", "4"])

        self.assertEqual(result, 0)
        self.assertEqual(source_class.call_args.kwargs["speed"], 4.0)

    def test_cli_live_recording_creates_raw_companion(self):
        with mock.patch("dashboard.server.SerialSource") as source_class, mock.patch(
            "dashboard.server.JsonlRecorder"
        ) as jsonl_recorder, mock.patch(
            "dashboard.server.RawRecorder"
        ) as raw_recorder, mock.patch(
            "dashboard.server.web.run_app"
        ):
            source_class.return_value.mode = "serial"

            result = main(["--port", "COM3", "--record", "capture.jsonl"])

        self.assertEqual(result, 0)
        raw_recorder.assert_called_once()
        self.assertEqual(raw_recorder.call_args.args[0].name, "capture.jsonl.raw")
        source_class.assert_called_once_with(
            "COM3", raw_recorder=raw_recorder.return_value
        )
        jsonl_recorder.assert_called_once()


if __name__ == "__main__":
    unittest.main()
