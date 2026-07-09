import json
import tempfile
import unittest
from pathlib import Path

from tools.build_demo_replay import trim_capture


def envelope(kind, received_at_ms, device_ms, **data):
    return {
        "schema": 1,
        "kind": kind,
        "source": "serial",
        "received_at_ms": received_at_ms,
        "device_ms": device_ms,
        "data": data,
    }


class DemoReplayToolTests(unittest.TestCase):
    def test_trim_capture_keeps_only_requested_time_window(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "capture.jsonl"
            output = Path(directory) / "demo.jsonl"
            records = [
                envelope("fusion", 1_000, 10_000, motion=0.01),
                envelope("fusion", 1_100, 10_100, motion=0.02),
                envelope("event", 1_200, 10_200, event="LOCAL_CHANGE_START"),
                envelope("event", 1_300, 10_300, event="LOCAL_CHANGE_END"),
                envelope("fusion", 1_400, 10_400, motion=0.03),
            ]
            source.write_text(
                "".join(json.dumps(record) + "\n" for record in records),
                encoding="utf-8",
            )

            summary = trim_capture(source, output, start_device_ms=10_100, end_device_ms=10_300)

            kept = [
                json.loads(line)
                for line in output.read_text(encoding="utf-8").splitlines()
            ]
            self.assertEqual([record["device_ms"] for record in kept], [10_100, 10_200, 10_300])
            self.assertEqual(summary["records"], 3)
            self.assertEqual(summary["events"], 2)

    def test_trim_capture_rejects_empty_window(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "capture.jsonl"
            output = Path(directory) / "demo.jsonl"
            source.write_text(
                json.dumps(envelope("fusion", 1_000, 10_000, motion=0.01)) + "\n",
                encoding="utf-8",
            )

            with self.assertRaises(ValueError):
                trim_capture(source, output, start_device_ms=11_000, end_device_ms=12_000)


if __name__ == "__main__":
    unittest.main()
