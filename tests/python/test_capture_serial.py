import io
import json
import sys
import tempfile
import unittest
from datetime import datetime, timezone
from pathlib import Path
from unittest import mock

import tools.capture_serial as capture_serial
from tools.capture_serial import (
    BAUD_RATE,
    capture,
    format_summary,
    main,
    open_serial_port,
    parse_line,
    validate_output_paths,
    utc_timestamp,
    write_jsonl,
)


class ParseLineTests(unittest.TestCase):
    def test_parses_receiver_health_line(self):
        event = parse_line(
            "HEALTH,role=receiver,node=1,csi_pps=98,loss=0.02,"
            "quality=0.91,overflows=0"
        )

        self.assertEqual(
            event,
            {
                "type": "HEALTH",
                "role": "receiver",
                "node": 1,
                "csi_pps": 98,
                "loss": 0.02,
                "quality": 0.91,
                "overflows": 0,
            },
        )

    def test_parses_feature_line(self):
        event = parse_line(
            "FEATURE,node=1,motion=0.25,presence=0.75,impact=1.50,baseline=-0.10"
        )

        self.assertEqual(event["type"], "FEATURE")
        self.assertEqual(event["node"], 1)
        self.assertEqual(event["motion"], 0.25)
        self.assertEqual(event["presence"], 0.75)
        self.assertEqual(event["impact"], 1.5)
        self.assertEqual(event["baseline"], -0.1)

    def test_parses_calibration_line_and_preserves_string(self):
        event = parse_line(
            "CALIBRATION,node=1,status=ready,frames=3000,csi_pps=100.25,overflows=0,"
            "healthy=31,dead=4,saturated=2,noisy=7"
        )

        self.assertEqual(event["type"], "CALIBRATION")
        self.assertEqual(event["status"], "ready")
        self.assertEqual(event["frames"], 3000)
        self.assertEqual(event["csi_pps"], 100.25)
        self.assertEqual(event["healthy"], 31)
        self.assertEqual(event["dead"], 4)
        self.assertEqual(event["saturated"], 2)
        self.assertEqual(event["noisy"], 7)

    def test_registers_calibration_health_fields_as_numeric(self):
        self.assertTrue(
            {"healthy", "dead", "saturated", "noisy"}.issubset(
                capture_serial._NUMERIC_FIELDS
            )
        )

    def test_parses_fusion_line(self):
        event = parse_line(
            "FUSION,motion=0.15,presence=0.75,impact=0.45,active=3,stale=0,"
            "offline=0,impact_nodes=2,degraded=0,state=POST_IMPACT_VERIFY"
        )

        self.assertEqual(
            event,
            {
                "type": "FUSION",
                "motion": 0.15,
                "presence": 0.75,
                "impact": 0.45,
                "active": 3,
                "stale": 0,
                "offline": 0,
                "impact_nodes": 2,
                "degraded": 0,
                "state": "POST_IMPACT_VERIFY",
            },
        )

    def test_parses_event_episode_line(self):
        event = parse_line(
            "EVENT,schema=1,event=EPISODE_END,episode_id=7,device_ms=126500,"
            "close_reason=QUIET,verdict=SUSTAINED_MOTION,"
            "reason=MOTION_PEAK_BEFORE_IMPACT,duration_ms=3100,"
            "motion_peak=0.32,impact_peak=0.79,peak_delta_ms=-600,"
            "motion_duration_ms=2800,node_ratio_median=0.37,impact_nodes_peak=3,"
            "node1_motion_peak=0.67,node1_impact_peak=1.00,"
            "node2_motion_peak=0.20,node2_impact_peak=1.00,"
            "node3_motion_peak=0.23,node3_impact_peak=0.63"
        )

        self.assertEqual(event["type"], "EVENT")
        self.assertEqual(event["episode_id"], 7)
        self.assertEqual(event["verdict"], "SUSTAINED_MOTION")
        self.assertEqual(event["reason"], "MOTION_PEAK_BEFORE_IMPACT")
        self.assertEqual(event["peak_delta_ms"], -600)

    def test_parses_event_outcome_start_line(self):
        event = parse_line(
            "EVENT,schema=1,event=OUTCOME_START,episode_id=42,device_ms=2000,"
            "baseline_presence=0.47,baseline_samples=50"
        )

        self.assertEqual(event["event"], "OUTCOME_START")
        self.assertEqual(event["episode_id"], 42)
        self.assertEqual(event["baseline_presence"], 0.47)
        self.assertEqual(event["baseline_samples"], 50)

    def test_parses_event_outcome_end_line(self):
        event = parse_line(
            "EVENT,schema=1,event=OUTCOME_END,episode_id=42,device_ms=12000,"
            "outcome=FALL_LIKE_OUTCOME,"
            "reason=PERSISTENT_CHANGE_AND_STILLNESS,duration_ms=10000,"
            "baseline_presence=0.47,baseline_samples=50,post_presence_avg=0.75,"
            "presence_delta=0.28,low_motion_ratio=0.98,healthy_ratio=1.00"
        )

        self.assertEqual(event["event"], "OUTCOME_END")
        self.assertEqual(event["outcome"], "FALL_LIKE_OUTCOME")
        self.assertEqual(event["reason"], "PERSISTENT_CHANGE_AND_STILLNESS")
        self.assertEqual(event["presence_delta"], 0.28)
        self.assertEqual(event["low_motion_ratio"], 0.98)

    def test_parses_event_local_change_start_line(self):
        event = parse_line(
            "EVENT,schema=1,event=LOCAL_CHANGE_START,local_id=1,node=3,"
            "device_ms=1000,baseline_presence=0.20,baseline_samples=50"
        )

        self.assertEqual(event["event"], "LOCAL_CHANGE_START")
        self.assertEqual(event["local_id"], 1)
        self.assertEqual(event["node"], 3)
        self.assertEqual(event["baseline_presence"], 0.2)
        self.assertEqual(event["baseline_samples"], 50)

    def test_parses_event_local_change_end_line(self):
        event = parse_line(
            "EVENT,schema=1,event=LOCAL_CHANGE_END,local_id=1,node=3,"
            "device_ms=11000,outcome=LOCAL_PERSISTENT_CHANGE,semantic=OBJECT_TOPPLE,"
            "reason=PERSISTENT_NODE_CHANGE_AND_STILLNESS,duration_ms=10000,"
            "baseline_presence=0.20,baseline_samples=50,post_presence_avg=1.00,"
            "presence_delta=0.80,persistent_ratio=1.00,low_motion_ratio=1.00,"
            "healthy_ratio=1.00,impact_context=1,scene_occupied_before=1"
        )

        self.assertEqual(event["event"], "LOCAL_CHANGE_END")
        self.assertEqual(event["local_id"], 1)
        self.assertEqual(event["node"], 3)
        self.assertEqual(event["outcome"], "LOCAL_PERSISTENT_CHANGE")
        self.assertEqual(event["semantic"], "OBJECT_TOPPLE")
        self.assertEqual(event["persistent_ratio"], 1.0)
        self.assertEqual(event["impact_context"], 1)
        self.assertEqual(event["scene_occupied_before"], 1)

    def test_parses_fusion_outcome_fields_as_a_complete_group(self):
        event = parse_line(
            "FUSION,motion=0.15,presence=0.75,impact=0.45,active=3,stale=0,"
            "offline=0,impact_nodes=2,degraded=0,state=POST_IMPACT_VERIFY,"
            "outcome_episode_id=42,outcome_state=VERIFYING,"
            "outcome_verdict=NONE,outcome_reason=COLLECTING"
        )

        self.assertEqual(event["outcome_episode_id"], 42)
        self.assertEqual(event["outcome_state"], "VERIFYING")
        self.assertEqual(event["outcome_verdict"], "NONE")
        self.assertEqual(event["outcome_reason"], "COLLECTING")

    def test_parses_fusion_idle_and_completed_outcome_states(self):
        idle = parse_line(
            "FUSION,motion=0.10,presence=0.47,impact=0.10,active=3,stale=0,"
            "offline=0,impact_nodes=0,degraded=0,state=NORMAL,"
            "outcome_episode_id=0,outcome_state=IDLE,"
            "outcome_verdict=NONE,outcome_reason=NONE"
        )
        completed = parse_line(
            "FUSION,motion=0.10,presence=0.75,impact=0.10,active=3,stale=0,"
            "offline=0,impact_nodes=0,degraded=0,state=NORMAL,"
            "outcome_episode_id=42,outcome_state=IDLE,"
            "outcome_verdict=FALL_LIKE_OUTCOME,"
            "outcome_reason=PERSISTENT_CHANGE_AND_STILLNESS"
        )

        self.assertEqual(idle["outcome_episode_id"], 0)
        self.assertEqual(completed["outcome_episode_id"], 42)
        self.assertEqual(completed["outcome_verdict"], "FALL_LIKE_OUTCOME")

    def test_parses_fusion_local_fields_as_a_complete_group(self):
        event = parse_line(
            "FUSION,motion=0.15,presence=0.75,impact=0.45,active=3,stale=0,"
            "offline=0,impact_nodes=2,degraded=0,state=POST_IMPACT_VERIFY,"
            "local_id=1,local_state=VERIFYING,local_node=3,"
            "local_verdict=NONE,local_reason=COLLECTING"
        )

        self.assertEqual(event["local_id"], 1)
        self.assertEqual(event["local_state"], "VERIFYING")
        self.assertEqual(event["local_node"], 3)
        self.assertEqual(event["local_verdict"], "NONE")
        self.assertEqual(event["local_reason"], "COLLECTING")

    def test_parses_fusion_node_telemetry_as_a_complete_group(self):
        event = parse_line(
            "FUSION,motion=0.15,presence=0.75,impact=0.45,active=3,stale=0,"
            "offline=0,impact_nodes=2,degraded=0,state=POST_IMPACT_VERIFY,"
            "node1_motion=0.10,node1_presence=0.20,node1_impact=0.30,node1_weight=0.80,"
            "node2_motion=0.20,node2_presence=0.90,node2_impact=0.40,node2_weight=0.70,"
            "node3_motion=0.30,node3_presence=0.10,node3_impact=0.20,node3_weight=0.60"
        )

        self.assertEqual(event["node2_presence"], 0.9)
        self.assertEqual(event["node3_weight"], 0.6)

    def test_rejects_partial_or_out_of_range_fusion_node_telemetry(self):
        base = (
            "FUSION,motion=0.15,presence=0.75,impact=0.45,active=3,stale=0,"
            "offline=0,impact_nodes=2,degraded=0,state=NORMAL,"
        )
        telemetry = (
            "node1_motion=0.10,node1_presence=0.20,node1_impact=0.30,node1_weight=0.80,"
            "node2_motion=0.20,node2_presence=0.90,node2_impact=0.40,node2_weight=0.70,"
            "node3_motion=0.30,node3_presence=0.10,node3_impact=0.20,node3_weight=0.60"
        )

        self.assertIsNone(parse_line(base + "node1_presence=0.20"))
        self.assertIsNone(parse_line(base + telemetry.replace("node2_weight=0.70", "node2_weight=1.20")))

    def test_parses_fusion_idle_and_completed_local_states(self):
        idle = parse_line(
            "FUSION,motion=0.10,presence=0.47,impact=0.10,active=3,stale=0,"
            "offline=0,impact_nodes=0,degraded=0,state=NORMAL,"
            "local_id=0,local_state=IDLE,local_node=0,"
            "local_verdict=NONE,local_reason=NONE"
        )
        completed = parse_line(
            "FUSION,motion=0.10,presence=0.75,impact=0.10,active=3,stale=0,"
            "offline=0,impact_nodes=0,degraded=0,state=NORMAL,"
            "local_id=1,local_state=IDLE,local_node=3,"
            "local_verdict=LOCAL_PERSISTENT_CHANGE,"
            "local_reason=PERSISTENT_NODE_CHANGE_AND_STILLNESS"
        )
        hold = parse_line(
            "FUSION,motion=0.08,presence=0.72,impact=0.10,active=3,stale=0,"
            "offline=0,impact_nodes=0,degraded=0,state=NORMAL,"
            "local_id=1,local_state=CONFIRMED_HOLD,local_node=3,"
            "local_verdict=NONE,local_reason=NONE"
        )
        recovery = parse_line(
            "FUSION,motion=0.08,presence=0.32,impact=0.10,active=3,stale=0,"
            "offline=0,impact_nodes=0,degraded=0,state=NORMAL,"
            "local_id=1,local_state=RECOVERY_DEBOUNCE,local_node=3,"
            "local_verdict=NONE,local_reason=NONE"
        )

        self.assertEqual(idle["local_id"], 0)
        self.assertEqual(idle["local_node"], 0)
        self.assertEqual(completed["local_id"], 1)
        self.assertEqual(completed["local_verdict"], "LOCAL_PERSISTENT_CHANGE")
        self.assertEqual(hold["local_state"], "CONFIRMED_HOLD")
        self.assertEqual(recovery["local_state"], "RECOVERY_DEBOUNCE")

    def test_ignores_unstructured_log_line(self):
        self.assertIsNone(parse_line("I (123) wifi: started"))

    def test_rejects_unsupported_or_malformed_records(self):
        malformed_lines = [
            "UNKNOWN,node=1",
            "HEALTH",
            "HEALTH,role=receiver,node=1",
            "HEALTH,role",
            "HEALTH,=receiver",
            "HEALTH,role=",
            "HEALTH,role=receiver,",
            "HEALTH,role=receiver,role=coordinator",
            "HEALTH,type=other",
            "HEALTH,role=receiver,node=one,csi_pps=fast,loss=low,quality=good,overflows=none",
            "FEATURE,node=1",
            "FEATURE,node=1,motion=high,presence=0.5,impact=0.0,baseline=0.1",
            "CALIBRATION,node=1,status=ready",
            "CALIBRATION,node=1,status=1,frames=3000,csi_pps=100,overflows=0",
            "FUSION,motion=0.1,presence=0.5,impact=0.4,active=3,stale=0,"
            "offline=0,impact_nodes=2,degraded=0,state=UNKNOWN",
            "FUSION,motion=bad,presence=0.5,impact=0.4,active=3,stale=0,"
            "offline=0,impact_nodes=2,degraded=0,state=NORMAL",
            "FUSION,motion=0.1,presence=0.5,impact=0.4,active=3,stale=0,"
            "offline=0,impact_nodes=2,degraded=2,state=NORMAL",
            "EVENT,schema=1,event=EPISODE_START,episode_id=1,device_ms=100,"
            "trigger=BAD_TRIGGER",
            "EVENT,schema=1,event=EPISODE_END,episode_id=1,device_ms=100,"
            "close_reason=BAD_CLOSE,verdict=UNKNOWN,reason=AMBIGUOUS_SHAPE,"
            "duration_ms=100,motion_peak=0.2,impact_peak=0.3,peak_delta_ms=0,"
            "motion_duration_ms=100,node_ratio_median=0.5,impact_nodes_peak=1",
            "EVENT,schema=1,event=EPISODE_END,episode_id=1,device_ms=100,"
            "close_reason=QUIET,verdict=UNKNOWN,reason=AMBIGUOUS_SHAPE,"
            "duration_ms=100,motion_peak=0.2,impact_peak=0.3,peak_delta_ms=0,"
            "motion_duration_ms=100,node_ratio_median=0.5,impact_nodes_peak=1",
            "EVENT,schema=1,event=EPISODE_END,episode_id=1,device_ms=100,"
            "close_reason=QUIET,verdict=UNKNOWN,reason=AMBIGUOUS_SHAPE,"
            "duration_ms=100,motion_peak=0.2,impact_peak=0.3,peak_delta_ms=0,"
            "motion_duration_ms=100,node_ratio_median=0.5,impact_nodes_peak=1,"
            "node1_motion_peak=garbage,node1_impact_peak=0.9,"
            "node2_motion_peak=0.2,node2_impact_peak=0.8,"
            "node3_motion_peak=0.2,node3_impact_peak=0.7",
            "EVENT,schema=1,event=OUTCOME_START,episode_id=1,device_ms=100,"
            "baseline_presence=0.5",
            "EVENT,schema=1,event=OUTCOME_END,episode_id=1,device_ms=100,"
            "outcome=BAD_OUTCOME,reason=NO_PERSISTENT_CHANGE,duration_ms=10000,"
            "baseline_presence=0.5,post_presence_avg=0.5,presence_delta=0.0,"
            "low_motion_ratio=1.0,healthy_ratio=1.0",
            "EVENT,schema=1,event=OUTCOME_END,episode_id=1,device_ms=100,"
            "outcome=RECOVERED_OR_UNCHANGED,reason=BAD_REASON,duration_ms=10000,"
            "baseline_presence=0.5,post_presence_avg=0.5,presence_delta=0.0,"
            "low_motion_ratio=1.0,healthy_ratio=1.0",
            "EVENT,schema=1,event=OUTCOME_END,episode_id=1,device_ms=100,"
            "outcome=RECOVERED_OR_UNCHANGED,reason=NO_PERSISTENT_CHANGE,"
            "duration_ms=10000,baseline_presence=0.5,baseline_samples=garbage,"
            "post_presence_avg=0.5,presence_delta=0.0,low_motion_ratio=1.0,"
            "healthy_ratio=1.0",
            "FUSION,motion=0.1,presence=0.5,impact=0.4,active=3,stale=0,"
            "offline=0,impact_nodes=2,degraded=0,state=NORMAL,"
            "outcome_episode_id=1,outcome_state=BAD_STATE,"
            "outcome_verdict=NONE,outcome_reason=NONE",
            "FUSION,motion=0.1,presence=0.5,impact=0.4,active=3,stale=0,"
            "offline=0,impact_nodes=2,degraded=0,state=NORMAL,"
            "outcome_episode_id=1,outcome_state=IDLE,outcome_verdict=NONE",
            "FUSION,motion=0.1,presence=0.5,impact=0.4,active=3,stale=0,"
            "offline=0,impact_nodes=2,degraded=0,state=NORMAL,"
            "outcome_episode_id=1.5,outcome_state=VERIFYING,"
            "outcome_verdict=NONE,outcome_reason=COLLECTING",
            "FUSION,motion=0.1,presence=0.5,impact=0.4,active=3,stale=0,"
            "offline=0,impact_nodes=2,degraded=0,state=NORMAL,"
            "outcome_episode_id=1,outcome_state=VERIFYING,"
            "outcome_verdict=FALL_LIKE_OUTCOME,"
            "outcome_reason=PERSISTENT_CHANGE_AND_STILLNESS",
            "FUSION,motion=0.1,presence=0.5,impact=0.4,active=3,stale=0,"
            "offline=0,impact_nodes=2,degraded=0,state=NORMAL,"
            "outcome_episode_id=0,outcome_state=IDLE,"
            "outcome_verdict=NONE,outcome_reason=COLLECTING",
            "EVENT,schema=1,event=OUTCOME_START,episode_id=1,device_ms=100,"
            "baseline_presence=0.5,baseline_samples=20.5",
            "EVENT,schema=1,event=OUTCOME_END,episode_id=1,device_ms=100,"
            "outcome=FALL_LIKE_OUTCOME,reason=NO_PERSISTENT_CHANGE,"
            "duration_ms=10000,baseline_presence=0.5,baseline_samples=20,"
            "post_presence_avg=0.7,presence_delta=0.2,low_motion_ratio=1.0,"
            "healthy_ratio=1.0",
            "EVENT,schema=1,event=OUTCOME_END,episode_id=1,device_ms=100,"
            "outcome=RECOVERED_OR_UNCHANGED,reason=NO_PERSISTENT_CHANGE,"
            "duration_ms=10000,baseline_presence=0.5,baseline_samples=20,"
            "post_presence_avg=0.5,presence_delta=0.0,low_motion_ratio=1.1,"
            "healthy_ratio=1.0",
            "EVENT,schema=1,event=OUTCOME_START,episode_id=4294967296,"
            "device_ms=100,baseline_presence=0.5,baseline_samples=20",
            "EVENT,schema=1,event=OUTCOME_END,episode_id=1,device_ms=100,"
            "outcome=RECOVERED_OR_UNCHANGED,reason=NO_PERSISTENT_CHANGE,"
            "duration_ms=10000,baseline_presence=0.2,baseline_samples=20,"
            "post_presence_avg=0.8,presence_delta=-0.6,low_motion_ratio=0.5,"
            "healthy_ratio=1.0",
            "EVENT,schema=1,event=OUTCOME_END,episode_id=1,device_ms=100,"
            "outcome=INSUFFICIENT_EVIDENCE,reason=BASELINE_NOT_READY,"
            "duration_ms=10000,baseline_presence=0.5,baseline_samples=20,"
            "post_presence_avg=0.5,presence_delta=0.0,low_motion_ratio=0.5,"
            "healthy_ratio=1.0",
            "EVENT,schema=1,event=LOCAL_CHANGE_START,local_id=1,node=0,"
            "device_ms=100,baseline_presence=0.2,baseline_samples=50",
            "EVENT,schema=1,event=LOCAL_CHANGE_START,local_id=1,node=4,"
            "device_ms=100,baseline_presence=0.2,baseline_samples=50",
            "EVENT,schema=1,event=LOCAL_CHANGE_START,local_id=1,node=1.5,"
            "device_ms=100,baseline_presence=0.2,baseline_samples=50",
            "EVENT,schema=1,event=LOCAL_CHANGE_START,local_id=1,node=3,"
            "device_ms=100,baseline_presence=0.2",
            "EVENT,schema=1,event=LOCAL_CHANGE_END,local_id=1,node=3,"
            "device_ms=11000,outcome=LOCAL_PERSISTENT_CHANGE,"
            "reason=PERSISTENT_NODE_CHANGE_AND_STILLNESS,duration_ms=10000,"
            "baseline_presence=0.2,baseline_samples=50,post_presence_avg=1.0,"
            "presence_delta=0.8,low_motion_ratio=1.0,healthy_ratio=1.0",
            "EVENT,schema=1,event=LOCAL_CHANGE_END,local_id=1,node=3,"
            "device_ms=11000,outcome=LOCAL_PERSISTENT_CHANGE,"
            "reason=NO_PERSISTENT_CHANGE,duration_ms=10000,"
            "baseline_presence=0.2,baseline_samples=50,post_presence_avg=1.0,"
            "presence_delta=0.8,persistent_ratio=1.0,low_motion_ratio=1.0,"
            "healthy_ratio=1.0",
            "EVENT,schema=1,event=LOCAL_CHANGE_END,local_id=1,node=3,"
            "device_ms=11000,outcome=LOCAL_PERSISTENT_CHANGE,"
            "reason=PERSISTENT_NODE_CHANGE_AND_STILLNESS,duration_ms=10000,"
            "baseline_presence=0.2,baseline_samples=50,post_presence_avg=1e999,"
            "presence_delta=0.8,persistent_ratio=1.0,low_motion_ratio=1.0,"
            "healthy_ratio=1.0",
            "FUSION,motion=0.1,presence=0.5,impact=0.4,active=3,stale=0,"
            "offline=0,impact_nodes=2,degraded=0,state=NORMAL,"
            "local_id=1,local_state=VERIFYING,local_node=3,"
            "local_verdict=NONE",
            "FUSION,motion=0.1,presence=0.5,impact=0.4,active=3,stale=0,"
            "offline=0,impact_nodes=2,degraded=0,state=NORMAL,"
            "local_id=0,local_state=VERIFYING,local_node=3,"
            "local_verdict=NONE,local_reason=COLLECTING",
            "FUSION,motion=0.1,presence=0.5,impact=0.4,active=3,stale=0,"
            "offline=0,impact_nodes=2,degraded=0,state=NORMAL,"
            "local_id=1,local_state=VERIFYING,local_node=0,"
            "local_verdict=NONE,local_reason=COLLECTING",
            "FUSION,motion=0.1,presence=0.5,impact=0.4,active=3,stale=0,"
            "offline=0,impact_nodes=2,degraded=0,state=NORMAL,"
            "local_id=0,local_state=IDLE,local_node=0,"
            "local_verdict=NONE,local_reason=COLLECTING",
            "FUSION,motion=0.1,presence=0.5,impact=0.4,active=3,stale=0,"
            "offline=0,impact_nodes=2,degraded=0,state=NORMAL,"
            "local_id=1,local_state=IDLE,local_node=3,"
            "local_verdict=LOCAL_PERSISTENT_CHANGE,"
            "local_reason=NO_PERSISTENT_CHANGE",
        ]

        for line in malformed_lines:
            with self.subTest(line=line):
                self.assertIsNone(parse_line(line))

    def test_converts_integer_and_float_forms_but_preserves_other_strings(self):
        event = parse_line(
            "FEATURE,node=-2,motion=-0.50,presence=0.25,impact=0.75,baseline=0.10,"
            "positive=+3,exponent=1e3,leading=001,status=ready"
        )

        self.assertEqual(event["node"], -2)
        self.assertEqual(event["positive"], 3)
        self.assertEqual(event["motion"], -0.5)
        self.assertEqual(event["exponent"], 1000.0)
        self.assertEqual(event["leading"], 1)
        self.assertEqual(event["status"], "ready")

    def test_rejects_non_finite_and_unconvertible_numbers(self):
        self.assertIsNone(
            parse_line(
                "FEATURE,node=1,motion=1e999,presence=0.5,impact=0.0,baseline=0.1"
            )
        )
        self.assertIsNone(
            parse_line(
                "FEATURE,node="
                + "9" * 5000
                + ",motion=0.1,presence=0.5,impact=0.0,baseline=0.1"
            )
        )


