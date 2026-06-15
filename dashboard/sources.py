"""Recording, replay, and serial inputs for the upper-computer dashboard."""

from __future__ import annotations

import asyncio
import inspect
import json
import time
from datetime import datetime
from pathlib import Path
from typing import Callable

from dashboard.protocol import normalize_jsonl_record, normalize_line


REPLAY_SPEEDS = frozenset({0.5, 1.0, 2.0, 4.0})
DEFAULT_BAUD = 921600
DEFAULT_RECONNECT_DELAY = 1.0
DEFAULT_MAX_RECONNECT_DELAY = 5.0
_EVIDENCE_KINDS = frozenset({"health", "fusion", "event"})


def _system_clock_ms() -> int:
    return time.time_ns() // 1_000_000


async def _publish(publish, message: dict) -> None:
    result = publish(message)
    if inspect.isawaitable(result):
        await result


def _message(kind: str, source: str, received_at_ms: int, data: dict) -> dict:
    return {
        "schema": 1,
        "kind": kind,
        "source": source,
        "received_at_ms": received_at_ms,
        "device_ms": None,
        "data": data,
    }


def _record_time_ms(record: dict) -> int | None:
    host_timestamp = record.get("host_timestamp")
    if isinstance(host_timestamp, str):
        try:
            return int(
                datetime.fromisoformat(host_timestamp.replace("Z", "+00:00")).timestamp()
                * 1000
            )
        except ValueError:
            pass
    device_ms = record.get("device_ms")
    if isinstance(device_ms, int):
        return device_ms
    received_at_ms = record.get("received_at_ms")
    return received_at_ms if isinstance(received_at_ms, int) else None


def _normalize_replay_record(record: dict, received_at_ms: int) -> dict | None:
    if (
        isinstance(record, dict)
        and record.get("schema") == 1
        and record.get("kind") in _EVIDENCE_KINDS
        and isinstance(record.get("data"), dict)
    ):
        return {
            "schema": 1,
            "kind": record["kind"],
            "source": "replay",
            "received_at_ms": received_at_ms,
            "device_ms": record.get("device_ms"),
            "data": dict(record["data"]),
        }
    return normalize_jsonl_record(
        record,
        source="replay",
        received_at_ms=received_at_ms,
    )


class JsonlRecorder:
    """Append normalized dashboard envelopes to a flushed JSONL stream."""

    def __init__(self, output) -> None:
        if isinstance(output, (str, Path)):
            self._output = Path(output).open("a", encoding="utf-8")
            self._owns_output = True
        else:
            self._output = output
            self._owns_output = False

    def write(self, message: dict) -> None:
        self._output.write(json.dumps(message, separators=(",", ":")) + "\n")
        self._output.flush()

    def close(self) -> None:
        if self._owns_output and not self._output.closed:
            self._output.close()

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc_value, traceback) -> None:
        self.close()


class RawRecorder:
    """Append exact serial bytes to a flushed evidence stream."""

    def __init__(self, output) -> None:
        if isinstance(output, (str, Path)):
            self._output = Path(output).open("ab")
            self._owns_output = True
        else:
            self._output = output
            self._owns_output = False

    def write(self, raw_line) -> None:
        raw_bytes = raw_line if isinstance(raw_line, bytes) else str(raw_line).encode()
        self._output.write(raw_bytes)
        self._output.flush()

    def close(self) -> None:
        if self._owns_output and not self._output.closed:
            self._output.close()

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc_value, traceback) -> None:
        self.close()


class ReplaySource:
    """Publish an existing capture in timestamp order at a controlled speed."""

    mode = "replay"

    def __init__(
        self,
        path,
        *,
        speed: float = 1.0,
        sleep: Callable = asyncio.sleep,
        clock_ms: Callable[[], int] = _system_clock_ms,
        recorder: JsonlRecorder | None = None,
    ) -> None:
        self.path = Path(path)
        self._sleep = sleep
        self._clock_ms = clock_ms
        self._recorder = recorder
        self._resume_event = asyncio.Event()
        self._resume_event.set()
        self._stopped = False
        self._corrupt_jsonl = 0
        self._recording_errors = 0
        self.set_speed(speed)

    def pause(self) -> None:
        self._resume_event.clear()

    def resume(self) -> None:
        self._resume_event.set()

    def stop(self) -> None:
        self._stopped = True
        self._resume_event.set()

    def set_speed(self, speed: float) -> None:
        converted = float(speed)
        if converted not in REPLAY_SPEEDS:
            raise ValueError(f"unsupported replay speed: {speed!r}")
        self.speed = converted

    async def run(self, publish) -> None:
        previous_record_ms = None
        await self._state(publish, "connected")
        try:
            with self.path.open(encoding="utf-8") as capture:
                for line_number, line in enumerate(capture, start=1):
                    if self._stopped:
                        break
                    await self._resume_event.wait()
                    try:
                        record = json.loads(line)
                    except (json.JSONDecodeError, TypeError):
                        self._corrupt_jsonl += 1
                        await self._diagnostic(
                            publish,
                            corrupt_jsonl=self._corrupt_jsonl,
                            line_number=line_number,
                        )
                        continue

                    record_ms = _record_time_ms(record) if isinstance(record, dict) else None
                    message = _normalize_replay_record(record, self._clock_ms())
                    if message is None:
                        self._corrupt_jsonl += 1
                        await self._diagnostic(
                            publish,
                            corrupt_jsonl=self._corrupt_jsonl,
                            line_number=line_number,
                        )
                        continue

                    if previous_record_ms is not None and record_ms is not None:
                        delay = max(0.0, (record_ms - previous_record_ms) / 1000 / self.speed)
                        if delay:
                            await self._sleep(delay)
                            await self._resume_event.wait()
                    previous_record_ms = record_ms
                    await self._record_and_publish(publish, message)
        finally:
            await self._state(publish, "stopped")

    async def _record_and_publish(self, publish, message: dict) -> None:
        if self._recorder is not None:
            try:
                self._recorder.write(message)
            except (OSError, ValueError, TypeError) as error:
                self._recording_errors += 1
                await self._diagnostic(
                    publish,
                    recording_errors=self._recording_errors,
                    error=str(error),
                )
        await _publish(publish, message)

    async def _state(self, publish, state: str) -> None:
        await _publish(
            publish,
            _message(
                "source_state",
                "replay",
                self._clock_ms(),
                {"state": state, "mode": "replay"},
            ),
        )

    async def _diagnostic(self, publish, **data) -> None:
        await _publish(
            publish,
            _message("diagnostic", "replay", self._clock_ms(), data),
        )


