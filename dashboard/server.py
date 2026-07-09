"""Local HTTP/WebSocket service for the Wi-Fi sensing dashboard."""

from __future__ import annotations

import argparse
import asyncio
import inspect
import json
import time
from pathlib import Path

from aiohttp import WSMsgType, web

from dashboard.state import DashboardState

try:
    from dashboard.sources import JsonlRecorder, RawRecorder, ReplaySource, SerialSource
except ModuleNotFoundError:  # Allows isolated service development before sources land.
    JsonlRecorder = RawRecorder = ReplaySource = SerialSource = None


STATIC_ROOT = Path(__file__).with_name("static")
ALLOWED_REPLAY_SPEEDS = frozenset({0.5, 1.0, 2.0, 4.0})
DEFAULT_SNAPSHOT_INTERVAL = 0.50
DEFAULT_SOCKET_SEND_TIMEOUT = 0.20
DEFAULT_BROWSER_HISTORY_SAMPLES = 240


def _system_clock_ms() -> int:
    return int(time.time() * 1000)


def create_app(
    *,
    source,
    recorder=None,
    clock_ms=None,
    snapshot_interval=DEFAULT_SNAPSHOT_INTERVAL,
    socket_send_timeout=DEFAULT_SOCKET_SEND_TIMEOUT,
    browser_history_samples=DEFAULT_BROWSER_HISTORY_SAMPLES,
) -> web.Application:
    """Create the local dashboard service around one serial or replay source."""
    clock = clock_ms or _system_clock_ms
    state = DashboardState()
    sockets: set[web.WebSocketResponse] = set()
    source_task: asyncio.Task | None = None
    broadcast_task: asyncio.Task | None = None

    state.apply(
        {
            "schema": 1,
            "kind": "source_state",
            "source": getattr(source, "mode", None) or "unknown",
            "received_at_ms": clock(),
            "device_ms": None,
            "data": {
                "state": "starting",
                "mode": getattr(source, "mode", None) or "unknown",
            },
        }
    )

    async def publish(message: dict) -> None:
        state.apply(message)
        if recorder is not None:
            try:
                result = recorder.write(message)
                if inspect.isawaitable(result):
                    await result
            except OSError as error:
                state.apply(
                    {
                        "schema": 1,
                        "kind": "diagnostic",
                        "source": message.get("source", "serial"),
                        "received_at_ms": clock(),
                        "device_ms": None,
                        "data": {"recording_error": str(error)},
                    }
                )
    async def send_snapshot(socket: web.WebSocketResponse, payload: dict) -> bool:
        try:
            await asyncio.wait_for(
                socket.send_json(payload),
                timeout=socket_send_timeout,
            )
            return True
        except (ConnectionError, RuntimeError, TimeoutError):
            return False

    async def broadcast_snapshots() -> None:
        while True:
            await asyncio.sleep(snapshot_interval)
            current = tuple(sockets)
            if not current:
                continue
            payload = {
                "schema": 1,
                "kind": "snapshot",
                "data": state.snapshot(
                    clock(), max_history_samples=browser_history_samples
                ),
            }
            results = await asyncio.gather(
                *(send_snapshot(socket, payload) for socket in current)
            )
            for socket, sent in zip(current, results):
                if not sent:
                    sockets.discard(socket)

    async def index(_request: web.Request) -> web.FileResponse:
        return web.FileResponse(STATIC_ROOT / "index.html")

    async def snapshot(_request: web.Request) -> web.Response:
        return web.json_response(
            state.snapshot(clock(), max_history_samples=browser_history_samples)
        )

    async def snapshot_script(_request: web.Request) -> web.Response:
        payload = state.snapshot(
            clock(), max_history_samples=min(browser_history_samples, 80)
        )
        body = (
            "window.__dashboardSnapshot && "
            f"window.__dashboardSnapshot({json.dumps(payload, ensure_ascii=False)});"
        )
        return web.Response(text=body, content_type="application/javascript")

    async def websocket(request: web.Request) -> web.WebSocketResponse:
        socket = web.WebSocketResponse(heartbeat=20)
        await socket.prepare(request)
        sockets.add(socket)
        try:
            await socket.send_json(
                {
                    "schema": 1,
                    "kind": "snapshot",
                    "data": state.snapshot(
                        clock(), max_history_samples=browser_history_samples
                    ),
                }
            )
        except (ConnectionError, RuntimeError):
            sockets.discard(socket)
            return socket
        try:
            async for incoming in socket:
                if incoming.type != WSMsgType.TEXT:
                    continue
                try:
                    command = json.loads(incoming.data)
                except json.JSONDecodeError:
                    continue
                action = command.get("action")
                if action == "pause" and callable(getattr(source, "pause", None)):
                    source.pause()
                elif action == "resume" and callable(getattr(source, "resume", None)):
                    source.resume()
                elif (
                    action == "speed"
                    and command.get("value") in ALLOWED_REPLAY_SPEEDS
                    and callable(getattr(source, "set_speed", None))
                ):
                    source.set_speed(float(command["value"]))
        finally:
            sockets.discard(socket)
        return socket

    async def start_source(_app: web.Application) -> None:
        nonlocal source_task, broadcast_task
        source_task = asyncio.create_task(source.run(publish), name="dashboard-source")
        broadcast_task = asyncio.create_task(
            broadcast_snapshots(), name="dashboard-snapshot-broadcast"
        )

    async def stop_source(_app: web.Application) -> None:
        if callable(getattr(source, "stop", None)):
            source.stop()
        for task in (source_task, broadcast_task):
            if task is None:
                continue
            task.cancel()
            try:
                await task
            except asyncio.CancelledError:
                pass

    app = web.Application()
    app.router.add_get("/", index)
    app.router.add_get("/api/snapshot", snapshot)
    app.router.add_get("/api/snapshot.js", snapshot_script)
    app.router.add_get("/ws", websocket)
    app.router.add_static("/static", STATIC_ROOT)
    app.on_startup.append(start_source)
    app.on_cleanup.append(stop_source)
    return app


def _parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Serve the Wi-Fi sensing dashboard.")
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--port", help="Coordinator serial port, for example COM3.")
    source.add_argument("--replay", type=Path, help="Existing structured JSONL capture.")
    parser.add_argument(
        "--replay-speed",
        type=float,
        choices=sorted(ALLOWED_REPLAY_SPEEDS),
        default=1.0,
        help="Replay speed multiplier. Valid values: 0.5, 1, 2, 4.",
    )
    parser.add_argument("--record", type=Path, help="Append normalized browser records here.")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port-http", type=int, default=8765)
    return parser


def main(argv=None) -> int:
    args = _parser().parse_args(argv)
    if args.replay is not None:
        if ReplaySource is None:
            raise RuntimeError("dashboard replay source is unavailable")
        source = ReplaySource(args.replay, speed=args.replay_speed)
    else:
        if SerialSource is None:
            raise RuntimeError("dashboard serial source is unavailable")
        raw_recorder = (
            RawRecorder(Path(f"{args.record}.raw"))
            if args.record is not None
            else None
        )
        source = SerialSource(args.port, raw_recorder=raw_recorder)
    recorder = JsonlRecorder(args.record) if args.record is not None else None
    web.run_app(
        create_app(source=source, recorder=recorder),
        host=args.host,
        port=args.port_http,
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
