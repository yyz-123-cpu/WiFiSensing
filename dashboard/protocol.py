"""Normalize sensing records into the browser-facing dashboard contract."""

from tools import capture_serial


SCHEMA_VERSION = 1
SUPPORTED_SOURCES = frozenset({"serial", "replay"})
_KINDS = {
    "HEALTH": "health",
    "CALIBRATION": "calibration",
    "FUSION": "fusion",
    "EVENT": "event",
}
_ENVELOPE_FIELDS = frozenset({"type", "device_ms", "host_timestamp"})


def _validate_source(source):
    if source not in SUPPORTED_SOURCES:
        raise ValueError(f"unsupported dashboard source: {source!r}")


def envelope(record: dict, *, source: str, received_at_ms: int) -> dict:
    """Wrap a supported parsed record in the versioned browser envelope."""
    _validate_source(source)
    if not isinstance(record, dict) or record.get("type") not in _KINDS:
        raise ValueError("unsupported dashboard record")

    return {
        "schema": SCHEMA_VERSION,
        "kind": _KINDS[record["type"]],
        "source": source,
        "received_at_ms": received_at_ms,
        "device_ms": record.get("device_ms"),
        "data": {
            key: value for key, value in record.items() if key not in _ENVELOPE_FIELDS
        },
    }


def normalize_line(line: str, *, source: str, received_at_ms: int) -> dict | None:
    """Normalize a serial line accepted by the existing capture parser."""
    _validate_source(source)
    record = capture_serial.parse_line(line)
    if record is None or record.get("type") not in _KINDS:
        return None
    return envelope(record, source=source, received_at_ms=received_at_ms)


def normalize_jsonl_record(
    record: dict, *, source: str, received_at_ms: int
) -> dict | None:
    """Normalize a supported record loaded from an existing JSONL capture."""
    _validate_source(source)
    if not isinstance(record, dict) or record.get("type") not in _KINDS:
        return None
    return envelope(record, source=source, received_at_ms=received_at_ms)
