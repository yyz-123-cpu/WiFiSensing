import asyncio
import io
import json
import tempfile
import unittest
from pathlib import Path

from dashboard.sources import JsonlRecorder, RawRecorder, ReplaySource, SerialSource


def health_record(tx_pps, host_timestamp):
    return {
        "type": "HEALTH",
        "role": "coordinator",
        "tx_pps": tx_pps,
        "send_failures": 0,
        "host_timestamp": host_timestamp,
    }


def health_line(tx_pps=100):
    return f"HEALTH,role=coordinator,tx_pps={tx_pps},send_failures=0\n".encode()


def write_jsonl(path, records):
    path.write_text(
        "".join(json.dumps(record) + "\n" for record in records),
        encoding="utf-8",
    )


class FlushCountingBuffer(io.StringIO):
    def __init__(self):
        super().__init__()
        self.flushes = 0

    def flush(self):
        self.flushes += 1
        super().flush()


class FlushCountingBytesBuffer(io.BytesIO):
    def __init__(self):
        super().__init__()
        self.flushes = 0

    def flush(self):
        self.flushes += 1
        super().flush()


class FakeSerial:
    def __init__(self, reads):
        self.reads = iter(reads)
        self.dtr = True
        self.rts = True
        self.closed = False

    def readline(self):
        item = next(self.reads)
        if isinstance(item, BaseException):
            raise item
        return item

    def close(self):
        self.closed = True


class FailingRecorder:
    def write(self, message):
        raise OSError("disk full")


