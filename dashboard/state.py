"""State reduction for the upper-computer Wi-Fi sensing dashboard."""

from __future__ import annotations

from collections import deque
from copy import deepcopy


SCENE = {
    "width_cm": 60,
    "height_cm": 50,
    "coordinator": {"port": "COM9", "x": 30, "y": 6},
    "nodes": {
        "1": {"port": "COM6", "x": 30, "y": 44},
        "2": {"port": "COM12", "x": 54, "y": 44},
        "3": {"port": "COM13", "x": 6, "y": 44},
    },
}

HISTORY_LIMIT = 1200
EVENT_LIMIT = 100
STALE_AFTER_MS = 3_000
ACTIVITY_MOTION_THRESHOLD = 0.20
HEALTH_QUALITY_MINIMUM = 0.50
SCENE_MEMORY_DELTA_EPSILON = 0.05

_AUDIENCE_VERDICTS = {
    "NONE": "环境稳定",
    "ACTIVITY": "检测到人员活动",
    "LOCAL_VERIFYING": "局部变化确认中",
    "LOCAL_PERSISTENT_CHANGE": "检测到物体倒伏",
    "FALL_LIKE_OUTCOME": "疑似跌倒事件",
}


def _fusion_status(fusion: dict, engineering_verdict: str) -> dict:
    if engineering_verdict == "FALL_LIKE_OUTCOME":
        return {"code": "FALL_LIKE_CONFIRMED", "label": "疑似跌倒事件"}
    if engineering_verdict == "LOCAL_PERSISTENT_CHANGE":
        return {"code": "OBJECT_TOPPLE_CONFIRMED", "label": "物体倒伏已确认"}
    if fusion.get("outcome_state") == "VERIFYING":
        return {"code": "OUTCOME_VERIFYING", "label": "后果确认中"}
    if fusion.get("local_state") == "VERIFYING":
        node = fusion.get("local_node")
        label = f"N{node} 局部变化确认中" if node else "局部变化确认中"
        return {"code": "LOCAL_VERIFYING", "label": label}
    if fusion.get("episode") == "ACTIVE":
        return {"code": "DISTURBANCE_ACTIVE", "label": "扰动观察中"}
    if fusion.get("state") == "FALL_SUSPECTED":
        return {"code": "IMPACT_DISTURBANCE", "label": "冲击扰动已记录"}
    if fusion.get("state"):
        return {"code": str(fusion["state"]), "label": str(fusion["state"])}
    return {"code": "STABLE", "label": "环境稳定"}


def _ratio_text(value) -> str:
    return f"{value:.2f}" if isinstance(value, (int, float)) else "--"


def _visible_engineering_verdict(fusion: dict, engineering_verdict: str) -> str:
    if fusion.get("local_state") in {"VERIFYING", "RECOVERY_DEBOUNCE"}:
        return "LOCAL_VERIFYING"
    if engineering_verdict == "NONE" and fusion.get("motion", 0.0) >= ACTIVITY_MOTION_THRESHOLD:
        return "ACTIVITY"
    return engineering_verdict


def _latest_event(events, *, name: str, outcome: str | None = None) -> dict:
    for event in events:
        if event.get("event") != name:
            continue
        if outcome is not None and event.get("outcome") != outcome:
            continue
        return event
    return {}