class JsonlAndSummaryTests(unittest.TestCase):
    def test_write_jsonl_adds_timestamp_flushes_and_does_not_mutate_event(self):
        output = FlushTrackingStringIO()
        event = {"type": "HEALTH", "node": 1}

        write_jsonl(output, event, "2026-06-11T12:34:56.789Z")

        self.assertTrue(output.getvalue().endswith("\n"))
        self.assertEqual(
            json.loads(output.getvalue()),
            {
                "type": "HEALTH",
                "node": 1,
                "host_timestamp": "2026-06-11T12:34:56.789Z",
            },
        )
        self.assertEqual(event, {"type": "HEALTH", "node": 1})
        self.assertEqual(output.flush_count, 1)

    def test_formats_all_event_counts_in_stable_order(self):
        self.assertEqual(
            format_summary({"FEATURE": 2}),
            "HEALTH=0 FEATURE=2 CALIBRATION=0 FUSION=0 EVENT=0",
        )

    def test_formats_utc_timestamp(self):
        instant = datetime(2026, 6, 11, 12, 34, 56, 789123, tzinfo=timezone.utc)

        self.assertEqual(utc_timestamp(instant), "2026-06-11T12:34:56.789Z")


class CaptureTests(unittest.TestCase):
    def test_capture_writes_structured_lines_and_reports_each_second(self):
        serial_port = FakeSerial(
            [
                b"HEALTH,role=receiver,node=1,csi_pps=98,loss=0.02,quality=0.91,overflows=0\r\n",
                b"I (123) wifi: started\r\n",
                b"FEATURE,node=1,motion=0.25,presence=0.50,impact=0.00,baseline=0.10\r\n",
            ]
        )
        output = io.StringIO()
        monotonic_values = iter([0.0, 0.2, 1.1, 2.1])
        timestamps = iter(
            [
                "2026-06-11T12:34:56.000Z",
                "2026-06-11T12:34:58.000Z",
            ]
        )
        summaries = []

        with self.assertRaises(KeyboardInterrupt):
            capture(
                serial_port,
                output,
                monotonic=lambda: next(monotonic_values),
                timestamp=lambda: next(timestamps),
                report=summaries.append,
            )

        records = [json.loads(line) for line in output.getvalue().splitlines()]
        self.assertEqual([record["type"] for record in records], ["HEALTH", "FEATURE"])
        self.assertEqual(
            [record["host_timestamp"] for record in records],
            [
                "2026-06-11T12:34:56.000Z",
                "2026-06-11T12:34:58.000Z",
            ],
        )
        self.assertEqual(
            summaries,
            [
                "HEALTH=1 FEATURE=0 CALIBRATION=0 FUSION=0 EVENT=0",
                "HEALTH=0 FEATURE=1 CALIBRATION=0 FUSION=0 EVENT=0",
            ],
        )

    def test_capture_writes_raw_log_and_stops_after_duration(self):
        serial_port = FakeSerial(
            [
                b"I (123) wifi: started\r\n",
                b"HEALTH,role=receiver,node=1,csi_pps=98,loss=0.02,quality=0.91,overflows=0\r\n",
                b"Guru Meditation Error\r\n",
            ]
        )
        output = io.StringIO()
        raw_output = FlushTrackingBytesIO()
        monotonic_values = iter([0.0, 0.2, 0.5, 1.1])

        capture(
            serial_port,
            output,
            raw_output=raw_output,
            duration=1.0,
            monotonic=lambda: next(monotonic_values),
            timestamp=lambda: "2026-06-11T12:34:56.000Z",
            report=lambda _summary: None,
        )

        self.assertEqual(
            raw_output.getvalue(),
            b"I (123) wifi: started\r\n"
            b"HEALTH,role=receiver,node=1,csi_pps=98,loss=0.02,quality=0.91,overflows=0\r\n"
            b"Guru Meditation Error\r\n",
        )
        self.assertEqual(raw_output.flush_count, 3)
        self.assertEqual(len(output.getvalue().splitlines()), 1)

    def test_capture_does_not_parse_partial_line(self):
        serial_port = FakeSerial(
            [
                b"HEALTH,role=receiver,node=1,csi_pps=98,",
                b"loss=0.02,quality=0.91,overflows=0\r\n",
            ]
        )
        output = io.StringIO()
        raw_output = io.BytesIO()

        with self.assertRaises(KeyboardInterrupt):
            capture(serial_port, output, raw_output=raw_output)

        records = [json.loads(line) for line in output.getvalue().splitlines()]
        self.assertEqual(len(records), 1)
        self.assertEqual(records[0]["csi_pps"], 98)
        self.assertEqual(
            raw_output.getvalue(),
            b"HEALTH,role=receiver,node=1,csi_pps=98,"
            b"loss=0.02,quality=0.91,overflows=0\r\n",
        )

    def test_capture_preserves_raw_bytes_exactly(self):
        raw_bytes = b"\xffGuru Meditation\r\n"
        serial_port = FakeSerial([raw_bytes])
        raw_output = io.BytesIO()

        with self.assertRaises(KeyboardInterrupt):
            capture(serial_port, io.StringIO(), raw_output=raw_output)

        self.assertEqual(raw_output.getvalue(), raw_bytes)

    def test_module_import_does_not_import_pyserial(self):
        self.assertNotIn("serial", vars(capture_serial))

    def test_cli_baud_rate_is_921600(self):
        self.assertEqual(BAUD_RATE, 921600)

    def test_serial_control_lines_are_disabled_before_open(self):
        serial_module = mock.Mock()
        serial_port = mock.Mock()
        serial_module.Serial.return_value = serial_port

        result = open_serial_port(serial_module, "COM1")

        serial_module.Serial.assert_called_once_with(
            port=None, baudrate=BAUD_RATE, timeout=1
        )
        self.assertIs(result, serial_port)
        self.assertIs(serial_port.dtr, False)
        self.assertIs(serial_port.rts, False)
        self.assertEqual(serial_port.port, "COM1")
        serial_port.open.assert_called_once_with()

    def test_cli_reports_serial_error_without_traceback(self):
        stderr = io.StringIO()
        serial_module = FakeSerialModule()

        with mock.patch.dict(sys.modules, {"serial": serial_module}), mock.patch(
            "sys.stderr", stderr
        ):
            result = main(["--port", "COM1", "--output", "unused.jsonl"])

        self.assertEqual(result, 1)
        self.assertIn("serial error: disconnected", stderr.getvalue())

    def test_cli_rejects_non_finite_duration(self):
        for duration in ("nan", "inf"):
            with self.subTest(duration=duration), mock.patch(
                "sys.stderr", io.StringIO()
            ), self.assertRaises(SystemExit):
                main(["--port", "COM1", "--output", "unused.jsonl", "--duration", duration])

    def test_output_paths_are_validated_before_creation(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output = root / "capture.jsonl"
            raw_output = root / "capture.log"

            output.write_text("existing", encoding="utf-8")
            with self.assertRaises(FileExistsError):
                validate_output_paths(output, raw_output)
            self.assertFalse(raw_output.exists())

            with self.assertRaises(ValueError):
                validate_output_paths(raw_output, raw_output)
            self.assertFalse(raw_output.exists())


class FlushTrackingStringIO(io.StringIO):
    def __init__(self):
        super().__init__()
        self.flush_count = 0

    def flush(self):
        self.flush_count += 1
        super().flush()


class FlushTrackingBytesIO(io.BytesIO):
    def __init__(self):
        super().__init__()
        self.flush_count = 0

    def flush(self):
        self.flush_count += 1
        super().flush()


class FakeSerial:
    def __init__(self, lines):
        self.lines = iter(lines)

    def readline(self):
        try:
            return next(self.lines)
        except StopIteration:
            raise KeyboardInterrupt


class FakeSerialException(Exception):
    pass


class FakeSerialModule:
    SerialException = FakeSerialException

    @staticmethod
    def Serial(*_args, **_kwargs):
        raise FakeSerialException("disconnected")


if __name__ == "__main__":
    unittest.main()
