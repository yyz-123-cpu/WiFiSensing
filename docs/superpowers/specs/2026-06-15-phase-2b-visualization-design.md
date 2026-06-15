# Phase 2B Upper-Computer Visualization Design

Date: 2026-06-15

## Goal

Build a competition-demo dashboard that turns the coordinator's explainable
Wi-Fi sensing outputs into a clear spatial overview, live evidence traces, and
an auditable event history. The first delivery runs on a computer or Raspberry
Pi 5 and consumes COM3 serial output without changing the ESP32-S3's role as
the source of all official judgments.

The dashboard must make the sensing effect visible without claiming that
qualitative link responses are a photograph, radar image, or reconstructed
human silhouette.

## Scope

Phase 2B includes:

- live COM3 serial ingestion at 921600 baud;
- parsing and normalizing `HEALTH`, `FUSION`, and `EVENT` records;
- a browser dashboard for the frozen four-board desktop scene;
- a qualitative spatial response map derived from receiver-node responses;
- Chinese audience-facing verdicts with engineering evidence nearby;
- automatic JSONL recording and historical JSONL replay;
- connection, stale-data, malformed-record, and node-health handling;
- tests for parsing, state reduction, replay, and browser-visible behavior.

Phase 2B does not include:

- moving the core event judgment from ESP32 to the upper computer;
- CSI-based physical imaging, localization claims, or entity silhouettes;
- remote cloud accounts, databases, or Internet-dependent services;
- embedding the dashboard into ESP32 flash;
- changing sensing thresholds solely to improve the visualization.

The lightweight ESP32-hosted dashboard is a later, separately designed
delivery after this upper-computer dashboard is accepted.

## User Experience

The visual direction is a low-saturation scientific instrument rather than a
marketing dashboard. It uses square panels, restrained charcoal colors, plain
toolbars, dense but legible tables, and minimal decoration. The interface
defaults to Chinese and avoids oversized hero text, glowing heatmaps, rounded
card grids, and ornamental animations.

The main screen contains:

1. A narrow title and connection toolbar.
2. A left device-and-layer tree showing COM3 and receiver nodes 1-3.
3. A central top-down scene plot fixed to approximately 60 cm by 50 cm.
4. A right evidence panel with the current Chinese verdict and event log.
5. Bottom time-series plots for fused and per-node evidence.
6. A plain status bar showing serial state, data age, recording state, and
   dropped or malformed record counts.

Default audience-facing verdicts are:

| Engineering state | Display verdict |
| --- | --- |
| Healthy stream with no active event | `环境稳定` |
| Elevated motion without a completed event | `检测到人员活动` |
| `LOCAL_PERSISTENT_CHANGE` | `检测到局部状态改变` |
| `FALL_LIKE_OUTCOME` | `疑似跌倒事件` |
| Stale or unavailable evidence | `感知数据不可用` |

The interface always retains the engineering event name, confidence-like
evidence values, node status, and timestamps so a presenter can explain why a
verdict appeared. It never labels an event as a confirmed human fall.

## Architecture

Use a lightweight local Web architecture:

```text
COM3 / JSONL file
        |
        v
Python ingestion and normalization service
        |
        +---- append raw normalized records to JSONL
        |
        +---- HTTP: static dashboard and current snapshot
        |
        `---- WebSocket: normalized records and connection state
                         |
                         v
                 Browser dashboard