def _demo_phase(
    *,
    source_stale: bool,
    fusion: dict,
    visible_engineering: str,
    verdict_node: int | None,
    events,
) -> dict:
    if source_stale:
        return {
            "code": "UNAVAILABLE",
            "step": "unavailable",
            "headline": "感知数据不可用",
            "detail": "串口数据已经过期，请检查 COM9 和 dashboard 服务。",
        }

    if visible_engineering == "LOCAL_PERSISTENT_CHANGE":
        latest = _latest_event(
            events,
            name="LOCAL_CHANGE_END",
            outcome="LOCAL_PERSISTENT_CHANGE",
        )
        node = verdict_node or latest.get("node")
        node_label = f"N{node} " if node else ""
        return {
            "code": "OBJECT_TOPPLE_CONFIRMED",
            "step": "confirmed",
            "headline": f"{node_label}物体倒伏已确认",
            "detail": (
                "持续变化已通过 10 秒验证；"
                f"存在变化 {_ratio_text(latest.get('presence_delta'))}，"
                f"持续比例 {_ratio_text(latest.get('persistent_ratio'))}，"
                f"低运动比例 {_ratio_text(latest.get('low_motion_ratio'))}。"
            ),
        }

    if visible_engineering == "FALL_LIKE_OUTCOME":
        return {
            "code": "FALL_LIKE_CONFIRMED",
            "step": "confirmed",
            "headline": "疑似跌倒事件已确认",
            "detail": "事件结果验证已通过持续变化与静止证据。",
        }

    if fusion.get("local_state") == "VERIFYING":
        node = fusion.get("local_node")
        node_label = f"N{node} " if node else ""
        return {
            "code": "LOCAL_VERIFYING",
            "step": "confirming",
            "headline": f"{node_label}局部变化确认中",
            "detail": "已看到局部链路相对直立基线明显抬升，正在等待约 10 秒静止证据。",
        }

    if visible_engineering == "ACTIVITY":
        return {
            "code": "ACTIVITY_OBSERVED",
            "step": "observing",
            "headline": "短时动作观察中",
            "detail": "当前更像挥手或临时扰动；不会直接判为物体倒伏。",
        }

    if fusion.get("episode") == "ACTIVE":
        return {
            "code": "DISTURBANCE_ACTIVE",
            "step": "observing",
            "headline": "扰动观察中",
            "detail": "系统正在记录运动和冲击响应，尚未形成持续状态变化。",
        }

    return {
        "code": "STABLE",
        "step": "ready",
        "headline": "基线稳定，等待动作",
        "detail": "保持水瓶直立并静置后，系统会把当前链路作为演示参考基线。",
    }


def _decorate_event(event: dict) -> dict:
    outcome = event.get("outcome")
    if event.get("event") == "LOCAL_CHANGE_END" and outcome == "LOCAL_PERSISTENT_CHANGE":
        semantic = event.setdefault("semantic", "OBJECT_TOPPLE")
        if semantic == "STATIC_OBJECT_CHANGE":
            event["display_outcome"] = "静态物体变化"
        else:
            event["display_outcome"] = "物体倒伏"
    elif outcome == "FALL_LIKE_OUTCOME":
        event["display_outcome"] = "疑似跌倒"
    elif isinstance(outcome, str):
        event["display_outcome"] = outcome
    return event


def _matching_start_event(events, event: dict) -> dict:
    name = event.get("event")
    if name == "LOCAL_CHANGE_END":
        start_name = "LOCAL_CHANGE_START"
        keys = ("local_id", "node")
    elif name == "EPISODE_END":
        start_name = "EPISODE_START"
        keys = ("episode_id",)
    else:
        return {}

    for previous in events:
        if previous.get("event") != start_name:
            continue
        if all(previous.get(key) == event.get(key) for key in keys):
            return previous
    return {}


def _add_event_timing(events, event: dict) -> dict:
    start = _matching_start_event(events, event)
    if not start:
        return event

    detected_at_ms = start.get("received_at_ms")
    confirmed_at_ms = event.get("received_at_ms")
    if isinstance(detected_at_ms, int) and isinstance(confirmed_at_ms, int):
        event["detected_at_ms"] = detected_at_ms
        event["confirmed_at_ms"] = confirmed_at_ms
        event["confirmation_latency_ms"] = max(0, confirmed_at_ms - detected_at_ms)

    device_detected_ms = start.get("device_ms")
    device_confirmed_ms = event.get("device_ms")
    if isinstance(device_detected_ms, int) and isinstance(device_confirmed_ms, int):
        event["device_detected_ms"] = device_detected_ms
        event["device_confirmed_ms"] = device_confirmed_ms
        event["device_confirmation_latency_ms"] = max(
            0, device_confirmed_ms - device_detected_ms
        )
    return event


