#!/usr/bin/env python3

import argparse
import json
import math
import re
import sys
import time
from contextlib import nullcontext
from datetime import datetime, timezone
from pathlib import Path


BAUD_RATE = 921600
EVENT_TYPES = ("HEALTH", "FEATURE", "CALIBRATION", "FUSION", "EVENT")
SUMMARY_INTERVAL_SECONDS = 1.0

_REQUIRED_FIELDS = {
    "FEATURE": {"node", "motion", "presence", "impact", "baseline"},
    "CALIBRATION": {"node", "status", "frames", "csi_pps", "overflows"},
    "FUSION": {
        "motion",
        "presence",
        "impact",
        "active",
        "stale",
        "offline",
        "impact_nodes",
        "degraded",
        "state",
    },
    "EVENT": {"schema", "event", "device_ms"},
}
_NUMERIC_FIELDS = {
    "node",
    "tx_pps",
    "send_failures",
    "csi_pps",
    "loss",
    "quality",
    "overflows",
    "frames",
    "healthy",
    "dead",
    "saturated",
    "noisy",
    "motion",
    "presence",
    "impact",
    "baseline",
    "active",
    "stale",
    "offline",
    "impact_nodes",
    "degraded",
    "ingress_overflows",
    "decode_errors",
    "rejected_features",
    "schema",
    "episode_id",
    "device_ms",
    "duration_ms",
    "motion_peak",
    "impact_peak",
    "peak_delta_ms",
    "motion_duration_ms",
    "node_ratio_median",
    "impact_nodes_peak",
    "node1_motion_peak",
    "node1_impact_peak",
    "node2_motion_peak",
    "node2_impact_peak",
    "node3_motion_peak",
    "node3_impact_peak",
    "baseline_presence",
    "baseline_samples",
    "post_presence_avg",
    "presence_delta",
    "low_motion_ratio",
    "healthy_ratio",
    "outcome_episode_id",
    "local_id",
    "local_node",
    "persistent_ratio",
    "impact_context",
    "scene_occupied_before",
    "node1_motion",
    "node1_presence",
    "node1_impact",
    "node1_weight",
    "node2_motion",
    "node2_presence",
    "node2_impact",
    "node2_weight",
    "node3_motion",
    "node3_presence",
    "node3_impact",
    "node3_weight",
}
_STRING_FIELDS = {
    "role",
    "status",
    "state",
    "event",
    "trigger",
    "close_reason",
    "verdict",
    "reason",
    "outcome",
    "outcome_state",
    "outcome_verdict",
    "outcome_reason",
    "semantic",
    "local_state",
    "local_verdict",
    "local_reason",
}
_FUSION_STATES = {
    "NORMAL",
    "IMPACT_CANDIDATE",
    "POST_IMPACT_VERIFY",
    "FALL_SUSPECTED",
}
_EVENT_NAMES = {
    "EPISODE_START",
    "EPISODE_END",
    "OUTCOME_START",
    "OUTCOME_END",
    "LOCAL_CHANGE_START",
    "LOCAL_CHANGE_END",
}
_EPISODE_TRIGGERS = {"MOTION", "IMPACT_CONSENSUS", "MOTION_AND_IMPACT"}
_EPISODE_CLOSE_REASONS = {"QUIET", "MAX_DURATION"}
_EPISODE_VERDICTS = {"UNKNOWN", "SUSTAINED_MOTION", "IMPACT_LIKE"}
_EPISODE_REASONS = {
    "NO_IMPACT_CONSENSUS",
    "MOTION_PEAK_BEFORE_IMPACT",
    "IMPACT_PRECEDES_MOTION",
    "AMBIGUOUS_SHAPE",
}
_OUTCOME_VERDICTS = {
    "FALL_LIKE_OUTCOME",
    "RECOVERED_OR_UNCHANGED",
    "INSUFFICIENT_EVIDENCE",
}
_OUTCOME_REASONS = {
    "PERSISTENT_CHANGE_AND_STILLNESS",
    "NO_PERSISTENT_CHANGE",
    "POOR_NODE_HEALTH",
    "BASELINE_NOT_READY",
}
_OUTCOME_STATES = {"IDLE", "VERIFYING"}
_FUSION_OUTCOME_VERDICTS = _OUTCOME_VERDICTS | {"NONE"}
_FUSION_OUTCOME_REASONS = _OUTCOME_REASONS | {"NONE", "COLLECTING"}
_LOCAL_VERDICTS = {
    "LOCAL_PERSISTENT_CHANGE",
    "RECOVERED_OR_UNCHANGED",
    "INSUFFICIENT_EVIDENCE",
}
_LOCAL_REASONS = {
    "PERSISTENT_NODE_CHANGE_AND_STILLNESS",
    "NO_PERSISTENT_CHANGE",
    "POOR_NODE_HEALTH",
    "BASELINE_NOT_READY",
}
_LOCAL_STATES = {"IDLE", "VERIFYING", "CONFIRMED_HOLD", "RECOVERY_DEBOUNCE"}
_FUSION_LOCAL_VERDICTS = _LOCAL_VERDICTS | {"NONE"}
_FUSION_LOCAL_REASONS = _LOCAL_REASONS | {"NONE", "COLLECTING"}
_INTEGER_FIELDS = {
    "node",
    "tx_pps",
    "send_failures",
    "overflows",
    "frames",
    "active",
    "stale",
    "offline",
    "impact_nodes",
    "degraded",
    "ingress_overflows",
    "decode_errors",
    "rejected_features",
    "schema",
    "episode_id",
    "device_ms",
    "duration_ms",
    "motion_duration_ms",
    "impact_nodes_peak",
    "baseline_samples",
    "outcome_episode_id",
    "local_id",
    "local_node",
    "impact_context",
    "scene_occupied_before",
}
_OUTCOME_REASON_BY_VERDICT = {
    "FALL_LIKE_OUTCOME": {"PERSISTENT_CHANGE_AND_STILLNESS"},
    "RECOVERED_OR_UNCHANGED": {"NO_PERSISTENT_CHANGE"},
    "INSUFFICIENT_EVIDENCE": {"POOR_NODE_HEALTH", "BASELINE_NOT_READY"},
}
_LOCAL_REASON_BY_VERDICT = {
    "LOCAL_PERSISTENT_CHANGE": {"PERSISTENT_NODE_CHANGE_AND_STILLNESS"},
    "RECOVERED_OR_UNCHANGED": {"NO_PERSISTENT_CHANGE"},
    "INSUFFICIENT_EVIDENCE": {"POOR_NODE_HEALTH", "BASELINE_NOT_READY"},
}
_UINT32_FIELDS = {
    "schema",
    "episode_id",
    "device_ms",
    "duration_ms",
    "motion_duration_ms",
    "impact_nodes_peak",
    "baseline_samples",
    "outcome_episode_id",
    "local_id",
}
_UINT32_MAX = (1 << 32) - 1
_OUTCOME_BASELINE_MIN_SAMPLES = 20
_INTEGER_PATTERN = re.compile(r"[+-]?\d+")
_FLOAT_PATTERN = re.compile(
    r"[+-]?(?:(?:\d+\.\d*|\.\d+)(?:[eE][+-]?\d+)?|\d+[eE][+-]?\d+)"
)