def _open_serial(*, port: str, baudrate: int, timeout: float):
    import serial

    serial_port = serial.Serial(port=None, baudrate=baudrate, timeout=timeout)
    serial_port.dtr = False
    serial_port.rts = False
    serial_port.port = port
    serial_port.open()
    return serial_port


class SerialSource:
    """Continuously normalize serial evidence and reconnect after failures."""

    mode = "serial"

    def __init__(
        self,
        port: str,
        *,
        baudrate: int = DEFAULT_BAUD,
        timeout: float = 1.0,
        reconnect_delay: float = DEFAULT_RECONNECT_DELAY,
        max_reconnect_delay: float = DEFAULT_MAX_RECONNECT_DELAY,
        serial_factory: Callable = _open_serial,
        sleep: Callable = asyncio.sleep,
        clock_ms: Callable[[], int] = _system_clock_ms,
        recorder: JsonlRecorder | None = None,
        raw_recorder: RawRecorder | None = None,
    ) -> None:
        if reconnect_delay < 0 or max_reconnect_delay < 0:
            raise ValueError("reconnect delays must not be negative")
        self.port = port
        self.baudrate = baudrate
        self.timeout = timeout
        self.reconnect_delay = min(reconnect_delay, max_reconnect_delay)
        self.max_reconnect_delay = max_reconnect_delay
        self._serial_factory = serial_factory
        self._sleep = sleep
        self._clock_ms = clock_ms
        self._recorder = recorder
        self._raw_recorder = raw_recorder
        self._stopped = False
        self._malformed_lines = 0
        self._recording_errors = 0

    def stop(self) -> None:
        self._stopped = True

    async def run(self, publish) -> None:
        serial_port = None
        delay = self.reconnect_delay
        try:
            while not self._stopped:
                try:
                    serial_port = await asyncio.to_thread(
                        self._serial_factory,
                        port=self.port,
                        baudrate=self.baudrate,
                        timeout=self.timeout,
                    )
                    serial_port.dtr = False
                    serial_port.rts = False
                    delay = self.reconnect_delay
                    await self._state(publish, "connected")

                    while not self._stopped:
                        raw_line = await asyncio.to_thread(serial_port.readline)
                        if not raw_line:
                            continue
                        if self._raw_recorder is not None:
                            try:
                                self._raw_recorder.write(raw_line)
                            except (OSError, ValueError, TypeError) as error:
                                self._recording_errors += 1
                                await self._diagnostic(
                                    publish,
                                    recording_errors=self._recording_errors,
                                    error=str(error),
                                )
                        line = (
                            raw_line.decode("utf-8", errors="replace")
                            if isinstance(raw_line, bytes)
                            else str(raw_line)
                        )
                        message = normalize_line(
                            line,
                            source="serial",
                            received_at_ms=self._clock_ms(),
                        )
                        if message is None:
                            self._malformed_lines += 1
                            await self._diagnostic(
                                publish, malformed_lines=self._malformed_lines
                            )
                            continue
                        await self._record_and_publish(publish, message)
                except Exception as error:
                    await self._state(
                        publish,
                        "reconnecting",
                        error=str(error),
                        reconnect_delay=delay,
                    )
                finally:
                    if serial_port is not None:
                        await asyncio.to_thread(serial_port.close)
                        serial_port = None

                if not self._stopped:
                    await self._sleep(delay)
                    delay = min(max(delay * 2, self.reconnect_delay), self.max_reconnect_delay)
        finally:
            if serial_port is not None:
                await asyncio.to_thread(serial_port.close)
            await self._state(publish, "stopped")

    async def _record_and_publish(self, publish, message: dict) -> None:
        if self._recorder is not None:
            try:
                self._recorder.write(message)
            except (OSError, ValueError, TypeError) as error:
                self._recording_errors += 1
                await self._diagnostic(
                    publish,
                    recording_errors=self._recording_errors,
                    error=str(error),
                )
        await _publish(publish, message)

    async def _state(self, publish, state: str, **extra) -> None:
        await _publish(
            publish,
            _message(
                "source_state",
                "serial",
                self._clock_ms(),
                {
                    "state": state,
                    "mode": "serial",
                    "port": self.port,
                    **extra,
                },
            ),
        )

    async def _diagnostic(self, publish, **data) -> None:
        await _publish(
            publish,
            _message("diagnostic", "serial", self._clock_ms(), data),
        )
