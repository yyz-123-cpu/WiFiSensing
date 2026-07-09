import json
import tempfile
import unittest
from pathlib import Path

from tools.train_edge_baseline import (
    evaluate_model,
    load_feature_rows,
    main,
    numeric_feature_names,
    predict_row,
    train_centroid_model,
)


def write_csv(path: Path, header: list[str], rows: list[list[str]]) -> None:
    path.write_text(
        "\n".join([",".join(header), *(",".join(row) for row in rows)]) + "\n",
        encoding="utf-8",
    )


class EdgeBaselineTrainerTests(unittest.TestCase):
    def test_trains_nearest_centroid_model_and_reports_confusion_matrix(self):
        rows = [
            {
                "label": "empty",
                "split": "train",
                "fusion_motion_mean": "0.10",
                "fusion_impact_max": "0.20",
            },
            {
                "label": "empty",
                "split": "train",
                "fusion_motion_mean": "0.11",
                "fusion_impact_max": "0.21",
            },
            {
                "label": "hand_wave",
                "split": "train",
                "fusion_motion_mean": "0.35",
                "fusion_impact_max": "0.80",
            },
            {
                "label": "hand_wave",
                "split": "train",
                "fusion_motion_mean": "0.37",
                "fusion_impact_max": "0.82",
            },
        ]

        model = train_centroid_model(rows, ["fusion_motion_mean", "fusion_impact_max"])
        summary = evaluate_model(model, rows, ["fusion_motion_mean", "fusion_impact_max"])

        self.assertEqual(summary["labels"], ["empty", "hand_wave"])
        self.assertEqual(summary["confusion"]["empty"]["empty"], 2)
        self.assertEqual(summary["confusion"]["hand_wave"]["hand_wave"], 2)
        self.assertAlmostEqual(summary["accuracy"], 1.0)

    def test_numeric_feature_names_ignore_metadata_columns(self):
        rows = [
            {
                "label": "empty",
                "split": "train",
                "capture": "captures/sample.csv",
                "window_start_device_ms": "1000",
                "fusion_motion_mean": "0.10",
                "node1_motion_mean": "",
                "active_ratio": "1.0",
            }
        ]

        features = numeric_feature_names(rows)

        self.assertEqual(features, ["active_ratio", "fusion_motion_mean"])

    def test_predict_row_ignores_blank_values_but_requires_some_numeric_overlap(self):
        rows = [
            {"label": "empty", "split": "train", "fusion_motion_mean": "0.10", "fusion_impact_max": "0.20"},
            {"label": "hand_wave", "split": "train", "fusion_motion_mean": "0.40", "fusion_impact_max": "0.90"},
        ]
        model = train_centroid_model(rows, ["fusion_motion_mean", "fusion_impact_max"])

        predicted = predict_row(
            model,
            {
                "label": "unknown",
                "split": "train",
                "fusion_motion_mean": "0.11",
                "fusion_impact_max": "",
            },
        )

        self.assertEqual(predicted, "empty")
        with self.assertRaisesRegex(ValueError, "no usable feature values"):
            predict_row(model, {"label": "unknown", "split": "train", "fusion_motion_mean": ""})

    def test_load_feature_rows_reads_csv_dicts(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "features.csv"
            write_csv(
                path,
                ["label", "split", "fusion_motion_mean"],
                [["empty", "train", "0.10"], ["hand_wave", "train", "0.40"]],
            )

            rows = load_feature_rows(path)

            self.assertEqual(len(rows), 2)
            self.assertEqual(rows[1]["label"], "hand_wave")

    def test_cli_writes_json_summary_with_mode_accuracy_and_feature_count(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            feature_csv = root / "features.csv"
            summary_json = root / "summary.json"
            write_csv(
                feature_csv,
                ["label", "split", "fusion_motion_mean", "fusion_impact_max"],
                [
                    ["empty", "train", "0.10", "0.20"],
                    ["empty", "train", "0.11", "0.21"],
                    ["hand_wave", "train", "0.35", "0.80"],
                    ["hand_wave", "train", "0.37", "0.82"],
                ],
            )

            result = main([str(feature_csv), str(summary_json)])

            self.assertEqual(result, 0)
            summary = json.loads(summary_json.read_text(encoding="utf-8"))
            self.assertEqual(summary["evaluation_mode"], "training_only")
            self.assertIn("accuracy", summary)
            self.assertGreater(summary["feature_count"], 0)
            self.assertEqual(summary["labels"], ["empty", "hand_wave"])


if __name__ == "__main__":
    unittest.main()
