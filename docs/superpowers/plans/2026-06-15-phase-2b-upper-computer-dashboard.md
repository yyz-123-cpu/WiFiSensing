# Phase 2B Upper-Computer Dashboard Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Deliver a Raspberry Pi/computer-hosted browser dashboard that records or replays COM3 evidence and presents the frozen desktop scene as a truthful qualitative spatial response instrument.

**Architecture:** A focused `dashboard` Python package reuses the existing strict serial parser, normalizes records into a versioned browser contract, reduces them into a current snapshot, and serves static assets plus WebSocket updates through `aiohttp`. Native HTML/CSS/JavaScript renders the approved scientific-instrument interface; completed verdicts always come from ESP32 event records.

**Tech Stack:** Python 3.13, `aiohttp`, `pyserial`, Python `unittest`, native HTML/CSS/JavaScript, Canvas 2D, protocol-v1 JSONL captures.

---

## File Structure

Create:

- `dashboard/__init__.py`: package marker.
- `dashboard/protocol.py`: raw-record normalization and envelope contract.
- `dashboard/state.py`: current snapshot, verdict mapping, staleness, and bounded histories.
- `dashboard/sources.py`: serial/replay sources and JSONL recording.
- `dashboard/server.py`: `aiohttp` HTTP/WebSocket application and CLI.
- `dashboard/static/index.html`: approved instrument-layout structure.
- `dashboard/static/styles.css`: restrained scientific-instrument visual system.
- `dashboard/static/app.js`: socket client, state rendering, Canvas plots, and replay controls.
- `tests/python/test_dashboard_protocol.py`: normalization tests.
- `tests/python/test_dashboard_state.py`: reducer and verdict tests.
- `tests/python/test_dashboard_sources.py`: source/recording/replay tests.
- `tests/python/test_dashboard_server.py`: HTTP, snapshot, and WebSocket tests.
- `docs/bringup/phase-2b-dashboard-demo-report.md`: verification and launch instructions.

Keep `tools/capture_serial.py` unchanged unless a real compatibility defect is
found. It remains the strict source-record parser imported by
`dashboard.protocol`.

### Task 1: Lock The Browser Data Contract

**Files:**
- Create: `dashboard/__init__.py`
- Create: `dashboard/protocol.py`
- Create: `tests/python/test_dashboard_protocol.py`

- [ ] **Step 1: Write failing normalization tests**

Cover `HEALTH`, `FUSION`, `EVENT`, unknown extra fields, missing
`host_timestamp`, malformed text, and records read from existing JSONL.
Require envelopes shaped like:

```python
{
    "schema": 1,
    "kind": "fusion",
    "source": "replay",
    "received_at_ms": 1781523000000,
    "device_ms": None,
    "data": {"motion": 0.15, "presence": 0.75}
}
```

Also require `normalize_line()` to call `tools.capture_serial.parse_line()` so
dashboard acceptance never becomes looser than capture acceptance.

- [ ] **Step 2: Run the focused tests and verify RED**

Run:

```powershell
python -m unittest tests.python.test_dashboard_protocol -v
```

Expected: import fails because `dashboard.protocol` does not exist.

- [ ] **Step 3: Implement the contract**

Expose:

```python
def envelope(record: dict, *, source: str, received_at_ms: int) -> dict: ...
def normalize_line(line: str, *, source: str, received_at_ms: int) -> dict | None: ...
def normalize_jsonl_record(record: dict, *, source: str, received_at_ms: int) -> dict | None: ...
```

Map raw `type` values to lowercase `kind`, preserve unknown fields inside
`data`, remove `host_timestamp` from `data`, and derive `device_ms` only when
present. Reject unsupported record types and invalid source names.

- [ ] **Step 4: Run focused and existing parser tests**

Run:

```powershell
python -m unittest tests.python.test_dashboard_protocol tests.python.test_capture_serial -v
```

Expected: all tests pass.

- [ ] **Step 5: Commit**

```powershell
git add dashboard tests/python/test_dashboard_protocol.py
git commit -m "feat: define dashboard data contract"
```

### Task 2: Build The Truthful Dashboard State Model

**Files:**
- Create: `dashboard/state.py`
- Create: `tests/python/test_dashboard_state.py`

- [ ] **Step 1: Write failing reducer tests**

Test these exact rules:

- a healthy stream with no event displays `环境稳定`;
- elevated fused motion may display `检测到人员活动`;
- only `LOCAL_CHANGE_END` with `LOCAL_PERSISTENT_CHANGE` displays
  `检测到局部状态改变`;