def _convert_value(value):
    try:
        if _INTEGER_PATTERN.fullmatch(value):
            return int(value)
        if _FLOAT_PATTERN.fullmatch(value):
            converted = float(value)
            return converted if math.isfinite(converted) else None
    except (ValueError, OverflowError):
        return None
    return value


def _is_number(value):
    return isinstance(value, (int, float))


def _is_ratio(value):
    return _is_number(value) and 0.0 <= value <= 1.0


def _valid_outcome_pair(verdict, reason):
    return reason in _OUTCOME_REASON_BY_VERDICT.get(verdict, ())


def _valid_local_pair(verdict, reason):
    return reason in _LOCAL_REASON_BY_VERDICT.get(verdict, ())


def _valid_node(node):
    return isinstance(node, int) and 1 <= node <= 3


def parse_line(line):
    parts = line.strip().split(",")
    if len(parts) < 2 or parts[0] not in EVENT_TYPES:
        return None

    event = {"type": parts[0]}
    for field in parts[1:]:
        if field.count("=") != 1:
            return None

        key, value = (part.strip() for part in field.split("=", 1))
        if not key or not value or key in event:
            return None
        converted = _convert_value(value)
        if converted is None:
            return None
        event[key] = converted

    required = _REQUIRED_FIELDS.get(event["type"])
    if event["type"] == "HEALTH":
        role = event.get("role")
        if role == "coordinator":
            required = {"role", "tx_pps", "send_failures"}
        elif role == "receiver":
            required = {"role", "node", "csi_pps", "loss", "quality", "overflows"}
        else:
            return None
    if not required.issubset(event):
        return None
    if any(not isinstance(event.get(field), (int, float)) for field in required & _NUMERIC_FIELDS):
        return None
    if any(not isinstance(event.get(field), str) for field in required & _STRING_FIELDS):
        return None
    if any(not isinstance(event.get(field), int) for field in event.keys() & _INTEGER_FIELDS):
        return None
    if any(
        not 0 <= event[field] <= _UINT32_MAX
        for field in event.keys() & _UINT32_FIELDS
    ):
        return None
    if event["type"] == "FUSION":
        if event["state"] not in _FUSION_STATES or event["degraded"] not in (0, 1):
            return None
        node_telemetry_fields = {
            f"node{node}_{metric}"
            for node in range(1, 4)
            for metric in ("motion", "presence", "impact", "weight")
        }
        if node_telemetry_fields & event.keys():
            if not node_telemetry_fields.issubset(event):
                return None
            if any(not _is_ratio(event[field]) for field in node_telemetry_fields):
                return None
        outcome_fields = {
            "outcome_episode_id",
            "outcome_state",
            "outcome_verdict",
            "outcome_reason",
        }
        if outcome_fields & event.keys():
            if not outcome_fields.issubset(event):
                return None
            if (
                event["outcome_episode_id"] < 0
                or event["outcome_state"] not in _OUTCOME_STATES
                or event["outcome_verdict"] not in _FUSION_OUTCOME_VERDICTS
                or event["outcome_reason"] not in _FUSION_OUTCOME_REASONS
            ):
                return None
            if event["outcome_state"] == "VERIFYING":
                if (
                    event["outcome_episode_id"] == 0
                    or event["outcome_verdict"] != "NONE"
                    or event["outcome_reason"] != "COLLECTING"
                ):
                    return None
            elif event["outcome_episode_id"] == 0:
                if (
                    event["outcome_verdict"] != "NONE"
                    or event["outcome_reason"] != "NONE"
                ):
                    return None
            elif not _valid_outcome_pair(
                event["outcome_verdict"], event["outcome_reason"]
            ):
                return None
        local_fields = {
            "local_id",
            "local_state",
            "local_node",
            "local_verdict",
            "local_reason",
        }
        if local_fields & event.keys():
            if not local_fields.issubset(event):
                return None
            if (
                event["local_id"] < 0
                or event["local_node"] < 0
                or event["local_state"] not in _LOCAL_STATES
                or event["local_verdict"] not in _FUSION_LOCAL_VERDICTS
                or event["local_reason"] not in _FUSION_LOCAL_REASONS
            ):
                return None
            if event["local_state"] == "VERIFYING":
                if (
                    event["local_id"] == 0
                    or not _valid_node(event["local_node"])
                    or event["local_verdict"] != "NONE"
                    or event["local_reason"] != "COLLECTING"
                ):
                    return None
            elif event["local_state"] in {"CONFIRMED_HOLD", "RECOVERY_DEBOUNCE"}:
                if (
                    event["local_id"] == 0
                    or not _valid_node(event["local_node"])
                    or event["local_verdict"] != "NONE"
                    or event["local_reason"] != "NONE"
                ):
                    return None
            elif event["local_id"] == 0:
                if (
                    event["local_node"] != 0
                    or event["local_verdict"] != "NONE"
                    or event["local_reason"] != "NONE"
                ):
                    return None
            elif (
                not _valid_node(event["local_node"])
                or not _valid_local_pair(event["local_verdict"], event["local_reason"])
            ):
                return None
    if event["type"] == "EVENT":
        if event["schema"] != 1 or event["event"] not in _EVENT_NAMES:
            return None
        if event["device_ms"] < 0:
            return None
        if event["event"].startswith("LOCAL_CHANGE_"):
            if (
                "local_id" not in event
                or "node" not in event
                or event["local_id"] <= 0
                or not _valid_node(event["node"])
            ):
                return None
        elif "episode_id" not in event or event["episode_id"] <= 0:
            return None
        if event["event"] == "EPISODE_START":
            if event.get("trigger") not in _EPISODE_TRIGGERS:
                return None
        elif event["event"] == "EPISODE_END":
            end_required = {
                "close_reason",
                "verdict",
                "reason",
                "duration_ms",
                "motion_peak",
                "impact_peak",
                "peak_delta_ms",
                "motion_duration_ms",
                "node_ratio_median",
                "impact_nodes_peak",
                "node1_motion_peak",
                "node1_impact_peak",
                "node2_motion_peak",
                "node2_impact_peak",
                "node3_motion_peak",
                "node3_impact_peak",
            }
            if not end_required.issubset(event):
                return None
            if (
                event["close_reason"] not in _EPISODE_CLOSE_REASONS
                or event["verdict"] not in _EPISODE_VERDICTS
                or event["reason"] not in _EPISODE_REASONS
            ):
                return None
            if any(
                not isinstance(event.get(field), (int, float))
                for field in end_required & _NUMERIC_FIELDS
            ):
                return None
            if any(
                not isinstance(event.get(field), str)
                for field in end_required & _STRING_FIELDS
            ):
                return None
        elif event["event"] in {"OUTCOME_START", "LOCAL_CHANGE_START"}:
            start_required = {"baseline_presence", "baseline_samples"}
            if not start_required.issubset(event) or any(
                not isinstance(event.get(field), (int, float))
                for field in start_required
            ):
                return None
            if (
                not _is_ratio(event["baseline_presence"])
                or event["baseline_samples"] < 0
            ):
                return None
        elif event["event"] == "OUTCOME_END":
            outcome_required = {
                "outcome",
                "reason",
                "duration_ms",
                "baseline_presence",
                "baseline_samples",
                "post_presence_avg",
                "presence_delta",
                "low_motion_ratio",
                "healthy_ratio",
            }
            if not outcome_required.issubset(event):
                return None
            if (
                event["outcome"] not in _OUTCOME_VERDICTS
                or event["reason"] not in _OUTCOME_REASONS
            ):
                return None
            if any(
                not isinstance(event.get(field), (int, float))
                for field in outcome_required & _NUMERIC_FIELDS
            ):
                return None
            if any(
                not isinstance(event.get(field), str)
                for field in outcome_required & _STRING_FIELDS
            ):
                return None
            if (
                not _valid_outcome_pair(event["outcome"], event["reason"])
                or event["duration_ms"] < 0
                or event["baseline_samples"] < 0
                or not _is_ratio(event["baseline_presence"])
                or not _is_ratio(event["post_presence_avg"])
                or not -1.0 <= event["presence_delta"] <= 1.0
                or abs(
                    event["post_presence_avg"]
                    - event["baseline_presence"]
                    - event["presence_delta"]
                )
                > 0.02
                or not _is_ratio(event["low_motion_ratio"])
                or not _is_ratio(event["healthy_ratio"])
                or (
                    event["reason"] == "BASELINE_NOT_READY"
                    and event["baseline_samples"] >= _OUTCOME_BASELINE_MIN_SAMPLES
                )
                or (
                    event["reason"] != "BASELINE_NOT_READY"
                    and event["baseline_samples"] < _OUTCOME_BASELINE_MIN_SAMPLES
                )
            ):
                return None
        else:
            local_required = {
                "outcome",
                "reason",
                "duration_ms",
                "baseline_presence",
                "baseline_samples",
                "post_presence_avg",
                "presence_delta",
                "persistent_ratio",
                "low_motion_ratio",
                "healthy_ratio",
            }
            if not local_required.issubset(event):
                return None
            if (
                event["outcome"] not in _LOCAL_VERDICTS
                or event["reason"] not in _LOCAL_REASONS
            ):
                return None
            if any(
                not isinstance(event.get(field), (int, float))
                for field in local_required & _NUMERIC_FIELDS
            ):
                return None
            if any(
                not isinstance(event.get(field), str)
                for field in local_required & _STRING_FIELDS
            ):
                return None
            if (
                not _valid_local_pair(event["outcome"], event["reason"])
                or event["duration_ms"] < 0
                or event["baseline_samples"] < 0
                or not _is_ratio(event["baseline_presence"])
                or not _is_ratio(event["post_presence_avg"])
                or not -1.0 <= event["presence_delta"] <= 1.0
                or abs(
                    event["post_presence_avg"]
                    - event["baseline_presence"]
                    - event["presence_delta"]
                )
                > 0.02
                or not _is_ratio(event["persistent_ratio"])
                or not _is_ratio(event["low_motion_ratio"])
                or not _is_ratio(event["healthy_ratio"])
            ):
                return None

    return event