```

The Python service owns serial access, replay timing, normalization, and
recording. The browser owns presentation and short display-history buffers.
The two communicate only through a versioned normalized JSON contract.

Use the Python standard library where practical, plus small established
dependencies for serial and WebSocket/HTTP service behavior. Use native
HTML/CSS/JavaScript for the dashboard so the visual layer remains lightweight
and can later be partially reused for an ESP32-hosted page.

## Components

### Ingestion Service

The service supports two mutually exclusive sources:

- `serial`: read COM3 continuously at 921600 baud and reconnect after failure;
- `replay`: read an existing JSONL capture and emit records according to
  recorded timing, with selectable speed and pause/resume controls.

Every received line is preserved as raw evidence when recording is enabled.
Valid records are normalized and published to connected browsers. Malformed or
unknown records increment counters and are skipped without stopping the
stream.

### Normalized Data Contract

All browser messages use a top-level envelope:

```json
{
  "schema": 1,
  "kind": "fusion",
  "source": "serial",
  "received_at_ms": 1781523000000,
  "device_ms": 123456,
  "data": {}
}
```

Supported `kind` values are:

- `health`: receiver freshness, quality, and availability;
- `fusion`: fused motion, impact, presence, and per-node evidence;
- `event`: exact ESP32 event name and explainable fields;
- `source_state`: connected, reconnecting, replaying, paused, or stopped;
- `diagnostic`: malformed-line, unknown-record, and drop counters.

Fields absent from older captures remain absent or become `null`; they are not
silently fabricated. Unknown fields are preserved so later firmware additions
remain inspectable.

### Dashboard State

The browser reduces normalized messages into one current state:

- source connection and latest-data age;
- latest health and evidence for each receiver node;
- latest fused evidence and official ESP32 verdict;
- current audience-facing verdict;
- recent event log;
- bounded time-series history for live plots.

The browser does not infer a completed fall or persistent change. It may show
`检测到人员活动` while fused motion is elevated, but all completed event verdicts
must originate from an ESP32 `EVENT` record.

### Spatial Response Map

The scene plot uses the frozen coordinates from
`docs/bringup/phase-2a-desktop-scene-v1.md`:

| Device | Position |
| --- | --- |
| COM3 coordinator | `(30, 6) cm` |
| Node 3 / COM8 | `(15, 25) cm` |
| Node 2 / COM5 | `(46, 18) cm` |
| Node 1 / COM4 | `(38, 38) cm` |

Each receiver contributes its current normalized response at its fixed
position. The browser interpolates these sparse values across the scene for a
smooth qualitative contour field. Unhealthy or stale nodes do not contribute,
and the map visibly marks them unavailable.

The plot title and legend explicitly say `空间响应强度（定性）`. A persistent
local-change event highlights the affected node and nearby region; it does not
draw an object outline or claim exact coordinates.

### Evidence Plots And Event Log

The default plots show a bounded recent window containing:

- fused motion, impact, and presence;
- per-node presence or response;
- node health/quality transitions;
- event markers aligned with the trace timestamp.

The event log shows the Chinese verdict, exact ESP32 event/outcome, affected
node when available, device time, host time, and key evidence fields. Selecting
an event focuses its corresponding plot marker and spatial region.

## Data Flow

1. The service opens COM3 or a replay file.
2. A line parser classifies and parses the record without changing its
   engineering meaning.
3. The service timestamps the record, appends it to the active recording, and
   publishes a normalized envelope.
4. The browser updates current device state and bounded plot histories.
5. The spatial renderer uses only current healthy per-node responses.
6. An `EVENT` record updates the official verdict and event log.
7. If no valid sensing record arrives within the stale interval, the browser
   displays `感知数据不可用` and fades the spatial field.

## Failure Handling

- Serial-open failure enters `reconnecting` and retries with bounded delay.
- Serial disconnect preserves the last state but marks it stale; it never
  continues presenting the last verdict as current.
- Malformed, partial, or non-UTF-8 lines are counted and skipped.
- Unknown record types remain visible in diagnostics but cannot change the
  audience verdict.
- A stale or unhealthy node is removed from interpolation and marked in the
  device tree and scene plot.
- Browser refresh obtains a current snapshot before consuming live updates.
- Recording errors are shown prominently while live visualization continues.
- Replay never writes back to serial and is visually labeled `历史回放`.

## Testing Strategy

### Automated Tests

Parser tests cover representative `HEALTH`, `FUSION`, and `EVENT` lines,
optional fields, unknown fields, malformed lines, and non-UTF-8 input.

State-reducer tests prove:

- stale data becomes unavailable;
- an unhealthy node is excluded from the response map;
- transient motion may show activity but cannot create a completed event;
- only ESP32 event records create persistent-change or fall-like verdicts;
- bounded histories do not grow without limit;
- replay and serial sources produce the same normalized contract.

Service tests prove serial reconnect state transitions, recording output,
snapshot behavior, WebSocket publication, and replay timing controls.

Browser tests prove the approved instrument layout renders, the qualitative
map label is visible, node and source failures are visible, and event
selection links the log to plots and spatial highlighting.

### Acceptance

Use existing Phase 2A captures to demonstrate:

1. Static upright scene: `环境稳定`, no false completed event.
2. Hand wave: visible transient response and `检测到人员活动`, no persistent or
   fall-like verdict.
3. Bottle fall: node 2 region highlighted, event evidence visible, and
   `检测到局部状态改变` shown from the recorded ESP32 event.

Then run a live four-board desktop demonstration on COM3. The accepted demo
must survive a browser refresh and one deliberate serial disconnect/reconnect,
continue recording, clearly distinguish stale data, and reproduce the same
three scenario outcomes.

## Delivery Order

1. Lock parser fixtures and normalized contract from current captures.
2. Build and test ingestion, recording, snapshot, and replay behavior.
3. Build the approved scientific-instrument dashboard shell.
4. Add live device state, traces, event log, and qualitative spatial map.
5. Verify against existing captures.
6. Complete live COM3 and Raspberry Pi 5 acceptance.