- only `OUTCOME_END` with `FALL_LIKE_OUTCOME` displays `疑似跌倒事件`;
- stale evidence displays `感知数据不可用`;
- unhealthy or stale receiver nodes have `map_weight=0`;
- histories retain at most 300 samples and events retain at most 100 entries;
- node coordinates match the frozen Phase 2A scene.

- [ ] **Step 2: Run the focused tests and verify RED**

Run:

```powershell
python -m unittest tests.python.test_dashboard_state -v
```

Expected: import fails because `dashboard.state` does not exist.

- [ ] **Step 3: Implement the reducer**

Expose:

```python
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

class DashboardState:
    def apply(self, message: dict) -> None: ...
    def snapshot(self, now_ms: int) -> dict: ...
```

Keep raw engineering names in the snapshot. Use a three-second sensing-data
stale interval. Prefer completed ESP32 verdicts over transient activity until
a reset/new baseline clears them; never manufacture a completed verdict from
numeric thresholds.

- [ ] **Step 4: Run focused and complete Python tests**

Run:

```powershell
python -m unittest tests.python.test_dashboard_state -v
python -m unittest discover -s tests/python -v
```

Expected: all tests pass.

- [ ] **Step 5: Commit**

```powershell
git add dashboard/state.py tests/python/test_dashboard_state.py
git commit -m "feat: add dashboard state reducer"
```

### Task 3: Add Recording, Replay, And Serial Sources

**Files:**
- Create: `dashboard/sources.py`
- Create: `tests/python/test_dashboard_sources.py`

- [ ] **Step 1: Write failing source tests**

Use fake clocks, fake serial objects, and temporary JSONL files to prove:

- replay preserves record order and supports `0.5`, `1`, `2`, and `4` speeds;
- pause/resume does not skip records;
- corrupt JSONL increments diagnostics and continues;
- recording appends one normalized envelope per line and flushes;
- serial source normalizes valid lines, counts malformed lines, and publishes
  `connected`, `reconnecting`, and `stopped` source states;
- reconnect delay is bounded and serial DTR/RTS remain disabled.

- [ ] **Step 2: Run the focused tests and verify RED**

Run:

```powershell
python -m unittest tests.python.test_dashboard_sources -v
```

Expected: import fails because `dashboard.sources` does not exist.

- [ ] **Step 3: Implement isolated source classes**

Expose:

```python
class JsonlRecorder:
    def write(self, message: dict) -> None: ...

class ReplaySource:
    async def run(self, publish) -> None: ...
    def pause(self) -> None: ...
    def resume(self) -> None: ...
    def set_speed(self, speed: float) -> None: ...

class SerialSource:
    async def run(self, publish) -> None: ...
```

Run blocking serial reads through `asyncio.to_thread`. Emit `source_state`
messages through the same publisher used for evidence. Preserve live operation
when recording fails, but emit a diagnostic message.

- [ ] **Step 4: Run focused and complete Python tests**

Run:

```powershell
python -m unittest tests.python.test_dashboard_sources -v
python -m unittest discover -s tests/python -v
```

Expected: all tests pass.

- [ ] **Step 5: Commit**

```powershell
git add dashboard/sources.py tests/python/test_dashboard_sources.py
git commit -m "feat: add dashboard serial and replay sources"
```

### Task 4: Serve Snapshots And Live WebSocket Updates

**Files:**
- Create: `dashboard/server.py`
- Create: `tests/python/test_dashboard_server.py`

- [ ] **Step 1: Write failing service tests**

Using `aiohttp.test_utils`, verify:

- `GET /` returns the dashboard shell;
- `GET /api/snapshot` returns schema 1 and current state;
- `GET /ws` sends a snapshot immediately and then published records;
- dead sockets are removed without stopping publication;
- replay control accepts only `pause`, `resume`, and valid speeds;
- CLI requires exactly one source: `--port COM3` or `--replay capture.jsonl`.

- [ ] **Step 2: Run the focused tests and verify RED**

Run:

```powershell
python -m unittest tests.python.test_dashboard_server -v
```

Expected: import fails because `dashboard.server` does not exist.

- [ ] **Step 3: Implement the application**

Expose:

```python
def create_app(*, source, recorder=None, clock_ms=None) -> web.Application: ...
def main(argv=None) -> int: ...
```

