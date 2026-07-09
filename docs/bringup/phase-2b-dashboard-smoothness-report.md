# Phase 2B Dashboard Smoothness Report

Date: 2026-06-16

## Problem

During longer live runs, the dashboard could appear to stop moving or become
visibly sluggish even while the serial data source remained connected.

## Root Cause

The server-side payload was already bounded to 240 history samples for browser
snapshots, so the most likely bottleneck was not unbounded JSON size.

The frontend scene renderer recalculated each node's relative spatial response
inside the heatmap pixel loop. `relativeSpatialResponse()` slices history and
computes a median, so one scene draw could repeat the same history work many
thousands of times.

The WebSocket message handler also rendered immediately for every incoming
snapshot, which can stack avoidable main-thread work when the browser is busy.

## Fix

- Precompute `spatialResponsesByNode(nodes)` once per scene draw.
- Read the precomputed response inside the heatmap pixel loop.
- Add `scheduleRender()` so WebSocket snapshots are coalesced through
  `requestAnimationFrame`.
- Rate-limit heavy canvas redraws with `visualRenderIntervalMs = 500`.
- Avoid rebuilding the event list when the event signature and selection have
  not changed.

## Verification

- `python -m unittest tests.python.test_dashboard_frontend_static`: passed.
- `python -m unittest discover tests/python`: `91/91` passed.
- `node --check dashboard/static/app.js`: passed.
- Browser reload on `http://127.0.0.1:8765/`: no console errors.
- Live page remained connected:
  - source: `serial / connected`
  - detail: `serial · 数据有效`
  - demo phase: `基线稳定，等待动作`
  - verdict: `环境稳定`

## Demo Guidance

Reload the dashboard page once after deploying this frontend change. The live
service does not need to be restarted for static file changes, but a reload is
required for the browser to load the new JavaScript.
