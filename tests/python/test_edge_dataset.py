import csv
import json
import tempfile
import unittest
from pathlib import Path

from tools.edge_dataset import (
    FIELDNAMES,
    FeatureBuildError,
    build_feature_rows,
    read_label_segments,
    write_feature_csv,
)


def write_jsonl(path, records):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(
        "".join(json.dumps(record, separators=(",", ":")) + "\n" for record in records),
        encoding="utf-8",
    )


def fusion_record(device_ms, *, motion, presence, impact, node2_presence, degraded=0):
    return {
        "schema": 1,
        "kind": "fusion",
        "source": "serial",
        "received_at_ms": 1_780_000_000_000 + device_ms,
        "device_ms": device_ms,
        "data": {
            "motion": motion,
            "presence": presence,
            "impact": impact,
            "active": 3,
            "stale": 0,
            "offline": 0,
            "impact_nodes": 2 if impact >= 0.6 else 1,
            "degraded": degraded,
            "node1_motion": motion * 0.5,
            "node1_presence": 0.30,
            "node1_impact": impact * 0.5,
            "node1_weight": 0.90,
            "node2_motion": motion,
            "node2_presence": node2_presence,
            "node2_impact": impact,
            "node2_weight": 0.80,
            "node3_motion": motion * 0.25,
            "node3_presence": 0.60,
            "node3_impact": impact * 0.25,
            "node3_weight": 0.70,
        },
    }


