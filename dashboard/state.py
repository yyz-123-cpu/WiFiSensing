"""State reduction for the upper-computer Wi-Fi sensing dashboard."""

from __future__ import annotations

from collections import deque
from copy import deepcopy


SCENE = {
    "width_cm": 60,
    "height_cm": 50,
    "coordinator": {"port": "COM3", "x": 30, "y": 6},
    "nodes": {
        "1": {"port": "COM4", "x": 38, "y": 38},
        "2": {"port": "COM5", "x": 46, "y": 18},
        "3": {"port": "COM8", "x": 15, "y": 25},
    },
}

HISTORY_LIMIT = 300
EVENT_LIMIT = 100
STALE_AFTER_MS = 3_000
ACTIVITY_MOTION_THRESHOLD = 0.20
HEALTH_QUALITY_MINIMUM = 0.50

_AUDIENCE_VERDICTS = {
    "NONE": "环境稳定",
    "ACTIVITY": "检测到人员活动",
    "LOCAL_PERSISTENT_CHANGE": "检测到局部状态改变",
    "FALL_LIKE_OUTCOME": "疑似跌倒事件",
}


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

    def snapshot(self, now_ms: int) -> dict:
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

        transient = (
            self._engineering_verdict == "NONE"
            and self._fusion.get("motion", 0.0) >= ACTIVITY_MOTION_THRESHOLD
        )
        visible_engineering = "ACTIVITY" if transient else self._engineering_verdict
        audience_verdict = (
            "感知数据不可用"
            if source["stale"]
            else _AUDIENCE_VERDICTS[visible_engineering]
        )

        return {
            "schema": 1,
            "now_ms": now_ms,
            "audience_verdict": audience_verdict,
            "engineering_verdict": self._engineering_verdict if not transient else "ACTIVITY",
            "verdict_node": self._verdict_node,
            "source": source,
            "scene": deepcopy(SCENE),
            "nodes": nodes,
            "fusion": deepcopy(self._fusion),
            "events": list(self._events),
            "histories": {
                "fusion": list(self._fusion_history),
                "nodes": {
                    node_id: list(history)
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
        self._events.appendleft(event)
        name = data.get("event")
        outcome = data.get("outcome")
        if name == "LOCAL_CHANGE_END" and outcome == "LOCAL_PERSISTENT_CHANGE":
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

    def _node(self, node_id) -> dict | None:
        if not isinstance(node_id, int):
            return None
        return self._nodes.get(str(node_id))
