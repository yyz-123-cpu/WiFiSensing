# Explainable Event Episode Design

- Date: 2026-06-13
- Status: approved for implementation
- Parent design: `2026-06-06-wifi-sensing-safety-system-design.md`

## Goal

Add a coordinator-side event episode tracker that uses the existing protocol v1
motion and impact scores to describe short disturbances before the fall state
machine acts on them. The tracker must provide an explainable distinction
between sustained motion such as a hand wave and an impact-like event such as a
bottle push-over.

## Scope

This increment:

- keeps the one-transmitter, three-receiver topology;
- keeps protocol v1 unchanged;
- exposes active-node motion and impact scores in the fusion snapshot;
- groups related motion and impact observations into bounded event episodes;
- records event duration, peak ordering, and per-node motion-to-impact ratios;
- classifies only clear sustained-motion episodes and clear impact-like
  episodes, leaving ambiguous episodes as unknown;
- prints compact structured episode diagnostics for later dashboard replay.

This increment does not:

- claim medical-grade fall detection;
- use raw CSI or cross-node phase alignment;
- add machine learning;
- change receiver firmware or the radio protocol;
- make thresholds final from the current one-sample-per-class diagnostics.

## Episode Lifecycle

The coordinator evaluates one observation every 100 ms.

An episode begins when either:

- fused motion reaches `0.20`; or
- at least two active nodes report impact scores at or above `0.40`.

While active, the tracker records:

- start and last-active timestamps;
- fused motion and impact peaks and their timestamps;
- longest continuous active-motion duration;
- maximum motion and impact score for each active node;
- maximum impact-node consensus.

An episode closes after both motion and impact evidence remain quiet for
`700 ms`, or after a maximum duration of `5000 ms`. Time arithmetic must remain
correct across a 32-bit millisecond wrap.

## Classification

The first implementation deliberately uses conservative verdicts:

- `SUSTAINED_MOTION`: impact consensus occurred, but the fused motion peak
  preceded the fused impact peak by at least `300 ms`.
- `IMPACT_LIKE`: impact consensus occurred, the impact peak did not follow the
  motion peak, and the median active-node peak motion-to-impact ratio is at
  least `0.55`.
- `UNKNOWN`: all other completed episodes.

The tracker reports evidence, not certainty. The current fall detector remains
unchanged in this increment; a later, separately tested change may use only
`IMPACT_LIKE` episodes to begin post-impact verification after repeated local
samples establish suitable thresholds.

## Structured Diagnostics

The coordinator keeps the existing `FUSION` line backward compatible and adds
device time, the current episode ID and state, and the verdict produced on the
completion bucket:

```text
FUSION,...,state=NORMAL,device_ms=123500,episode_id=7,episode=ACTIVE,verdict=NONE,reason=COLLECTING
```

The coordinator emits an explicit start record before the first tagged fusion
bucket:

```text
EVENT,schema=1,event=EPISODE_START,episode_id=7,device_ms=123400,trigger=MOTION
```

When the episode completes, the coordinator emits an end record with the
classification evidence and per-node peaks:

```text
EVENT,schema=1,event=EPISODE_END,episode_id=7,device_ms=126500,close_reason=QUIET,verdict=SUSTAINED_MOTION,reason=MOTION_PEAK_BEFORE_IMPACT,duration_ms=3100,motion_peak=0.32,impact_peak=0.79,peak_delta_ms=-600,motion_duration_ms=2800,node_ratio_median=0.37,impact_nodes_peak=3,node1_motion_peak=0.67,node1_impact_peak=1.00,node2_motion_peak=0.20,node2_impact_peak=1.00,node3_motion_peak=0.23,node3_impact_peak=0.63
```

These fields are sufficient for a later dashboard to show an event timeline,
classification reason, and deterministic replay without uploading raw CSI.
JSONL file order is authoritative for records with the same `device_ms`. Old
captures without episode fields remain valid unannotated fusion timelines.

## Acceptance

- Existing host tests remain green.
- New host tests prove null safety, quiet behavior, time wrap, bounded episode
  completion, hand-wave-shaped rejection evidence, and bottle-fall-shaped
  impact evidence.
- Strict host builds pass with `-Wall -Wextra -Werror -pedantic`.
- Coordinator firmware builds without changing the receiver image or v1
  feature packet.