class EdgeDatasetTests(unittest.TestCase):
    def test_read_label_segments_defaults_split_and_resolves_capture_path(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            capture = root / "captures" / "sample.jsonl"
            write_jsonl(capture, [fusion_record(1000, motion=0.1, presence=0.2, impact=0.3, node2_presence=0.4)])
            labels = root / "labels.jsonl"
            write_jsonl(
                labels,
                [
                    {
                        "capture": "captures/sample.jsonl",
                        "label": "hand_wave",
                        "start_device_ms": 1000,
                        "end_device_ms": 5000,
                    }
                ],
            )

            segments = read_label_segments(labels, capture_root=root)

            self.assertEqual(len(segments), 1)
            self.assertEqual(segments[0].capture, capture)
            self.assertEqual(segments[0].label, "hand_wave")
            self.assertEqual(segments[0].split, "train")
            self.assertEqual(segments[0].start_device_ms, 1000)
            self.assertEqual(segments[0].end_device_ms, 5000)

    def test_read_label_segments_rejects_unknown_label_and_bad_range(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            capture = root / "sample.jsonl"
            write_jsonl(capture, [])
            labels = root / "labels.jsonl"
            write_jsonl(
                labels,
                [
                    {
                        "capture": "sample.jsonl",
                        "label": "running_dinosaur",
                        "start_device_ms": 2000,
                        "end_device_ms": 1000,
                    }
                ],
            )

            with self.assertRaisesRegex(ValueError, "line 1"):
                read_label_segments(labels, capture_root=root)

    def test_build_feature_rows_creates_sliding_windows_from_fusion_records(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            capture = root / "sample.jsonl"
            write_jsonl(
                capture,
                [
                    fusion_record(1000, motion=0.10, presence=0.20, impact=0.30, node2_presence=0.40),
                    fusion_record(2000, motion=0.30, presence=0.40, impact=0.70, node2_presence=0.70),
                    fusion_record(3000, motion=0.50, presence=0.60, impact=0.90, node2_presence=0.80, degraded=1),
                    fusion_record(4000, motion=0.70, presence=0.80, impact=0.20, node2_presence=0.20),
                ],
            )
            labels = root / "labels.jsonl"
            write_jsonl(
                labels,
                [
                    {
                        "capture": "sample.jsonl",
                        "label": "object_topple",
                        "start_device_ms": 1000,
                        "end_device_ms": 5000,
                        "split": "train",
                    }
                ],
            )
            segments = read_label_segments(labels, capture_root=root)

            rows = build_feature_rows(segments, window_ms=2000, stride_ms=1000, min_samples=2)

            self.assertEqual(len(rows), 3)
            first = rows[0]
            self.assertEqual(first["label"], "object_topple")
            self.assertEqual(first["sample_count"], 2)
            self.assertEqual(first["window_start_device_ms"], 1000)
            self.assertEqual(first["window_end_device_ms"], 3000)
            self.assertAlmostEqual(first["fusion_motion_mean"], 0.20)
            self.assertAlmostEqual(first["fusion_impact_max"], 0.70)
            self.assertAlmostEqual(first["node2_presence_delta"], 0.30)
            self.assertAlmostEqual(first["active_ratio"], 1.00)
            self.assertAlmostEqual(rows[1]["degraded_ratio"], 0.50)

    def test_build_feature_rows_rejects_label_without_enough_fusion_samples(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            capture = root / "sample.jsonl"
            write_jsonl(capture, [fusion_record(1000, motion=0.1, presence=0.2, impact=0.3, node2_presence=0.4)])
            labels = root / "labels.jsonl"
            write_jsonl(
                labels,
                [
                    {
                        "capture": "sample.jsonl",
                        "label": "empty",
                        "start_device_ms": 1000,
                        "end_device_ms": 5000,
                    }
                ],
            )
            segments = read_label_segments(labels, capture_root=root)

            with self.assertRaisesRegex(FeatureBuildError, "not enough fusion samples"):
                build_feature_rows(segments, window_ms=2000, stride_ms=1000, min_samples=2)

    def test_write_feature_csv_uses_stable_header_order(self):
        row = {field: 0 for field in FIELDNAMES}
        row.update(
            {
                "label": "hand_wave",
                "split": "train",
                "capture": "captures/sample.jsonl",
                "window_start_device_ms": 1000,
                "window_end_device_ms": 3000,
                "sample_count": 2,
            }
        )
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory) / "features.csv"

            write_feature_csv(output, [row])

            with output.open(encoding="utf-8", newline="") as handle:
                reader = csv.DictReader(handle)
                self.assertEqual(reader.fieldnames, FIELDNAMES)
                self.assertEqual(next(reader)["label"], "hand_wave")

    def test_missing_node_telemetry_stays_blank_in_csv_instead_of_fake_zero(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            capture = root / "sample.jsonl"
            write_jsonl(
                capture,
                [
                    {
                        "type": "FUSION",
                        "motion": 0.10,
                        "presence": 0.20,
                        "impact": 0.30,
                        "active": 3,
                        "stale": 0,
                        "offline": 0,
                        "impact_nodes": 0,
                        "degraded": 0,
                        "state": "NORMAL",
                        "device_ms": 1000,
                    },
                    {
                        "type": "FUSION",
                        "motion": 0.12,
                        "presence": 0.25,
                        "impact": 0.35,
                        "active": 3,
                        "stale": 0,
                        "offline": 0,
                        "impact_nodes": 0,
                        "degraded": 0,
                        "state": "NORMAL",
                        "device_ms": 2000,
                    },
                    {
                        "type": "FUSION",
                        "motion": 0.11,
                        "presence": 0.22,
                        "impact": 0.33,
                        "active": 3,
                        "stale": 0,
                        "offline": 0,
                        "impact_nodes": 0,
                        "degraded": 0,
                        "state": "NORMAL",
                        "device_ms": 3000,
                    },
                    {
                        "type": "FUSION",
                        "motion": 0.09,
                        "presence": 0.21,
                        "impact": 0.29,
                        "active": 3,
                        "stale": 0,
                        "offline": 0,
                        "impact_nodes": 0,
                        "degraded": 0,
                        "state": "NORMAL",
                        "device_ms": 4000,
                    },
                ],
            )
            labels = root / "labels.jsonl"
            write_jsonl(
                labels,
                [
                    {
                        "capture": "sample.jsonl",
                        "label": "empty",
                        "start_device_ms": 1000,
                        "end_device_ms": 5000,
                    }
                ],
            )

            rows = build_feature_rows(
                read_label_segments(labels, capture_root=root),
                window_ms=4000,
                stride_ms=1000,
                min_samples=2,
            )
            output = root / "features.csv"

            write_feature_csv(output, rows)

            with output.open(encoding="utf-8", newline="") as handle:
                row = next(csv.DictReader(handle))
            self.assertEqual(row["node1_motion_mean"], "")


if __name__ == "__main__":
    unittest.main()
