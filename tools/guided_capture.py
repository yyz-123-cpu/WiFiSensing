#!/usr/bin/env python3
"""Guided capture helper for serial-backed dashboard recordings."""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

try:
    import winsound
except ImportError:  # pragma: no cover - non-Windows fallback
    winsound = None


def _read_snapshot(url: str) -> dict | None:
    try:
        with urllib.request.urlopen(url, timeout=2.0) as response:
            return json.loads(response.read().decode("utf-8"))
    except (OSError, urllib.error.URLError, json.JSONDecodeError):
        return None


def _latest_device_ms_from_capture(path: Path) -> int | None:
    if not path.exists():
        return None
    latest = None
    try:
        with path.open(encoding="utf-8") as handle:
            for line in handle:
                if not line.strip():
                    continue
                try:
                    record = json.loads(line)
                except json.JSONDecodeError:
                    continue
                device_ms = record.get("device_ms")
                if isinstance(device_ms, int):
                    latest = device_ms
    except OSError:
        return None
    return latest


def _fusion_ready(snapshot: dict, presence_max: float, motion_max: float, impact_max: float) -> tuple[bool, str]:
    source = snapshot.get("source") or {}
    fusion = snapshot.get("fusion") or {}
    if source.get("stale"):
        return False, "source stale"
    checks = [
        (fusion.get("state") == "NORMAL", f"state={fusion.get('state')!r}"),
        (fusion.get("episode") == "IDLE", f"episode={fusion.get('episode')!r}"),
        (fusion.get("active") == 3, f"active={fusion.get('active')!r}"),
        (fusion.get("stale") == 0, f"fusion.stale={fusion.get('stale')!r}"),
        (fusion.get("offline") == 0, f"offline={fusion.get('offline')!r}"),
        (fusion.get("outcome_state") == "IDLE", f"outcome_state={fusion.get('outcome_state')!r}"),
        (fusion.get("local_state") == "IDLE", f"local_state={fusion.get('local_state')!r}"),
        (float(fusion.get("presence", 1.0)) <= presence_max, f"presence={fusion.get('presence')!r}"),
        (float(fusion.get("motion", 1.0)) <= motion_max, f"motion={fusion.get('motion')!r}"),
        (float(fusion.get("impact", 1.0)) <= impact_max, f"impact={fusion.get('impact')!r}"),
    ]
    failed = [message for ok, message in checks if not ok]
    if failed:
        return False, "; ".join(failed)
    return True, "ready"


def _write_status(path: Path, payload: dict) -> None:
    path.write_text(json.dumps(payload, ensure_ascii=False, indent=2), encoding="utf-8")


def _beep() -> None:
    if winsound is None:
        return
    winsound.Beep(1046, 350)
    time.sleep(0.12)
    winsound.Beep(1318, 220)


def _parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Guided object-topple capture helper.")
    parser.add_argument("--port", required=True, help="Serial port, for example COM3.")
    parser.add_argument("--capture", type=Path, required=True, help="Structured JSONL output path.")
    parser.add_argument("--status", type=Path, required=True, help="Status JSON path for orchestration.")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--http-port", type=int, default=8765)
    parser.add_argument("--presence-max", type=float, default=0.35)
    parser.add_argument("--motion-max", type=float, default=0.10)
    parser.add_argument("--impact-max", type=float, default=0.30)
    parser.add_argument("--stable-seconds", type=float, default=3.0)
    parser.add_argument("--tail-seconds", type=float, default=13.0)
    parser.add_argument("--reset-timeout-seconds", type=float, default=45.0)
    parser.add_argument("--ready-timeout-seconds", type=float, default=90.0)
    parser.add_argument(
        "--skip-reset",
        action="store_true",
        help="Arm immediately and wait only for a stable baseline before cueing.",
    )
    return parser


