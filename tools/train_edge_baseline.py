#!/usr/bin/env python3
"""Train a lightweight offline baseline on Phase 3A feature CSV files."""

from __future__ import annotations

import argparse
import csv
import json
from pathlib import Path


METADATA_FIELDS = frozenset(
    {
        "label",
        "split",
        "capture",
        "window_start_device_ms",
        "window_end_device_ms",
        "sample_count",
        "window_duration_ms",
    }
)


def _parse_float(value) -> float | None:
    if isinstance(value, (int, float)):
        return float(value)
    if not isinstance(value, str):
        return None
    text = value.strip()
    if not text:
        return None
    try:
        return float(text)
    except ValueError:
        return None


def load_feature_rows(path) -> list[dict]:
    with Path(path).open(encoding="utf-8", newline="") as handle:
        return list(csv.DictReader(handle))


def numeric_feature_names(rows: list[dict]) -> list[str]:
    names = set()
    for row in rows:
        for key, value in row.items():
            if key in METADATA_FIELDS:
                continue
            if _parse_float(value) is not None:
                names.add(key)
    return sorted(names)


def _row_vector(row: dict, feature_names: list[str]) -> dict[str, float]:
    vector = {}
    for feature in feature_names:
        value = _parse_float(row.get(feature))
        if value is not None:
            vector[feature] = value
    return vector


def train_centroid_model(rows: list[dict], feature_names: list[str]) -> dict:
    if not rows:
        raise ValueError("cannot train without rows")
    labels = sorted({row.get("label", "") for row in rows if row.get("label")})
    if not labels:
        raise ValueError("training rows must include labels")

    centroids = {}
    for label in labels:
        sums = {feature: 0.0 for feature in feature_names}
        counts = {feature: 0 for feature in feature_names}
        for row in rows:
            if row.get("label") != label:
                continue
            vector = _row_vector(row, feature_names)
            for feature, value in vector.items():
                sums[feature] += value
                counts[feature] += 1
        centroid = {
            feature: sums[feature] / counts[feature]
            for feature in feature_names
            if counts[feature] > 0
        }
        if not centroid:
            raise ValueError(f"label {label!r} has no usable feature values")
        centroids[label] = centroid

    return {"labels": labels, "feature_names": list(feature_names), "centroids": centroids}


def predict_row(model: dict, row: dict) -> str:
    feature_names = model["feature_names"]
    vector = _row_vector(row, feature_names)
    if not vector:
        raise ValueError("row has no usable feature values")

    best_label = None
    best_distance = None
    for label in model["labels"]:
        centroid = model["centroids"][label]
        overlap = [feature for feature in feature_names if feature in vector and feature in centroid]
        if not overlap:
            continue
        distance = sum((vector[feature] - centroid[feature]) ** 2 for feature in overlap) / len(overlap)
        if best_distance is None or distance < best_distance:
            best_label = label
            best_distance = distance

    if best_label is None:
        raise ValueError("row has no usable feature overlap with trained centroids")
    return best_label


def evaluate_model(model: dict, rows: list[dict], feature_names: list[str]) -> dict:
    labels = list(model["labels"])
    confusion = {actual: {predicted: 0 for predicted in labels} for actual in labels}
    predictions = []
    correct = 0

    for index, row in enumerate(rows):
        actual = row.get("label")
        predicted = predict_row(model, row)
        confusion[actual][predicted] += 1
        correct += int(actual == predicted)
        predictions.append(
            {
                "row_index": index,
                "actual": actual,
                "predicted": predicted,
                "split": row.get("split", ""),
                "capture": row.get("capture", ""),
                "window_start_device_ms": row.get("window_start_device_ms", ""),
                "window_end_device_ms": row.get("window_end_device_ms", ""),
            }
        )

    accuracy = correct / len(rows) if rows else 0.0
    return {
        "labels": labels,
        "feature_names": list(feature_names),
        "feature_count": len(feature_names),
        "row_count": len(rows),
        "accuracy": accuracy,
        "confusion": confusion,
        "predictions": predictions,
    }


def _select_splits(rows: list[dict]) -> tuple[list[dict], list[dict], str]:
    train_rows = [row for row in rows if row.get("split", "train") == "train"]
    holdout_rows = [row for row in rows if row.get("split", "train") in {"val", "test"}]
    if holdout_rows:
        if not train_rows:
            raise ValueError("holdout evaluation requires at least one train row")
        return train_rows, holdout_rows, "holdout"
    if train_rows:
        return train_rows, train_rows, "training_only"
    raise ValueError("feature CSV must contain at least one train row")


def _build_summary(rows: list[dict]) -> dict:
    feature_names = numeric_feature_names(rows)
    if not feature_names:
        raise ValueError("feature CSV does not contain numeric feature columns")
    train_rows, eval_rows, evaluation_mode = _select_splits(rows)
    model = train_centroid_model(train_rows, feature_names)
    summary = evaluate_model(model, eval_rows, feature_names)
    summary["evaluation_mode"] = evaluation_mode
    summary["train_row_count"] = len(train_rows)
    summary["eval_row_count"] = len(eval_rows)
    return summary


def _parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Train a lightweight nearest-centroid baseline on edge feature CSV data."
    )
    parser.add_argument("input_csv", type=Path, help="Feature CSV generated by tools.edge_dataset.")
    parser.add_argument("output_json", type=Path, help="Summary JSON output path.")
    return parser


def main(argv=None) -> int:
    parser = _parser()
    args = parser.parse_args(argv)
    try:
        rows = load_feature_rows(args.input_csv)
        summary = _build_summary(rows)
        args.output_json.parent.mkdir(parents=True, exist_ok=True)
        args.output_json.write_text(
            json.dumps(summary, indent=2, sort_keys=True),
            encoding="utf-8",
        )
    except (OSError, ValueError) as error:
        parser.error(str(error))
    print(
        f"mode={summary['evaluation_mode']} rows={summary['eval_row_count']} "
        f"features={summary['feature_count']} output={args.output_json}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
