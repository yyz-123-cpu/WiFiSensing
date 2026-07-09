# Phase 2B Demo Replay Insurance Report

Date: 2026-06-16

## Purpose

This step adds a fallback path for teacher or contest demonstrations. The
normal demo should still use the live COM3 dashboard on `http://127.0.0.1:8765/`.
If the live Wi-Fi link is unstable during a presentation, the dashboard can be
started from a verified JSONL replay clip and still show the complete visual
flow.

## Replay Clip

- Source capture:
  `captures/phase2b-borderline-topple-COM3-20260616-103229.jsonl`
- Generated clip:
  `captures/demo-object-topple-20260616.jsonl`
- Device-time window: `200000 ms` to `276000 ms`
- Records: `2331`
- Events: `51`

The clip contains:

- baseline-stable fusion records with all three nodes active;
- three local-change windows that remain unconfirmed because stillness evidence
  is not yet strong enough;
- a final `LOCAL_CHANGE_END outcome=LOCAL_PERSISTENT_CHANGE
  semantic=OBJECT_TOPPLE` event on Node 2.

## Commands

Build or rebuild the replay clip:

```powershell
python -m tools.build_demo_replay `
  captures\phase2b-borderline-topple-COM3-20260616-103229.jsonl `
  captures\demo-object-topple-20260616.jsonl `
  --start-device-ms 200000 `
  --end-device-ms 276000
```

Start the fallback replay dashboard on a separate port:

```powershell
python -m dashboard.server `
  --replay captures\demo-object-topple-20260616.jsonl `
  --replay-speed 4 `
  --host 127.0.0.1 `
  --port-http 8766
```

Open `http://127.0.0.1:8766/` for the replay dashboard. The live serial
dashboard can remain on `http://127.0.0.1:8765/`.

## Verification

- `python -m unittest discover tests/python`: `89/89` passed.
- `node --check dashboard/static/app.js`: passed.
- Replay service verified on `http://127.0.0.1:8766/api/snapshot`.

Final replay snapshot:

- mode: `replay`
- source state: `stopped`
- stale: `false`
- audience verdict: `检测到物体倒伏`
- engineering verdict: `LOCAL_PERSISTENT_CHANGE`
- demo phase: `N2 物体倒伏已确认`
- detail: `持续变化已通过 10 秒验证；存在变化 0.74，持续比例 1.00，低运动比例 0.85。`

## Demo Use

Primary route:

1. Use the live dashboard at `127.0.0.1:8765`.
2. Reset COM3 with the bottle upright.
3. Wait for stable baseline.
4. Show hand-wave negative behavior.
5. Push the bottle down and wait for `物体倒伏已确认`.

Fallback route:

1. Keep the live page available if it is behaving well.
2. Open the replay page at `127.0.0.1:8766`.
3. Explain that the page is replaying a preserved live capture from the same
   four-board desktop scene.
4. Use the replay controls to pause at `局部变化确认中` or after
   `物体倒伏已确认`.
