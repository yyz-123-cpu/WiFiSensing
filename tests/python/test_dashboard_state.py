import unittest

from dashboard.state import DashboardState, SCENE


def message(kind, received_at_ms, **data):
    return {
        "schema": 1,
        "kind": kind,
        "source": "replay",
        "received_at_ms": received_at_ms,
        "device_ms": data.get("device_ms"),
        "data": data,
    }


class DashboardStateTests(unittest.TestCase):
    def test_scene_matches_frozen_desktop_layout(self):
        self.assertEqual(SCENE["width_cm"], 60)
        self.assertEqual(SCENE["height_cm"], 50)
        self.assertEqual(SCENE["coordinator"], {"port": "COM9", "x": 30, "y": 6})
        self.assertEqual(SCENE["nodes"]["1"], {"port": "COM6", "x": 30, "y": 44})
        self.assertEqual(SCENE["nodes"]["2"], {"port": "COM12", "x": 54, "y": 44})
        self.assertEqual(SCENE["nodes"]["3"], {"port": "COM13", "x": 6, "y": 44})

    def test_healthy_fusion_stream_is_stable(self):
        state = DashboardState()
        state.apply(message("fusion", 1_000, motion=0.05, presence=0.2, impact=0.1))

        snapshot = state.snapshot(1_100)

        self.assertEqual(snapshot["audience_verdict"], "环境稳定")
        self.assertFalse(snapshot["source"]["stale"])
        self.assertEqual(snapshot["fusion"]["motion"], 0.05)

    def test_motion_can_only_display_transient_activity(self):
        state = DashboardState()
        state.apply(message("fusion", 1_000, motion=0.6, presence=0.2, impact=0.8))

        snapshot = state.snapshot(1_100)

        self.assertEqual(snapshot["audience_verdict"], "检测到人员活动")
        self.assertEqual(snapshot["engineering_verdict"], "ACTIVITY")
        self.assertEqual(snapshot["events"], [])

    def test_only_esp_event_creates_local_change_verdict(self):
        state = DashboardState()
        state.apply(message("fusion", 1_000, motion=0.0, presence=1.0, impact=0.0))
        self.assertEqual(state.snapshot(1_100)["audience_verdict"], "环境稳定")

        state.apply(
            message(
                "event",
                1_200,
                event="LOCAL_CHANGE_END",
                outcome="LOCAL_PERSISTENT_CHANGE",
                node=2,
                local_id=7,
                device_ms=11_000,
            )
        )

        snapshot = state.snapshot(1_300)
        self.assertEqual(snapshot["audience_verdict"], "检测到物体倒伏")
        self.assertEqual(snapshot["engineering_verdict"], "LOCAL_PERSISTENT_CHANGE")
        self.assertEqual(snapshot["events"][0]["node"], 2)
        self.assertEqual(snapshot["events"][0]["semantic"], "OBJECT_TOPPLE")
        self.assertEqual(snapshot["events"][0]["display_outcome"], "物体倒伏")
        self.assertEqual(snapshot["fusion_status"]["code"], "OBJECT_TOPPLE_CONFIRMED")
        self.assertEqual(snapshot["fusion_status"]["label"], "物体倒伏已确认")

    def test_static_object_change_is_logged_without_alarm(self):
        state = DashboardState()
        state.apply(message("fusion", 1_000, motion=0.0, presence=0.35, impact=0.0))
        state.apply(
            message(
                "event",
                1_200,
                event="LOCAL_CHANGE_END",
                outcome="LOCAL_PERSISTENT_CHANGE",
                semantic="STATIC_OBJECT_CHANGE",
                node=2,
                local_id=7,
                device_ms=11_000,
            )
        )

        snapshot = state.snapshot(1_300)

        self.assertEqual(snapshot["audience_verdict"], "环境稳定")
        self.assertEqual(snapshot["engineering_verdict"], "NONE")
        self.assertEqual(snapshot["events"][0]["semantic"], "STATIC_OBJECT_CHANGE")
        self.assertEqual(snapshot["events"][0]["display_outcome"], "静态物体变化")
        self.assertEqual(snapshot["fusion_status"]["code"], "STABLE")

    def test_static_object_added_updates_scene_memory_without_alarm(self):
        state = DashboardState()
        state.apply(message("fusion", 1_000, motion=0.0, presence=0.35, impact=0.0))
        state.apply(
            message(
                "event",
                1_200,
                event="LOCAL_CHANGE_END",
                outcome="LOCAL_PERSISTENT_CHANGE",
                semantic="STATIC_OBJECT_CHANGE",
                node=2,
                local_id=7,
                baseline_presence=0.20,
                post_presence_avg=0.68,
                presence_delta=0.48,
                device_ms=11_000,
            )
        )

        snapshot = state.snapshot(1_300)

        self.assertEqual(snapshot["engineering_verdict"], "NONE")
        self.assertEqual(snapshot["scene_memory"]["nodes"]["2"]["state"], "object_added")
        self.assertEqual(snapshot["scene_memory"]["nodes"]["2"]["present"], True)
        self.assertEqual(snapshot["scene_memory"]["summary"]["state"], "object_added")
        self.assertEqual(snapshot["scene_memory"]["summary"]["node"], 2)

    def test_static_object_removed_updates_scene_memory_without_alarm(self):
        state = DashboardState()
        state.apply(
            message(
                "event",
                1_000,
                event="LOCAL_CHANGE_END",
                outcome="LOCAL_PERSISTENT_CHANGE",
                semantic="STATIC_OBJECT_CHANGE",
                node=2,
                local_id=7,
                baseline_presence=0.20,
                post_presence_avg=0.68,
                presence_delta=0.48,
            )
        )
        state.apply(
            message(
                "event",
                2_000,
                event="LOCAL_CHANGE_END",
                outcome="LOCAL_PERSISTENT_CHANGE",
                semantic="STATIC_OBJECT_CHANGE",
                node=2,
                local_id=8,
                baseline_presence=0.68,
                post_presence_avg=0.22,
                presence_delta=-0.46,
            )
        )

        snapshot = state.snapshot(2_100)

        self.assertEqual(snapshot["engineering_verdict"], "NONE")
        self.assertEqual(snapshot["scene_memory"]["nodes"]["2"]["state"], "object_removed")
        self.assertEqual(snapshot["scene_memory"]["nodes"]["2"]["present"], False)
        self.assertEqual(snapshot["scene_memory"]["summary"]["state"], "object_removed")
        self.assertEqual(snapshot["scene_memory"]["summary"]["node"], 2)

    def test_display_fusion_status_does_not_expose_raw_fall_suspected_after_local_change(self):
        state = DashboardState()
        state.apply(
            message(
                "fusion",
                1_000,
                motion=0.11,
                presence=1.0,
                impact=0.35,
                state="FALL_SUSPECTED",
                episode="IDLE",
                outcome_state="IDLE",
                local_state="IDLE",
            )
        )
        state.apply(
            message(
                "event",
                1_100,
                event="LOCAL_CHANGE_END",
                outcome="LOCAL_PERSISTENT_CHANGE",
                node=2,
            )
        )

        snapshot = state.snapshot(1_200)

        self.assertEqual(snapshot["fusion"]["state"], "FALL_SUSPECTED")
        self.assertEqual(snapshot["fusion_status"]["code"], "OBJECT_TOPPLE_CONFIRMED")
        self.assertEqual(snapshot["fusion_status"]["label"], "物体倒伏已确认")

    def test_demo_phase_explains_local_change_confirmation_window(self):
        state = DashboardState()
        state.apply(
            message(
                "fusion",
                1_000,
                motion=0.08,
                presence=1.0,
                impact=0.28,
                local_state="VERIFYING",
                local_node=2,
                local_verdict="NONE",
                local_reason="COLLECTING",
            )
        )

        snapshot = state.snapshot(1_100)

        self.assertEqual(snapshot["demo_phase"]["code"], "LOCAL_VERIFYING")
        self.assertEqual(snapshot["demo_phase"]["step"], "confirming")
        self.assertIn("N2", snapshot["demo_phase"]["headline"])
        self.assertIn("10", snapshot["demo_phase"]["detail"])

    def test_new_local_verification_overrides_stale_object_topple_display(self):
        state = DashboardState()
        state.apply(
            message(
                "event",
                900,
                event="LOCAL_CHANGE_END",
                outcome="LOCAL_PERSISTENT_CHANGE",
                node=3,
            )
        )
        state.apply(
            message(
                "fusion",
                1_000,
                motion=0.11,
                presence=0.60,
                impact=0.29,
                local_state="VERIFYING",
                local_node=3,
                local_verdict="NONE",
                local_reason="COLLECTING",
            )
        )

        snapshot = state.snapshot(1_100)

        self.assertEqual(snapshot["engineering_verdict"], "LOCAL_VERIFYING")
        self.assertEqual(snapshot["fusion_status"]["code"], "LOCAL_VERIFYING")
        self.assertEqual(snapshot["demo_phase"]["code"], "LOCAL_VERIFYING")
        self.assertNotEqual(snapshot["fusion_status"]["code"], "OBJECT_TOPPLE_CONFIRMED")

    def test_demo_phase_explains_confirmed_object_topple(self):
        state = DashboardState()
        state.apply(message("fusion", 1_000, motion=0.06, presence=1.0, impact=0.2))
        state.apply(
            message(
                "event",
                1_100,
                event="LOCAL_CHANGE_END",
                outcome="LOCAL_PERSISTENT_CHANGE",
                node=2,
                presence_delta=0.74,
                persistent_ratio=1.0,
                low_motion_ratio=0.85,
            )
        )

        snapshot = state.snapshot(1_200)

        self.assertEqual(snapshot["demo_phase"]["code"], "OBJECT_TOPPLE_CONFIRMED")
        self.assertEqual(snapshot["demo_phase"]["step"], "confirmed")
        self.assertIn("N2", snapshot["demo_phase"]["headline"])
        self.assertIn("0.85", snapshot["demo_phase"]["detail"])

    def test_local_change_end_records_detection_and_confirmation_latency(self):
        state = DashboardState()
        state.apply(
            message(
                "event",
                10_000,
                device_ms=122_140,
                event="LOCAL_CHANGE_START",
                local_id=4,
                node=2,
            )
        )
        state.apply(
            message(
                "event",
                20_250,
                device_ms=132_140,
                event="LOCAL_CHANGE_END",
                local_id=4,
                node=2,
                outcome="LOCAL_PERSISTENT_CHANGE",
            )
        )

        event = state.snapshot(20_300)["events"][0]

        self.assertEqual(event["detected_at_ms"], 10_000)
        self.assertEqual(event["confirmed_at_ms"], 20_250)
        self.assertEqual(event["confirmation_latency_ms"], 10_250)
        self.assertEqual(event["device_detected_ms"], 122_140)
        self.assertEqual(event["device_confirmed_ms"], 132_140)
        self.assertEqual(event["device_confirmation_latency_ms"], 10_000)

    def test_episode_end_records_detection_and_confirmation_latency(self):
        state = DashboardState()
        state.apply(
            message(
                "event",
                30_000,
                device_ms=200_000,
                event="EPISODE_START",
                episode_id=9,
                trigger="IMPACT_CONSENSUS",
            )
        )
        state.apply(
            message(
                "event",
                31_100,
                device_ms=200_900,
                event="EPISODE_END",
                episode_id=9,
                verdict="UNKNOWN",
            )
        )

        event = state.snapshot(31_200)["events"][0]

        self.assertEqual(event["detected_at_ms"], 30_000)
        self.assertEqual(event["confirmed_at_ms"], 31_100)
        self.assertEqual(event["confirmation_latency_ms"], 1_100)
        self.assertEqual(event["device_confirmation_latency_ms"], 900)

    def test_only_esp_event_creates_fall_like_verdict(self):
        state = DashboardState()
        state.apply(
            message(
                "event",
                2_000,
                event="OUTCOME_END",
                outcome="FALL_LIKE_OUTCOME",
                episode_id=9,
                device_ms=12_000,
            )
        )

        snapshot = state.snapshot(2_100)
        self.assertEqual(snapshot["audience_verdict"], "疑似跌倒事件")
        self.assertEqual(snapshot["engineering_verdict"], "FALL_LIKE_OUTCOME")

    def test_stale_evidence_is_unavailable_but_keeps_engineering_history(self):
        state = DashboardState()
        state.apply(message("fusion", 1_000, motion=0.05, presence=0.2, impact=0.1))
        state.apply(
            message(
                "event",
                1_100,
                event="LOCAL_CHANGE_END",
                outcome="LOCAL_PERSISTENT_CHANGE",
                node=2,
            )
        )

        snapshot = state.snapshot(4_001)

        self.assertTrue(snapshot["source"]["stale"])
        self.assertEqual(snapshot["audience_verdict"], "感知数据不可用")
        self.assertEqual(snapshot["engineering_verdict"], "LOCAL_PERSISTENT_CHANGE")

    def test_completed_replay_keeps_final_historical_verdict_visible(self):
        state = DashboardState()
        state.apply(message("fusion", 1_000, motion=0.05, presence=0.2, impact=0.1))
        state.apply(
            message(
                "event",
                1_100,
                event="LOCAL_CHANGE_END",
                outcome="LOCAL_PERSISTENT_CHANGE",
                node=2,
            )
        )
        state.apply(
            message(
                "source_state",
                1_200,
                state="stopped",
                mode="replay",
            )
        )

        snapshot = state.snapshot(10_000)

        self.assertFalse(snapshot["source"]["stale"])
        self.assertEqual(snapshot["audience_verdict"], "检测到物体倒伏")

    def test_unhealthy_or_stale_nodes_have_zero_map_weight(self):
        state = DashboardState()
        state.apply(
            message(
                "health",
                1_000,
                role="receiver",
                node=1,
                quality=0.9,
                loss=0.01,
                csi_pps=90,
                overflows=0,
            )
        )
        state.apply(
            message("feature", 1_010, node=1, motion=0.1, presence=0.7, impact=0.0)
        )
        state.apply(
            message(
                "health",
                1_020,
                role="receiver",
                node=2,
                quality=0.2,
                loss=0.8,
                csi_pps=10,
                overflows=0,
            )
        )
        state.apply(
            message("feature", 1_030, node=2, motion=0.1, presence=0.9, impact=0.0)
        )

        fresh = state.snapshot(1_100)
        stale = state.snapshot(4_100)

        self.assertGreater(fresh["nodes"]["1"]["map_weight"], 0)
        self.assertEqual(fresh["nodes"]["2"]["map_weight"], 0)
        self.assertEqual(stale["nodes"]["1"]["map_weight"], 0)

    def test_fusion_node_telemetry_drives_spatial_map_without_receiver_health_lines(self):
        state = DashboardState()
        state.apply(
            message(
                "fusion",
                1_000,
                motion=0.1,
                presence=0.4,
                impact=0.2,
                node1_motion=0.05,
                node1_presence=0.2,
                node1_impact=0.1,
                node1_weight=0.8,
                node2_motion=0.2,
                node2_presence=0.9,
                node2_impact=0.3,
                node2_weight=0.7,
                node3_motion=0.1,
                node3_presence=0.1,
                node3_impact=0.1,
                node3_weight=0.0,
            )
        )

        snapshot = state.snapshot(1_100)

        self.assertEqual(snapshot["nodes"]["2"]["response"]["presence"], 0.9)
        self.assertEqual(snapshot["nodes"]["2"]["map_weight"], 0.7)
        self.assertEqual(snapshot["nodes"]["3"]["map_weight"], 0)
        self.assertEqual(len(snapshot["histories"]["nodes"]["2"]), 1)

    def test_legacy_three_active_node_fusion_marks_transport_without_faking_map_data(self):
        state = DashboardState()
        state.apply(
            message(
                "fusion",
                1_000,
                motion=0.1,
                presence=0.4,
                impact=0.2,
                active=3,
                stale=0,
                offline=0,
            )
        )

        snapshot = state.snapshot(1_100)

        self.assertTrue(snapshot["nodes"]["1"]["transport_active"])
        self.assertTrue(snapshot["nodes"]["2"]["transport_active"])
        self.assertTrue(snapshot["nodes"]["3"]["transport_active"])
        self.assertEqual(snapshot["nodes"]["2"]["map_weight"], 0)

    def test_histories_keep_about_two_minutes_for_event_review(self):
        state = DashboardState()
        for index in range(1250):
            state.apply(
                message(
                    "fusion",
                    index,
                    motion=index / 350,
                    presence=0.2,
                    impact=0.1,
                )
            )
        for index in range(120):
            state.apply(
                message(
                    "event",
                    1_000 + index,
                    event="EPISODE_START",
                    episode_id=index + 1,
                )
            )

        snapshot = state.snapshot(1_200)

        self.assertEqual(len(snapshot["histories"]["fusion"]), 1200)
        self.assertEqual(len(snapshot["events"]), 100)
        self.assertEqual(snapshot["histories"]["fusion"][0]["received_at_ms"], 50)
        self.assertEqual(snapshot["events"][0]["episode_id"], 120)

    def test_snapshot_can_downsample_histories_for_live_browser_payloads(self):
        state = DashboardState()
        for index in range(1250):
            state.apply(
                message(
                    "fusion",
                    index,
                    motion=index / 1250,
                    presence=0.2,
                    impact=0.1,
                    node1_motion=0.1,
                    node1_presence=0.2,
                    node1_impact=0.3,
                    node1_weight=0.9,
                    node2_motion=0.1,
                    node2_presence=0.4,
                    node2_impact=0.3,
                    node2_weight=0.9,
                    node3_motion=0.1,
                    node3_presence=0.6,
                    node3_impact=0.3,
                    node3_weight=0.9,
                )
            )

        snapshot = state.snapshot(2_000, max_history_samples=240)

        self.assertEqual(len(snapshot["histories"]["fusion"]), 240)
        self.assertEqual(len(snapshot["histories"]["nodes"]["1"]), 240)
        self.assertEqual(snapshot["histories"]["fusion"][-1]["received_at_ms"], 1249)
        self.assertEqual(snapshot["histories"]["nodes"]["3"][-1]["presence"], 0.6)

    def test_ready_calibration_clears_completed_verdict(self):
        state = DashboardState()
        state.apply(
            message(
                "event",
                1_000,
                event="LOCAL_CHANGE_END",
                outcome="LOCAL_PERSISTENT_CHANGE",
                node=3,
            )
        )
        state.apply(message("calibration", 1_100, node=1, status="ready"))

        snapshot = state.snapshot(1_200)

        self.assertEqual(snapshot["engineering_verdict"], "NONE")

    def test_matching_recovery_event_clears_completed_verdict(self):
        state = DashboardState()
        state.apply(
            message(
                "event",
                1_000,
                event="LOCAL_CHANGE_END",
                outcome="LOCAL_PERSISTENT_CHANGE",
                node=3,
            )
        )
        state.apply(
            message(
                "event",
                2_000,
                event="LOCAL_CHANGE_END",
                outcome="RECOVERED_OR_UNCHANGED",
                node=3,
            )
        )

        snapshot = state.snapshot(2_100)

        self.assertEqual(snapshot["engineering_verdict"], "NONE")
        self.assertIsNone(snapshot["verdict_node"])

    def test_serial_reconnect_clears_completed_verdict_before_new_data(self):
        state = DashboardState()
        state.apply(
            message(
                "event",
                1_000,
                event="OUTCOME_END",
                outcome="FALL_LIKE_OUTCOME",
            )
        )
        state.apply(message("source_state", 2_000, state="reconnecting", mode="serial"))
        state.apply(message("source_state", 3_000, state="connected", mode="serial"))
        state.apply(message("fusion", 3_100, motion=0.0, presence=0.2, impact=0.0))

        self.assertEqual(state.snapshot(3_200)["engineering_verdict"], "NONE")

    def test_device_restart_clears_completed_verdict(self):
        state = DashboardState()
        state.apply(message("fusion", 1_000, device_ms=50_000, motion=0.0))
        state.apply(
            message(
                "event",
                1_100,
                device_ms=51_000,
                event="LOCAL_CHANGE_END",
                outcome="LOCAL_PERSISTENT_CHANGE",
                node=2,
            )
        )
        state.apply(message("fusion", 2_000, device_ms=100, motion=0.0))

        self.assertEqual(state.snapshot(2_100)["engineering_verdict"], "NONE")


if __name__ == "__main__":
    unittest.main()
