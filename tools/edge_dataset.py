#!/usr/bin/env python3
"""Build labeled feature windows for the future ESP32-S3 edge classifier."""

from __future__ import annotations

import argparse
import csv
import json
import math
from dataclasses import dataclass
from pathlib import Path


ALLOWED_LABELS = frozenset(
    {
        "empty",
        "hand_wave",
        "object_topple",
        "object_upright_static",
        "occupied_still_proxy",
    }
)
ALLOWED_SPLITS = frozenset({"train", "val", "test"})
DEFAULT_WINDOW_MS = 4_000
DEFAULT_STRIDE_MS = 1_000
DEFAULT_MIN_SAMPLES = 12

_METADATA_FIELDS = [
    "label",
    "split",
    "capture",
    "window_start_device_ms",
    "window_end_device_ms",
    "sample_count",
    "window_duration_ms",
]
_SIGNALS = [
    ("fusion_motion", "motion"),
    ("fusion_presence", "presence"),
    ("fusion_impact", "impact"),
    ("node1_motion", "node1_motion"),
    ("node1_presence", "node1_presence"),
    ("node1_impact", "node1_impact"),
    ("node1_weight", "node1_weight"),
    ("node2_motion", "node2_motion"),
    ("node2_presence", "node2_presence"),
    ("node2_impact", "node2_impact"),
    ("node2_weight", "node2_weight"),
    ("node3_motion", "node3_motion"),
    ("node3_presence", "node3_presence"),
    ("node3_impact", "node3_impact"),
    ("node3_weight", "node3_weight"),
]
_STATS = ["mean", "max", "min", "std", "range", "delta"]
_EXTRA_FIELDS = [
    "active_ratio",
    "stale_ratio",
    "offline_ratio",
    "degraded_ratio",
    "impact_consensus_ratio",
    "node_presence_spread_mean",
    "node_presence_spread_max",
    "node_weight_mean",
    "node_weight_min",
]
FIELDNAMES = (
    _METADATA_FIELDS
    + [f"{signal}_{stat}" for signal, _field in _SIGNALS for stat in _STATS]
    + _EXTRA_FIELDS
)


class FeatureBuildError(ValueError):
    """Raised when a valid label cannot produce model features."""


@dataclass(frozen=True)
class LabelSegment:
    capture: Path
    label: str
    start_device_ms: int
    end_device_ms: int
    split: str = "train"
    notes: str = ""


def _is_int(value) -> bool:
    return type(value) is int


def _line_error(line_number: int, message: str) -> ValueError:
    return ValueError(f"line {line_number}: {message}")


def read_label_segments(path, *, capture_root=None) -> list[LabelSegment]:
    """Read and validate JSONL label ranges."""

    label_path = Path(path)
    root = Path(capture_root) if capture_root is not None else label_path.parent
    segments: list[LabelSegment] = []

    with label_path.open(encoding="utf-8") as handle:
        for line_number, line in enumerate(handle, start=1):
            if not line.strip():
                continue
            try:
                record = json.loads(line)
            except json.JSONDecodeError as error:
                raise _line_error(line_number, f"invalid JSON: {error.msg}") from error
            if not isinstance(record, dict):
                raise _line_error(line_number, "label record must be an object")

            required = {"capture", "label", "start_device_ms", "end_device_ms"}
            missing = sorted(required - record.keys())
            if missing:
                raise _line_error(line_number, f"missing fields: {', '.join(missing)}")

            capture_ref = record["capture"]
            label = record["label"]
            split = record.get("split", "train")
            start = record["start_device_ms"]
            end = record["end_device_ms"]
            notes = record.get("notes", "")

            if not isinstance(capture_ref, str) or not capture_ref:
                raise _line_error(line_number, "capture must be a non-empty string")
            if label not in ALLOWED_LABELS:
                raise _line_error(line_number, f"unknown label: {label!r}")
            if split not in ALLOWED_SPLITS:
                raise _line_error(line_number, f"unknown split: {split!r}")
            if not _is_int(start) or not _is_int(end) or end <= start:
                raise _line_error(line_number, "device time range must be increasing integers")
            if not isinstance(notes, str):
                raise _line_error(line_number, "notes must be a string when present")

            capture_path = Path(capture_ref)
            if not capture_path.is_absolute():
                capture_path = root / capture_path
            capture_path = capture_path.resolve()
            if not capture_path.exists():
                raise _line_error(line_number, f"capture does not exist: {capture_ref}")

            segments.append(
                LabelSegment(
                    capture=capture_path,
                    label=label,
                    start_device_ms=start,
                    end_device_ms=end,
                    split=split,
                    notes=notes,
                )
            )

    return segments


def _numeric(data: dict, field: str) -> float | None:
    value = data.get(field)
    if isinstance(value, (int, float)) and math.isfinite(value):
        return float(value)
    return None


def _fusion_record(record: dict) -> dict | None:
    if record.get("kind") == "fusion":
        data = record.get("data")
        device_ms = record.get("device_ms")
    elif record.get("type") == "FUSION":
        data = record
        device_ms = record.get("device_ms")
    else:
        return None

    if not isinstance(data, dict) or not _is_int(device_ms):
        return None
    return {"device_ms": device_ms, "data": data}


def _load_fusion_records(path: Path) -> list[dict]:
    records = []
    with path.open(encoding="utf-8") as handle:
        for line in handle:
            if not line.strip():
                continue
            try:
                parsed = json.loads(line)
            except json.JSONDecodeError:
                continue
            if not isinstance(parsed, dict):
                continue
            fusion = _fusion_record(parsed)
            if fusion is not None:
                records.append(fusion)
    records.sort(key=lambda record: record["device_ms"])
    return records


def _mean(values: list[float]) -> float:
    return sum(values) / len(values) if values else 0.0