def _sample_history(history, max_samples: int | None) -> list[dict]:
    rows = list(history)
    if (
        not isinstance(max_samples, int)
        or max_samples <= 0
        or len(rows) <= max_samples
    ):
        return rows
    if max_samples == 1:
        return [deepcopy(rows[-1])]

    last_index = len(rows) - 1
    sampled = []
    previous_index = -1
    for slot in range(max_samples):
        index = round((slot * last_index) / (max_samples - 1))
        if index <= previous_index:
            index = previous_index + 1
        if index > last_index:
            index = last_index
        sampled.append(deepcopy(rows[index]))
        previous_index = index
    return sampled


def _initial_node(node_id: str) -> dict:
    return {
        **SCENE["nodes"][node_id],
        "node": int(node_id),
        "health": {},
        "response": {},
        "last_health_ms": None,
        "last_response_ms": None,
        "map_weight": 0.0,
        "available": False,
        "transport_active": False,
    }


def _initial_scene_memory_node(node_id: str) -> dict:
    return {
        "node": int(node_id),
        "state": "unknown",
        "present": False,
        "label": "No static scene memory",
        "updated_at_ms": None,
        "event_id": None,
        "delta": None,
        "baseline_presence": None,
        "post_presence_avg": None,
    }


def _initial_scene_memory() -> dict:
    nodes = {
        node_id: _initial_scene_memory_node(node_id) for node_id in SCENE["nodes"]
    }
    return {
        "nodes": nodes,
        "summary": {
            "state": "unknown",
            "present": False,
            "node": None,
            "label": "No static scene memory",
            "updated_at_ms": None,
            "delta": None,
        },
    }


def _scene_memory_update_from_static_change(previous: dict, event: dict) -> dict:
    node = event.get("node")
    if not isinstance(node, int) or str(node) not in SCENE["nodes"]:
        return previous

    delta = event.get("presence_delta")
    previous_node = previous["nodes"][str(node)]
    present = bool(previous_node.get("present"))
    if isinstance(delta, (int, float)) and delta > SCENE_MEMORY_DELTA_EPSILON:
        state = "object_added"
        present = True
        label = "Static object added"
    elif isinstance(delta, (int, float)) and delta < -SCENE_MEMORY_DELTA_EPSILON:
        state = "object_removed"
        present = False
        label = "Static object removed"
    else:
        state = "scene_changed"
        label = "Static scene changed"

    updated_node = {
        **previous_node,
        "state": state,
        "present": present,
        "label": label,
        "updated_at_ms": event.get("received_at_ms"),
        "event_id": event.get("local_id"),
        "delta": delta,
        "baseline_presence": event.get("baseline_presence"),
        "post_presence_avg": event.get("post_presence_avg"),
    }
    updated = deepcopy(previous)
    updated["nodes"][str(node)] = updated_node
    updated["summary"] = {
        "state": state,
        "present": present,
        "node": node,
        "label": label,
        "updated_at_ms": event.get("received_at_ms"),
        "delta": delta,
    }
    return updated