def utc_timestamp(instant=None):
    if instant is None:
        instant = datetime.now(timezone.utc)
    elif instant.tzinfo is None:
        instant = instant.replace(tzinfo=timezone.utc)

    return (
        instant.astimezone(timezone.utc)
        .isoformat(timespec="milliseconds")
        .replace("+00:00", "Z")
    )


def write_jsonl(output, event, host_timestamp):
    record = dict(event)
    record["host_timestamp"] = host_timestamp
    output.write(json.dumps(record, separators=(",", ":")) + "\n")
    output.flush()


def format_summary(counts):
    return " ".join(f"{event_type}={counts.get(event_type, 0)}" for event_type in EVENT_TYPES)


def validate_output_paths(output_path, raw_output_path=None):
    output = Path(output_path)
    raw_output = Path(raw_output_path) if raw_output_path is not None else None

    if raw_output is not None and output.resolve() == raw_output.resolve():
        raise ValueError("JSONL and raw output paths must be different")
    for path in (output, raw_output):
        if path is not None and path.exists():
            raise FileExistsError(path)
    return output, raw_output


def open_serial_port(serial_module, port):
    serial_port = serial_module.Serial(port=None, baudrate=BAUD_RATE, timeout=1)
    serial_port.dtr = False
    serial_port.rts = False
    serial_port.port = port
    serial_port.open()
    return serial_port