def _stats(values: list[float]) -> dict[str, float]:
    if not values:
        return {stat: None for stat in _STATS}
    mean = _mean(values)
    variance = sum((value - mean) ** 2 for value in values) / len(values)
    return {
        "mean": mean,
        "max": max(values),
        "min": min(values),
        "std": math.sqrt(variance),
        "range": max(values) - min(values),
        "delta": values[-1] - values[0],
    }


def _ratio(samples: list[dict], predicate) -> float:
    if not samples:
        return 0.0
    return sum(1 for sample in samples if predicate(sample["data"])) / len(samples)


def _presence_spreads(samples: list[dict]) -> list[float]:
    spreads = []
    for sample in samples:
        values = [
            _numeric(sample["data"], "node1_presence"),
            _numeric(sample["data"], "node2_presence"),
            _numeric(sample["data"], "node3_presence"),
        ]
        numeric = [value for value in values if value is not None]
        if numeric:
            spreads.append(max(numeric) - min(numeric))
    return spreads


def _node_weights(samples: list[dict]) -> list[float]:
    weights = []
    for sample in samples:
        for field in ("node1_weight", "node2_weight", "node3_weight"):
            value = _numeric(sample["data"], field)
            if value is not None:
                weights.append(value)
    return weights


def _feature_row(
    segment: LabelSegment, samples: list[dict], *, window_start: int, window_end: int
) -> dict:
    row = {
        "label": segment.label,
        "split": segment.split,
        "capture": str(segment.capture),
        "window_start_device_ms": window_start,
        "window_end_device_ms": window_end,
        "sample_count": len(samples),
        "window_duration_ms": window_end - window_start,
    }

    for signal, field in _SIGNALS:
        values = [
            value
            for sample in samples
            if (value := _numeric(sample["data"], field)) is not None
        ]
        for stat, value in _stats(values).items():
            row[f"{signal}_{stat}"] = value

    spreads = _presence_spreads(samples)
    weights = _node_weights(samples)
    row.update(
        {
            "active_ratio": _ratio(samples, lambda data: data.get("active") == 3),
            "stale_ratio": _ratio(samples, lambda data: data.get("stale", 0) > 0),
            "offline_ratio": _ratio(samples, lambda data: data.get("offline", 0) > 0),
            "degraded_ratio": _ratio(samples, lambda data: data.get("degraded", 0) > 0),
            "impact_consensus_ratio": _ratio(
                samples, lambda data: data.get("impact_nodes", 0) >= 2
            ),
            "node_presence_spread_mean": _mean(spreads) if spreads else None,
            "node_presence_spread_max": max(spreads) if spreads else None,
            "node_weight_mean": _mean(weights) if weights else None,
            "node_weight_min": min(weights) if weights else None,
        }
    )
    return row


def build_feature_rows(
    segments: list[LabelSegment],
    *,
    window_ms: int = DEFAULT_WINDOW_MS,
    stride_ms: int = DEFAULT_STRIDE_MS,
    min_samples: int = DEFAULT_MIN_SAMPLES,
) -> list[dict]:
    """Convert validated labels into fixed-window feature rows."""

    if window_ms <= 0 or stride_ms <= 0 or min_samples <= 0:
        raise ValueError("window_ms, stride_ms, and min_samples must be positive")

    rows = []
    cache: dict[Path, list[dict]] = {}
    for segment in segments:
        records = cache.setdefault(segment.capture, _load_fusion_records(segment.capture))
        if segment.end_device_ms - segment.start_device_ms < window_ms:
            raise FeatureBuildError(
                f"{segment.capture}: label {segment.label!r} is shorter than one window"
            )

        produced = 0
        last_start = segment.end_device_ms - window_ms
        for window_start in range(segment.start_device_ms, last_start + 1, stride_ms):
            window_end = window_start + window_ms
            samples = [
                record
                for record in records
                if window_start <= record["device_ms"] < window_end
            ]
            if len(samples) < min_samples:
                continue
            rows.append(
                _feature_row(
                    segment,
                    samples,
                    window_start=window_start,
                    window_end=window_end,
                )
            )
            produced += 1
        if produced == 0:
            raise FeatureBuildError(
                f"{segment.capture}: label {segment.label!r} has not enough fusion samples"
            )
    return rows


def write_feature_csv(path, rows: list[dict]) -> None:
    output = Path(path)
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=FIELDNAMES, extrasaction="ignore")
        writer.writeheader()
        for row in rows:
            writer.writerow({field: row.get(field, "") for field in FIELDNAMES})


def _parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Build feature-window CSV data from labeled Wi-Fi sensing captures."
    )
    parser.add_argument("labels", type=Path, help="JSONL label file.")
    parser.add_argument("output", type=Path, help="CSV output path.")
    parser.add_argument(
        "--capture-root",
        type=Path,
        default=None,
        help="Base directory for relative capture paths; defaults to label file directory.",
    )
    parser.add_argument("--window-ms", type=int, default=DEFAULT_WINDOW_MS)
    parser.add_argument("--stride-ms", type=int, default=DEFAULT_STRIDE_MS)
    parser.add_argument("--min-samples", type=int, default=DEFAULT_MIN_SAMPLES)
    return parser


def main(argv=None) -> int:
    parser = _parser()
    args = parser.parse_args(argv)
    try:
        segments = read_label_segments(args.labels, capture_root=args.capture_root)
        rows = build_feature_rows(
            segments,
            window_ms=args.window_ms,
            stride_ms=args.stride_ms,
            min_samples=args.min_samples,
        )
        write_feature_csv(args.output, rows)
    except (FeatureBuildError, OSError, ValueError) as error:
        parser.error(str(error))
    print(f"labels={len(segments)} windows={len(rows)} output={args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