class DashboardState:
    """Reduce normalized protocol messages into one browser snapshot."""

    def __init__(self) -> None:
        self._source = {
            "state": "stopped",
            "mode": None,
            "last_data_ms": None,
            "stale": True,
        }
        self._fusion: dict = {}
        self._nodes = {node_id: _initial_node(node_id) for node_id in SCENE["nodes"]}
        self._events: deque[dict] = deque(maxlen=EVENT_LIMIT)
        self._fusion_history: deque[dict] = deque(maxlen=HISTORY_LIMIT)
        self._node_histories = {
            node_id: deque(maxlen=HISTORY_LIMIT) for node_id in SCENE["nodes"]
        }
        self._diagnostics: dict = {}
        self._engineering_verdict = "NONE"
        self._verdict_node: int | None = None
        self._last_device_ms: int | None = None
        self._scene_memory = _initial_scene_memory()

    def apply(self, message: dict) -> None:
        kind = message.get("kind")
        data = message.get("data") or {}
        received_at_ms = message.get("received_at_ms")
        if not isinstance(received_at_ms, int):
            return
        device_ms = message.get("device_ms")
        if isinstance(device_ms, int):
            if self._last_device_ms is not None and device_ms < self._last_device_ms:
                self._clear_verdict()
                self._clear_scene_memory()
            self._last_device_ms = device_ms

        if kind == "source_state":
            previous_state = self._source.get("state")
            self._source.update(data)
            self._source["last_state_ms"] = received_at_ms
            if (
                data.get("mode") == "serial"
                and data.get("state") == "connected"
                and previous_state in {"reconnecting", "stopped"}
            ):
                self._clear_verdict()
                self._clear_scene_memory()
            return
        if kind == "diagnostic":
            self._diagnostics.update(data)
            return

        if kind in {"health", "feature", "fusion", "calibration"}:
            self._source["last_data_ms"] = received_at_ms
        elif kind == "event" and self._source["last_data_ms"] is None:
            self._source["last_data_ms"] = received_at_ms

        if kind == "health":
            self._apply_health(data, received_at_ms)
        elif kind == "feature":
            self._apply_feature(data, received_at_ms)
        elif kind == "fusion":
            self._apply_fusion(data, received_at_ms)
        elif kind == "event":
            self._apply_event(data, received_at_ms, device_ms)
        elif kind == "calibration" and data.get("status") == "ready":
            self._clear_verdict()
            self._clear_scene_memory()

    def snapshot(self, now_ms: int, *, max_history_samples: int | None = None) -> dict:
        source = dict(self._source)
        last_data_ms = source.get("last_data_ms")
        replay_complete = source.get("mode") == "replay" and source.get("state") == "stopped"
        source["stale"] = last_data_ms is None or (
            not replay_complete and now_ms - last_data_ms > STALE_AFTER_MS
        )
        source["data_age_ms"] = None if last_data_ms is None else max(0, now_ms - last_data_ms)

        nodes = deepcopy(self._nodes)
        for node in nodes.values():
            fresh_health = self._is_fresh(node["last_health_ms"], now_ms)
            fresh_response = self._is_fresh(node["last_response_ms"], now_ms)
            quality = node["health"].get("quality", 0.0)
            node["available"] = bool(
                not source["stale"]
                and fresh_health
                and fresh_response
                and isinstance(quality, (int, float))
                and quality >= HEALTH_QUALITY_MINIMUM
            )
            node["map_weight"] = float(quality) if node["available"] else 0.0

        visible_engineering = _visible_engineering_verdict(
            self._fusion, self._engineering_verdict
        )
        audience_verdict = (
            "感知数据不可用"
            if source["stale"]
            else _AUDIENCE_VERDICTS[visible_engineering]
        )
        events = list(self._events)

        return {
            "schema": 1,
            "now_ms": now_ms,
            "audience_verdict": audience_verdict,
            "engineering_verdict": visible_engineering,
            "fusion_status": _fusion_status(self._fusion, visible_engineering),
            "demo_phase": _demo_phase(
                source_stale=source["stale"],
                fusion=self._fusion,
                visible_engineering=visible_engineering,
                verdict_node=self._verdict_node,
                events=events,
            ),
            "verdict_node": self._verdict_node,
            "source": source,
            "scene": deepcopy(SCENE),
            "nodes": nodes,
            "fusion": deepcopy(self._fusion),
            "scene_memory": deepcopy(self._scene_memory),
            "events": events,
            "histories": {
                "fusion": _sample_history(self._fusion_history, max_history_samples),
                "nodes": {
                    node_id: _sample_history(history, max_history_samples)
                    for node_id, history in self._node_histories.items()
                },
            },
            "diagnostics": deepcopy(self._diagnostics),
        }

    @staticmethod
    def _is_fresh(timestamp: int | None, now_ms: int) -> bool:
        return timestamp is not None and now_ms - timestamp <= STALE_AFTER_MS

    def _apply_health(self, data: dict, received_at_ms: int) -> None:
        if data.get("role") != "receiver":
            return
        node = self._node(data.get("node"))
        if node is None:
            return
        node["health"] = deepcopy(data)
        node["last_health_ms"] = received_at_ms

    def _apply_feature(self, data: dict, received_at_ms: int) -> None:
        node = self._node(data.get("node"))
        if node is None:
            return
        node["response"] = deepcopy(data)
        node["last_response_ms"] = received_at_ms
        self._node_histories[str(data["node"])].append(
            {"received_at_ms": received_at_ms, **deepcopy(data)}
        )

    def _apply_fusion(self, data: dict, received_at_ms: int) -> None:
        self._fusion = deepcopy(data)
        self._fusion_history.append({"received_at_ms": received_at_ms, **deepcopy(data)})
        all_links_active = (
            data.get("active") == len(SCENE["nodes"])
            and data.get("stale", 0) == 0
            and data.get("offline", 0) == 0
        )
        for node in self._nodes.values():
            node["transport_active"] = all_links_active
        for node_id in SCENE["nodes"]:
            prefix = f"node{node_id}_"
            fields = {
                "motion": data.get(f"{prefix}motion"),
                "presence": data.get(f"{prefix}presence"),
                "impact": data.get(f"{prefix}impact"),
            }
            weight = data.get(f"{prefix}weight")
            if not all(isinstance(value, (int, float)) for value in fields.values()):
                continue
            node = self._nodes[node_id]
            node["response"] = fields
            node["last_response_ms"] = received_at_ms
            node["health"] = {"quality": weight if isinstance(weight, (int, float)) else 0.0}
            node["last_health_ms"] = received_at_ms
            node["transport_active"] = bool(isinstance(weight, (int, float)) and weight > 0.0)
            self._node_histories[node_id].append(
                {"received_at_ms": received_at_ms, **deepcopy(fields)}
            )

    def _apply_event(
        self, data: dict, received_at_ms: int, device_ms: int | None = None
    ) -> None:
        event = {"received_at_ms": received_at_ms, **deepcopy(data)}
        if isinstance(device_ms, int):
            event["device_ms"] = device_ms
        event = _add_event_timing(self._events, event)
        event = _decorate_event(event)
        self._events.appendleft(event)
        if (
            event.get("event") == "LOCAL_CHANGE_END"
            and event.get("outcome") == "LOCAL_PERSISTENT_CHANGE"
            and event.get("semantic") == "STATIC_OBJECT_CHANGE"
        ):
            self._scene_memory = _scene_memory_update_from_static_change(
                self._scene_memory,
                event,
            )
        name = data.get("event")
        outcome = data.get("outcome")
        if name == "LOCAL_CHANGE_END" and outcome == "LOCAL_PERSISTENT_CHANGE":
            if data.get("semantic") != "STATIC_OBJECT_CHANGE":
                self._engineering_verdict = "LOCAL_PERSISTENT_CHANGE"
                self._verdict_node = data.get("node")
        elif name == "OUTCOME_END" and outcome == "FALL_LIKE_OUTCOME":
            self._engineering_verdict = "FALL_LIKE_OUTCOME"
            self._verdict_node = data.get("node")
        elif (
            name == "LOCAL_CHANGE_END"
            and outcome in {"RECOVERED_OR_UNCHANGED", "INSUFFICIENT_EVIDENCE"}
            and self._engineering_verdict == "LOCAL_PERSISTENT_CHANGE"
            and (self._verdict_node is None or data.get("node") == self._verdict_node)
        ):
            self._clear_verdict()
        elif (
            name == "OUTCOME_END"
            and outcome in {"RECOVERED_OR_UNCHANGED", "INSUFFICIENT_EVIDENCE"}
            and self._engineering_verdict == "FALL_LIKE_OUTCOME"
        ):
            self._clear_verdict()

    def _clear_verdict(self) -> None:
        self._engineering_verdict = "NONE"
        self._verdict_node = None

    def _clear_scene_memory(self) -> None:
        self._scene_memory = _initial_scene_memory()

    def _node(self, node_id) -> dict | None:
        if not isinstance(node_id, int):
            return None
        return self._nodes.get(str(node_id))