class JsonlRecorderTests(unittest.TestCase):
    def test_appends_one_normalized_envelope_per_line_and_flushes(self):
        output = FlushCountingBuffer()
        recorder = JsonlRecorder(output)
        messages = [
            {
                "schema": 1,
                "kind": "health",
                "source": "serial",
                "received_at_ms": 10,
                "device_ms": None,
                "data": {"role": "coordinator"},
            },
            {
                "schema": 1,
                "kind": "fusion",
                "source": "serial",
                "received_at_ms": 20,
                "device_ms": 15,
                "data": {"motion": 0.2},
            },
        ]

        for message in messages:
            recorder.write(message)

        self.assertEqual(
            [json.loads(line) for line in output.getvalue().splitlines()],
            messages,
        )
        self.assertEqual(output.flushes, 2)

    def test_path_recorder_appends_instead_of_replacing_existing_records(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "recording.jsonl"
            path.write_text('{"existing":true}\n', encoding="utf-8")

            recorder = JsonlRecorder(path)
            recorder.write({"schema": 1, "kind": "health"})
            recorder.close()

            records = [json.loads(line) for line in path.read_text(encoding="utf-8").splitlines()]
            self.assertEqual(records[0], {"existing": True})
            self.assertEqual(records[1]["kind"], "health")


class RawRecorderTests(unittest.TestCase):
    def test_preserves_exact_serial_bytes_and_flushes(self):
        output = FlushCountingBytesBuffer()
        recorder = RawRecorder(output)

        recorder.write(b"\xffraw serial\r\n")

        self.assertEqual(output.getvalue(), b"\xffraw serial\r\n")
        self.assertEqual(output.flushes, 1)


class ReplaySourceTests(unittest.IsolatedAsyncioTestCase):
    async def test_replays_normalized_envelopes_written_by_recorder(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "recording.jsonl"
            recorded = {
                "schema": 1,
                "kind": "health",
                "source": "serial",
                "received_at_ms": 1_000,
                "device_ms": None,
                "data": {"role": "coordinator", "tx_pps": 100, "send_failures": 0},
            }
            recorder = JsonlRecorder(path)
            recorder.write(recorded)
            recorder.close()
            published = []

            source = ReplaySource(path, clock_ms=lambda: 2_000)
            await source.run(published.append)

            evidence = [message for message in published if message["kind"] == "health"]
            self.assertEqual(len(evidence), 1)
            self.assertEqual(evidence[0]["source"], "replay")
            self.assertEqual(evidence[0]["received_at_ms"], 2_000)
            self.assertEqual(evidence[0]["data"], recorded["data"])

    async def test_preserves_order_and_applies_supported_replay_speeds(self):
        records = [
            health_record(1, "2026-06-15T10:00:00.000Z"),
            health_record(2, "2026-06-15T10:00:01.000Z"),
        ]

        for speed in (0.5, 1, 2, 4):
            with self.subTest(speed=speed), tempfile.TemporaryDirectory() as directory:
                path = Path(directory) / "capture.jsonl"
                write_jsonl(path, records)
                sleeps = []
                published = []

                async def fake_sleep(delay):
                    sleeps.append(delay)

                source = ReplaySource(path, speed=speed, sleep=fake_sleep, clock_ms=lambda: 50)
                await source.run(published.append)

                evidence = [message for message in published if message["kind"] == "health"]
                self.assertEqual([message["data"]["tx_pps"] for message in evidence], [1, 2])
                self.assertEqual(sleeps, [1.0 / speed])

    async def test_pause_and_resume_do_not_skip_records(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "capture.jsonl"
            write_jsonl(
                path,
                [
                    health_record(1, "2026-06-15T10:00:00.000Z"),
                    health_record(2, "2026-06-15T10:00:00.010Z"),
                ],
            )
            published = []
            source = ReplaySource(path, sleep=lambda delay: asyncio.sleep(0))

            async def publish(message):
                published.append(message)
                if message["kind"] == "health" and message["data"]["tx_pps"] == 1:
                    source.pause()

            task = asyncio.create_task(source.run(publish))
            await asyncio.sleep(0)
            await asyncio.sleep(0)

            self.assertEqual(
                [message["data"]["tx_pps"] for message in published if message["kind"] == "health"],
                [1],
            )
            self.assertFalse(task.done())

            source.resume()
            await task

            self.assertEqual(
                [message["data"]["tx_pps"] for message in published if message["kind"] == "health"],
                [1, 2],
            )

    async def test_corrupt_jsonl_increments_diagnostics_and_continues(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "capture.jsonl"
            path.write_text(
                json.dumps(health_record(1, "2026-06-15T10:00:00.000Z"))
                + "\n{broken json\n"
                + json.dumps(health_record(2, "2026-06-15T10:00:00.100Z"))
                + "\n",
                encoding="utf-8",
            )
            published = []

            source = ReplaySource(path, sleep=lambda delay: asyncio.sleep(0))
            await source.run(published.append)

            evidence = [message for message in published if message["kind"] == "health"]
            diagnostics = [message for message in published if message["kind"] == "diagnostic"]
            self.assertEqual([message["data"]["tx_pps"] for message in evidence], [1, 2])
            self.assertEqual(diagnostics[-1]["data"]["corrupt_jsonl"], 1)

    def test_rejects_unsupported_speed(self):
        with self.assertRaises(ValueError):
            ReplaySource("capture.jsonl", speed=3)

        source = ReplaySource("capture.jsonl")
        self.assertEqual(source.mode, "replay")
        with self.assertRaises(ValueError):
            source.set_speed(0)


class SerialSourceTests(unittest.IsolatedAsyncioTestCase):
    def test_exposes_serial_mode(self):
        self.assertEqual(SerialSource("COM3").mode, "serial")

    async def test_normalizes_lines_counts_malformed_and_publishes_states(self):
        serial_port = FakeSerial([health_line(), b"not structured\n", OSError("disconnected")])
        published = []
        source = SerialSource(
            "COM3",
            serial_factory=lambda **kwargs: serial_port,
            sleep=lambda delay: asyncio.sleep(0),
            clock_ms=lambda: 100,
        )

        async def publish(message):
            published.append(message)
            if message["kind"] == "source_state" and message["data"]["state"] == "reconnecting":
                source.stop()

        await source.run(publish)

        self.assertEqual(
            [message["data"]["state"] for message in published if message["kind"] == "source_state"],
            ["connected", "reconnecting", "stopped"],
        )
        self.assertEqual(
            [message["kind"] for message in published if message["kind"] == "health"],
            ["health"],
        )
        self.assertEqual(
            [message["data"]["malformed_lines"] for message in published if message["kind"] == "diagnostic"],
            [1],
        )
        self.assertFalse(serial_port.dtr)
        self.assertFalse(serial_port.rts)
        self.assertTrue(serial_port.closed)

    async def test_raw_recording_preserves_valid_and_malformed_lines(self):
        raw_output = FlushCountingBytesBuffer()
        serial_port = FakeSerial([health_line(), b"\xffnot structured\r\n"])
        published = []
        source = SerialSource(
            "COM3",
            serial_factory=lambda **kwargs: serial_port,
            raw_recorder=RawRecorder(raw_output),
            clock_ms=lambda: 100,
        )

        async def publish(message):
            published.append(message)
            if message["kind"] == "diagnostic":
                source.stop()

        await source.run(publish)

        self.assertEqual(
            raw_output.getvalue(),
            health_line() + b"\xffnot structured\r\n",
        )
        self.assertEqual(raw_output.flushes, 2)

    async def test_reconnect_delay_is_bounded(self):
        sleeps = []
        published = []

        async def fake_sleep(delay):
            sleeps.append(delay)
            source.stop()

        source = SerialSource(
            "COM3",
            reconnect_delay=10,
            max_reconnect_delay=2,
            serial_factory=lambda **kwargs: (_ for _ in ()).throw(OSError("unavailable")),
            sleep=fake_sleep,
            clock_ms=lambda: 100,
        )
        await source.run(published.append)

        self.assertEqual(sleeps, [2])
        self.assertEqual(
            [message["data"]["state"] for message in published if message["kind"] == "source_state"],
            ["reconnecting", "stopped"],
        )

    async def test_recording_failure_emits_diagnostic_without_dropping_live_message(self):
        serial_port = FakeSerial([health_line()])
        published = []
        source = SerialSource(
            "COM3",
            serial_factory=lambda **kwargs: serial_port,
            recorder=FailingRecorder(),
            clock_ms=lambda: 100,
        )

        async def publish(message):
            published.append(message)
            if message["kind"] == "health":
                source.stop()

        await source.run(publish)

        self.assertIn("health", [message["kind"] for message in published])
        diagnostics = [message for message in published if message["kind"] == "diagnostic"]
        self.assertEqual(diagnostics[-1]["data"]["recording_errors"], 1)


if __name__ == "__main__":
    unittest.main()