def main(argv: list[str] | None = None) -> int:
    args = _parser().parse_args(argv)
    args.capture.parent.mkdir(parents=True, exist_ok=True)
    args.status.parent.mkdir(parents=True, exist_ok=True)
    log_path = args.capture.with_suffix(args.capture.suffix + ".server.log")
    snapshot_url = f"http://{args.host}:{args.http_port}/api/snapshot"
    command = [
        sys.executable,
        "-m",
        "dashboard.server",
        "--port",
        args.port,
        "--record",
        str(args.capture),
        "--host",
        args.host,
        "--port-http",
        str(args.http_port),
    ]

    with log_path.open("w", encoding="utf-8") as log_handle:
        server = subprocess.Popen(
            command,
            cwd=str(Path.cwd()),
            stdout=log_handle,
            stderr=subprocess.STDOUT,
        )
        stage = "booting"
        last_reason = "booting"
        last_snapshot = None
        stable_since = None
        reset_seen = bool(args.skip_reset)
        reset_baseline = None
        start = time.time()

        try:
            while time.time() - start < args.ready_timeout_seconds:
                if server.poll() is not None:
                    stage = "server_exited"
                    last_reason = f"server exited with code {server.returncode}"
                    break

                snapshot = _read_snapshot(snapshot_url)
                if snapshot is None:
                    _write_status(
                        args.status,
                        {
                            "stage": stage,
                            "reason": last_reason,
                            "capture": str(args.capture),
                            "log": str(log_path),
                            "server_pid": server.pid,
                        },
                    )
                    time.sleep(0.25)
                    continue

                last_snapshot = snapshot
                fusion = snapshot.get("fusion") or {}
                latest_device_ms = _latest_device_ms_from_capture(args.capture)

                if stage == "booting":
                    if args.skip_reset:
                        stage = "waiting_ready"
                        last_reason = "armed without reset; waiting for stable baseline"
                    else:
                        stage = "waiting_reset"
                        last_reason = "waiting for COM3 reset"
                    reset_baseline = latest_device_ms

                if stage == "waiting_reset":
                    if isinstance(latest_device_ms, int) and (
                        latest_device_ms < 2000
                        or (
                            isinstance(reset_baseline, int)
                            and latest_device_ms + 2000 < reset_baseline
                        )
                    ):
                        stage = "waiting_ready"
                        reset_seen = True
                        stable_since = None
                        last_reason = f"reset detected at device_ms={latest_device_ms}"
                    elif time.time() - start > args.reset_timeout_seconds:
                        last_reason = "reset timeout"
                        break

                elif stage == "waiting_ready":
                    ok, reason = _fusion_ready(
                        snapshot,
                        args.presence_max,
                        args.motion_max,
                        args.impact_max,
                    )
                    last_reason = reason
                    if ok:
                        if stable_since is None:
                            stable_since = time.time()
                        elif time.time() - stable_since >= args.stable_seconds:
                            stage = "cue_sent"
                            _beep()
                            last_reason = "cue sent"
                            _write_status(
                                args.status,
                                {
                                    "stage": stage,
                                    "reason": last_reason,
                                    "capture": str(args.capture),
                                    "log": str(log_path),
                                    "server_pid": server.pid,
                                    "cue_device_ms": latest_device_ms,
                                    "fusion": fusion,
                                },
                            )
                            time.sleep(args.tail_seconds)
                            stage = "completed"
                            last_reason = "capture completed"
                            break
                    else:
                        stable_since = None

                _write_status(
                    args.status,
                    {
                        "stage": stage,
                        "reason": last_reason,
                        "capture": str(args.capture),
                        "log": str(log_path),
                        "server_pid": server.pid,
                        "reset_seen": reset_seen,
                        "device_ms": latest_device_ms,
                        "fusion": fusion,
                    },
                )
                time.sleep(0.20)
        finally:
            if server.poll() is None:
                server.terminate()
                try:
                    server.wait(timeout=8)
                except subprocess.TimeoutExpired:
                    server.kill()
                    server.wait(timeout=5)

        payload = {
            "stage": stage,
            "reason": last_reason,
            "capture": str(args.capture),
            "log": str(log_path),
            "server_pid": server.pid,
            "server_returncode": server.returncode,
            "reset_seen": reset_seen,
        }
        if isinstance(last_snapshot, dict):
            payload["source"] = last_snapshot.get("source")
            payload["fusion"] = last_snapshot.get("fusion")
            payload["events"] = (last_snapshot.get("events") or [])[:8]
        _write_status(args.status, payload)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
