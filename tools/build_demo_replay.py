"""Build short dashboard replay clips from longer JSONL captures."""

from __future__ import annotations

import argparse
import json
from pathlib import Path


SUPPORTED_ENVELOPE_KINDS = frozenset({"health", "fusion", "event"})
SUPPORTED_RAW_TYPES = frozenset({"HEALTH", "FUSION", "EVENT"})


def _record_device_ms(record: dict) -> int | None:
    value = record.get("device_ms")
    return value if isinstance(value, int) else None


def _is_replayable(record: dict) -> bool:
    if record.get("schema") == 1:
        return record.get("kind") in SUPPORTED_ENVELOPE_KINDS
    return record.get("type") in SUPPORTED_RAW_TYPES


def _is_event(record: dict) -> bool:
    return record.get("kind") == "event" or record.get("type") == "EVENT"


def trim_capture(
    source: Path,
    output: Path,
    *,
    start_device_ms: int,
    end_device_ms: int,
) -> dict:
    """Copy replayable records whose device timestamp is inside an inclusive window."""
    if start_device_ms > end_device_ms:
        raise ValueError("start_device_ms must be <= end_device_ms")

    source = Path(source)
    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)

    kept = 0
    events = 0
    skipped = 0
    with source.open(encoding="utf-8") as input_file, output.open(
        "w", encoding="utf-8"
    ) as output_file:
        for line in input_file:
            try:
                record = json.loads(line)
            except json.JSONDecodeError:
                skipped += 1
                continue
            if not isinstance(record, dict) or not _is_replayable(record):
                skipped += 1
                continue
            device_ms = _record_device_ms(record)
            if device_ms is None or device_ms < start_device_ms or device_ms > end_device_ms:
                continue
            output_file.write(json.dumps(record, separators=(",", ":")) + "\n")
            kept += 1
            if _is_event(record):
                events += 1

    if kept == 0:
        try:
            output.unlink()
        except FileNotFoundError:
            pass
        raise ValueError("selected window did not contain replayable records")

    return {
        "source": str(source),
        "output": str(output),
        "start_device_ms": start_device_ms,
        "end_device_ms": end_device_ms,
        "records": kept,
        "events": events,
        "skipped": skipped,
    }


def _parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Trim a dashboard JSONL replay clip.")
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--start-device-ms", type=int, required=True)
    parser.add_argument("--end-device-ms", type=int, required=True)
    return parser


def main(argv=None) -> int:
    args = _parser().parse_args(argv)
    summary = trim_capture(
        args.source,
        args.output,
        start_device_ms=args.start_device_ms,
        end_device_ms=args.end_device_ms,
    )
    print(json.dumps(summary, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