Serve `dashboard/static`, update `DashboardState` before broadcasting each
message, and return the stale-aware snapshot using the injected clock.
Default to `127.0.0.1:8765`; allow `--host 0.0.0.0` for Raspberry Pi LAN
demonstration. Default serial baud remains 921600.

- [ ] **Step 4: Run focused and complete Python tests**

Run:

```powershell
python -m unittest tests.python.test_dashboard_server -v
python -m unittest discover -s tests/python -v
```

Expected: all tests pass.

- [ ] **Step 5: Commit**

```powershell
git add dashboard/server.py tests/python/test_dashboard_server.py
git commit -m "feat: serve dashboard snapshots and live updates"
```

### Task 5: Implement The Approved Scientific-Instrument Interface

**Files:**
- Create: `dashboard/static/index.html`
- Create: `dashboard/static/styles.css`
- Create: `dashboard/static/app.js`

- [ ] **Step 1: Build the semantic shell**

Use visible Chinese labels and stable element IDs for:

- title/connection toolbar;
- device/layer tree;
- `空间响应强度（定性）` scene canvas;
- current verdict and engineering evidence;
- event log;
- fused and per-node trace canvases;
- status bar and replay controls.

The first viewport must not use hero text, glowing effects, rounded card
grids, or ornamental animation.

- [ ] **Step 2: Implement browser state and rendering**

Connect to `/ws`, fetch `/api/snapshot` after reconnect, and render all values
from server messages. Use Canvas 2D inverse-distance weighting only for the
qualitative scene field:

```javascript
weight = node.map_weight / Math.max(distanceSquared, 25);
response = weightedSum / totalWeight;
```

Do not draw silhouettes or object outlines. Mark unavailable nodes and fade
the field when the source is stale.

- [ ] **Step 3: Add plots, event selection, and responsive behavior**

Draw bounded trace histories with event markers. Selecting an event highlights
its node/region and corresponding marker. At narrow widths, stack the device
tree and evidence panel below the scene without hiding verdict or source
status.

- [ ] **Step 4: Run all automated tests and start replay demo**

Run:

```powershell
python -m unittest discover -s tests/python -v
python -m dashboard.server --replay captures/phase2a-local-gated-bottle-final-COM3-20260615-190614.jsonl --host 127.0.0.1 --port-http 8765
```

Expected: tests pass and `http://127.0.0.1:8765/` loads a replay-labeled
instrument dashboard.

- [ ] **Step 5: Verify in the in-app browser**

Check desktop and narrow layouts, spatial-map disclaimer, stale styling,
event-log selection, replay controls, and browser refresh recovery. Fix any
visible layout or console defects.

- [ ] **Step 6: Commit**

```powershell
git add dashboard/static
git commit -m "feat: add spatial sensing instrument dashboard"
```

### Task 6: Verify Existing Captures And Record Demo Proof

**Files:**
- Create: `docs/bringup/phase-2b-dashboard-demo-report.md`
- Modify: `docs/handoffs/current-context.md`
- Modify: `progress.md`

- [ ] **Step 1: Run complete automated verification**

Run:

```powershell
python -m unittest discover -s tests/python -v
ctest --test-dir build/host --output-on-failure
git diff --check
```

Expected: all tests pass and no whitespace errors appear.

- [ ] **Step 2: Replay the three accepted Phase 2A scenarios**

Replay:

- upright: `captures/phase2a-local-gated-upright-final-COM3-20260615-190316.jsonl`;
- hand wave: `captures/phase2a-local-gated-wave-final-COM3-20260615-190508.jsonl`;
- bottle fall: `captures/phase2a-local-gated-bottle-final-COM3-20260615-190614.jsonl`.

Record the observed verdict, node states, and event highlighting. Upright must
remain stable; wave may show activity but no completed event; bottle fall must
show the ESP32 local persistent-change verdict and affected node.

- [ ] **Step 3: Test failure behavior**

Verify browser refresh, stale-data transition, malformed replay record,
pause/resume, and one server restart. Confirm no stale completed verdict is
presented as current sensing data after loss.

- [ ] **Step 4: Document launch and evidence**

Document Windows and Raspberry Pi launch commands, dependency installation,
tested captures, screenshots, limitations, and the later live-COM3 acceptance
procedure. Explicitly retain the qualitative-map disclaimer.

- [ ] **Step 5: Commit**

```powershell
git add docs/bringup/phase-2b-dashboard-demo-report.md docs/handoffs/current-context.md progress.md
git commit -m "docs: record phase 2b dashboard demo proof"
```

