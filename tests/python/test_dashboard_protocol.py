import json
import unittest
from unittest import mock

from dashboard.protocol import envelope, normalize_jsonl_record, normalize_line


FUSION_LINE = (
    "FUSION,motion=0.15,presence=0.75,impact=0.45,active=3,stale=0,"
    "offline=0,impact_nodes=2,degraded=0,state=POST_IMPACT_VERIFY"
)


class EnvelopeTests(unittest.TestCase):
    def test_normalizes_supported_record_types_and_preserves_unknown_fields(self):
        cases = [
            (
                {"type": "HEALTH", "role": "coordinator", "tx_pps": 100},
                "health",
                None,
            ),
            (
                {
                    "type": "FUSION",
                    "motion": 0.15,
                    "presence": 0.75,
                    "device_ms": 123456,
                    "future_metric": 0.42,
                },
                "fusion",
                123456,
            ),
            (
                {
                    "type": "EVENT",
                    "schema": 1,
                    "event": "EPISODE_START",
                    "device_ms": 123500,
                    "episode_id": 7,
                },
                "event",
                123500,
            ),
            (
                {
                    "type": "CALIBRATION",
                    "node": 1,
                    "status": "ready",
                    "frames": 3000,
                    "csi_pps": 100.0,
                    "overflows": 0,
                },
                "calibration",
                None,
            ),
        ]

        for record, kind, device_ms in cases:
            with self.subTest(kind=kind):
                result = envelope(record, source="serial", received_at_ms=1781523000000)

                self.assertEqual(result["schema"], 1)
                self.assertEqual(result["kind"], kind)
                self.assertEqual(result["source"], "serial")
                self.assertEqual(result["received_at_ms"], 1781523000000)
                self.assertEqual(result["device_ms"], device_ms)
                self.assertNotIn("type", result["data"])
                self.assertNotIn("device_ms", result["data"])

        self.assertEqual(cases[1][0]["future_metric"], 0.42)
        self.assertEqual(
            envelope(cases[1][0], source="serial", received_at_ms=1)["data"][
                "future_metric"
            ],
            0.42,
        )

    def test_removes_host_timestamp_without_mutating_record(self):
        record = {
            "type": "HEALTH",
            "role": "coordinator",
            "tx_pps": 100,
            "host_timestamp": "2026-06-15T11:06:15.311Z",
        }

        result = envelope(record, source="replay", received_at_ms=55)

        self.assertNotIn("host_timestamp", result["data"])
        self.assertIn("host_timestamp", record)

    def test_rejects_unsupported_record_types_and_invalid_sources(self):
        with self.assertRaises(ValueError):
            envelope({"type": "FEATURE", "node": 1}, source="serial", received_at_ms=1)
        with self.assertRaises(ValueError):
            envelope({"type": "FUSION"}, source="file", received_at_ms=1)


class NormalizationTests(unittest.TestCase):
    def test_normalize_line_uses_capture_parser(self):
        parsed = {"type": "HEALTH", "role": "coordinator", "tx_pps": 100}

        with mock.patch(
            "dashboard.protocol.capture_serial.parse_line", return_value=parsed
        ) as parse_line:
            result = normalize_line("structured line", source="serial", received_at_ms=7)

        parse_line.assert_called_once_with("structured line")
        self.assertEqual(result["kind"], "health")

    def test_normalize_line_accepts_fusion_and_rejects_malformed_or_unsupported(self):
        result = normalize_line(FUSION_LINE, source="serial", received_at_ms=9)

        self.assertEqual(result["kind"], "fusion")
        self.assertEqual(result["data"]["motion"], 0.15)
        self.assertIsNone(
            normalize_line("not structured", source="serial", received_at_ms=10)
        )
        self.assertIsNone(
            normalize_line(
                "FEATURE,node=1,motion=0.1,presence=0.2,impact=0.3,baseline=0.4",
                source="serial",
                received_at_ms=11,
            )
        )

    def test_normalizes_jsonl_with_or_without_host_timestamp(self):
        with_timestamp = {
            "type": "HEALTH",
            "role": "coordinator",
            "tx_pps": 100,
            "host_timestamp": "2026-06-15T11:06:15.311Z",
        }
        without_timestamp = {"type": "HEALTH", "role": "coordinator", "tx_pps": 100}

        for record in (with_timestamp, without_timestamp):
            with self.subTest(has_timestamp="host_timestamp" in record):
                result = normalize_jsonl_record(
                    record, source="replay", received_at_ms=1781523000000
                )
                self.assertEqual(result["kind"], "health")
                self.assertNotIn("host_timestamp", result["data"])

    def test_normalize_line_accepts_ready_calibration(self):
        result = normalize_line(
            "CALIBRATION,node=1,status=ready,frames=3000,csi_pps=100,overflows=0",
            source="serial",
            received_at_ms=12,
        )

        self.assertEqual(result["kind"], "calibration")
        self.assertEqual(result["data"]["status"], "ready")

    def test_normalizes_capture_shaped_record_without_private_fixture(self):
        record = json.loads(
            '{"type":"FUSION","motion":0.27,"presence":0.47,'
            '"impact":0.64,"active":3,"stale":0,"offline":0,'
            '"impact_nodes":2,"degraded":0,"state":"IMPACT_CANDIDATE",'
            '"device_ms":187050,"host_timestamp":"2026-06-15T11:06:15.207Z"}'
        )

        result = normalize_jsonl_record(
            record, source="replay", received_at_ms=1781523000000
        )

        self.assertEqual(result["kind"], "fusion")
        self.assertEqual(result["device_ms"], 187050)
        self.assertEqual(result["data"]["state"], "IMPACT_CANDIDATE")
        self.assertNotIn("host_timestamp", result["data"])

    def test_rejects_invalid_jsonl_records(self):
        self.assertIsNone(
            normalize_jsonl_record(
                {"type": "FEATURE", "node": 1},
                source="replay",
                received_at_ms=1,
            )
        )
        self.assertIsNone(
            normalize_jsonl_record("not a record", source="replay", received_at_ms=1)
        )


if __name__ == "__main__":
    unittest.main()