def capture(
    serial_port,
    output,
    *,
    raw_output=None,
    duration=None,
    monotonic=time.monotonic,
    timestamp=utc_timestamp,
    report=print,
):
    counts = {event_type: 0 for event_type in EVENT_TYPES}
    started = monotonic()
    next_summary = started + SUMMARY_INTERVAL_SECONDS
    pending_line = ""

    while True:
        raw_line = serial_port.readline()
        if raw_line:
            raw_bytes = raw_line if isinstance(raw_line, bytes) else raw_line.encode("utf-8")
            chunk = (
                raw_line.decode("utf-8", errors="replace")
                if isinstance(raw_line, bytes)
                else raw_line
            )
            if raw_output is not None:
                raw_output.write(raw_bytes)
                raw_output.flush()
            pending_line += chunk
            while "\n" in pending_line:
                line, pending_line = pending_line.split("\n", 1)
                event = parse_line(line)
                if event is not None:
                    write_jsonl(output, event, timestamp())
                    counts[event["type"]] += 1

        now = monotonic()
        if now >= next_summary:
            report(format_summary(counts))
            counts = {event_type: 0 for event_type in EVENT_TYPES}
            while next_summary <= now:
                next_summary += SUMMARY_INTERVAL_SECONDS
        if duration is not None and now - started >= duration:
            return


def main(argv=None):
    parser = argparse.ArgumentParser(description="Capture structured Wi-Fi sensing serial logs.")
    parser.add_argument("--port", required=True, help="Serial port, for example COM5.")
    parser.add_argument("--output", required=True, help="JSONL output path.")
    parser.add_argument("--raw-output", help="Optional raw serial log path.")
    parser.add_argument("--duration", type=float, help="Stop after this many seconds.")
    args = parser.parse_args(argv)
    if args.duration is not None and (not math.isfinite(args.duration) or args.duration <= 0):
        parser.error("--duration must be positive")
    try:
        output_path, raw_output_path = validate_output_paths(args.output, args.raw_output)
    except (FileExistsError, ValueError) as error:
        parser.error(str(error))

    import serial

    try:
        with open_serial_port(serial, args.port) as serial_port:
            raw_context = (
                open(raw_output_path, "xb")
                if raw_output_path is not None
                else nullcontext(None)
            )
            with open(output_path, "x", encoding="utf-8") as output, raw_context as raw_output:
                capture(serial_port, output, raw_output=raw_output, duration=args.duration)
    except KeyboardInterrupt:
        return 0
    except (serial.SerialException, OSError) as error:
        print(f"serial error: {error}", file=sys.stderr)
        return 1

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
