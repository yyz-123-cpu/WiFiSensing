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
        self.app = create_app(source=self.source, clock_ms=lambda: 1_500)
        self.client = TestClient(TestServer(self.app))
        await self.client.start_server()
        await asyncio.wait_for(self.source.started.wait(), timeout=1)

    async def asyncTearDown(self):
        self.source.stop.set()
        await self.client.close()

    async def test_serves_dashboard_and_snapshot(self):
        page = await self.client.get("/")
        snapshot = await self.client.get("/api/snapshot")

        self.assertEqual(page.status, 200)
        self.assertIn("Wi-Fi 感知实验台", await page.text())
        payload = await snapshot.json()
        self.assertEqual(payload["schema"], 1)
        self.assertEqual(payload["audience_verdict"], "感知数据不可用")

    async def test_websocket_gets_snapshot_then_published_message(self):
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
        published = await socket.receive_json()

        self.assertEqual(published["kind"], "fusion")
        snapshot = await (await self.client.get("/api/snapshot")).json()
        self.assertEqual(snapshot["audience_verdict"], "环境稳定")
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


if __name__ == "__main__":
    unittest.main()
