"use strict";

const ui = {
  clock: document.querySelector("#clock"),
  sourceState: document.querySelector("#source-state"),
  sourceDetail: document.querySelector("#source-detail"),
  audienceVerdict: document.querySelector("#audience-verdict"),
  engineeringVerdict: document.querySelector("#engineering-verdict"),
  verdict: document.querySelector("#verdict"),
  nodeList: document.querySelector("#node-list"),
  activeNodes: document.querySelector("#active-nodes"),
  motion: document.querySelector("#motion-value"),
  impact: document.querySelector("#impact-value"),
  presence: document.querySelector("#presence-value"),
  fusionState: document.querySelector("#fusion-state"),
  evidence: document.querySelector("#selected-evidence"),
  eventLog: document.querySelector("#event-log"),
  scene: document.querySelector("#scene-canvas"),
  fusionTrace: document.querySelector("#fusion-trace"),
  nodeTrace: document.querySelector("#node-trace"),
  statusSource: document.querySelector("#status-source"),
  statusAge: document.querySelector("#status-age"),
  statusDiagnostics: document.querySelector("#status-diagnostics"),
  statusVerdict: document.querySelector("#status-verdict"),
  pause: document.querySelector("#replay-pause"),
  resume: document.querySelector("#replay-resume"),
  speed: document.querySelector("#replay-speed"),
};

let snapshot = null;
let socket = null;
let reconnectTimer = null;
let selectedEventIndex = 0;

const colors = {
  grid: "#697174",
  text: "#aab0b2",
  good: "#aebd72",
  warn: "#c2a15e",
  hot: "#c97860",
  blue: "#7194a3",
  quiet: "#687174",
};

const spatialBaselineMinimumSamples = 80;
const spatialBaselineExcludeRecent = 30;
const spatialBaselineWindow = 120;

function number(value) {
  return typeof value === "number" && Number.isFinite(value) ? value : null;
}

function fixed(value, places = 2) {
  const parsed = number(value);
  return parsed === null ? "--" : parsed.toFixed(places);
}

function median(values) {
  const sorted = values.filter((value) => number(value) !== null).sort((a, b) => a - b);
  if (!sorted.length) return null;
  const middle = Math.floor(sorted.length / 2);
  return sorted.length % 2 ? sorted[middle] : (sorted[middle - 1] + sorted[middle]) / 2;
}

function relativeSpatialResponse(node) {
  const history = snapshot?.histories?.nodes?.[String(node.node)] || [];
  if (history.length < spatialBaselineMinimumSamples) return null;
  const baselineEnd = Math.max(0, history.length - spatialBaselineExcludeRecent);
  const baselineStart = Math.max(0, baselineEnd - spatialBaselineWindow);
  const baseline = median(history.slice(baselineStart, baselineEnd).map((row) => row.presence));
  const presence = number(node.response?.presence);
  const motion = number(node.response?.motion);
  const impact = number(node.response?.impact);
  if (baseline === null || presence === null || motion === null || impact === null) return null;
  const presenceDelta = Math.max(0, presence - baseline);
  return Math.max(0, Math.min(1, presenceDelta * 3.5 + motion * 0.55 + impact * 0.20 - 0.22));
}

function resizeCanvas(canvas) {
  const ratio = window.devicePixelRatio || 1;
  const width = Math.max(1, Math.floor(canvas.clientWidth * ratio));
  const height = Math.max(1, Math.floor(canvas.clientHeight * ratio));
  if (canvas.width !== width || canvas.height !== height) {
    canvas.width = width;
    canvas.height = height;
  }
  const context = canvas.getContext("2d");
  context.setTransform(ratio, 0, 0, ratio, 0, 0);
  return context;
}

function scenePoint(device, width, height) {
  return {
    x: 22 + (device.x / 60) * (width - 44),
    y: 27 + (device.y / 50) * (height - 50),
  };
}

function drawScene() {
  if (!snapshot) return;
  const ctx = resizeCanvas(ui.scene);
  const width = ui.scene.clientWidth;
  const height = ui.scene.clientHeight;
  ctx.clearRect(0, 0, width, height);

  const nodes = Object.values(snapshot.nodes || {});
  if (!snapshot.source?.stale) {
    const image = ctx.createImageData(Math.max(1, Math.floor(width / 3)), Math.max(1, Math.floor(height / 3)));
    for (let py = 0; py < image.height; py += 1) {
      for (let px = 0; px < image.width; px += 1) {
        let weighted = 0;
        let weightTotal = 0;
        for (const node of nodes) {
          const weight = number(node.map_weight) || 0;
          const response = relativeSpatialResponse(node);
          if (weight <= 0 || response === null) continue;
          const point = scenePoint(node, width, height);
          const heatX = (point.x / width) * image.width;
          const heatY = (point.y / height) * image.height;
          const distanceSquared = (px - heatX) ** 2 + (py - heatY) ** 2;
          const localWeight = weight / Math.max(distanceSquared, 25);
          weighted += response * localWeight;
          weightTotal += localWeight;
        }
        const value = weightTotal > 0 ? Math.max(0, Math.min(1, weighted / weightTotal)) : 0;
        const index = (py * image.width + px) * 4;
        image.data[index] = 115 + value * 90;
        image.data[index + 1] = 102 - value * 20;
        image.data[index + 2] = 68 - value * 20;
        image.data[index + 3] = weightTotal > 0 ? 18 + value * 75 : 0;
      }
    }
    const buffer = document.createElement("canvas");
    buffer.width = image.width;
    buffer.height = image.height;
    buffer.getContext("2d").putImageData(image, 0, 0);
    ctx.imageSmoothingEnabled = true;
    ctx.drawImage(buffer, 0, 0, width, height);
  }

  drawSceneGrid(ctx, width, height);
  drawDevice(ctx, snapshot.scene?.coordinator || { x: 30, y: 6 }, "TX", true, width, height);
  for (const node of nodes) {
    drawDevice(ctx, node, `N${node.node}`, node.available, width, height);
  }

  const highlighted = snapshot.verdict_node || snapshot.fusion?.local_node || snapshot.events?.[selectedEventIndex]?.node;
  if (highlighted && snapshot.nodes?.[String(highlighted)]) {
    const point = scenePoint(snapshot.nodes[String(highlighted)], width, height);
    ctx.strokeStyle = colors.hot;
    ctx.lineWidth = 1;
    ctx.strokeRect(point.x - 19, point.y - 19, 38, 38);
    ctx.fillStyle = colors.hot;
    ctx.font = "10px Consolas";
    ctx.fillText(`事件关联 N${highlighted}`, point.x + 24, point.y - 10);
  }
}

function drawSceneGrid(ctx, width, height) {
  ctx.strokeStyle = "rgba(120, 130, 133, .28)";
  ctx.lineWidth = 1;
  ctx.setLineDash([4, 5]);
  for (const x of [width / 3, (width * 2) / 3]) {
    ctx.beginPath();
    ctx.moveTo(x, 24);
    ctx.lineTo(x, height - 16);
    ctx.stroke();
  }
  ctx.setLineDash([]);
  ctx.fillStyle = colors.quiet;
  ctx.font = "9px Consolas";
  ctx.fillText("0 cm", 6, height - 6);
  ctx.fillText("60 cm", width - 38, height - 6);
}

function drawDevice(ctx, device, label, available, width, height) {
  const point = scenePoint(device, width, height);
  ctx.fillStyle = available ? "#242a20" : "#25292a";
  ctx.strokeStyle = available ? colors.good : colors.quiet;
  ctx.lineWidth = 1;
  ctx.fillRect(point.x - 12, point.y - 9, 24, 18);
  ctx.strokeRect(point.x - 12, point.y - 9, 24, 18);
  ctx.fillStyle = available ? colors.good : colors.text;
  ctx.font = "9px Consolas";
  ctx.textAlign = "center";
  ctx.fillText(label, point.x, point.y + 3);
  ctx.textAlign = "left";
}

function drawTrace(canvas, series, markerMs = null, rangeStartMs = null, rangeEndMs = null) {
  const ctx = resizeCanvas(canvas);
  const width = canvas.clientWidth;
  const height = canvas.clientHeight;
  ctx.clearRect(0, 0, width, height);
  ctx.strokeStyle = "rgba(120, 130, 133, .2)";
  for (let row = 1; row < 4; row += 1) {
    ctx.beginPath();
    ctx.moveTo(0, (height * row) / 4);
    ctx.lineTo(width, (height * row) / 4);
    ctx.stroke();
  }
  for (const item of series) {
    const values = item.values || [];
    if (values.length < 2) continue;
    ctx.strokeStyle = item.color;
    ctx.lineWidth = 1;
    ctx.beginPath();
    values.forEach((value, index) => {
      const x = (index / Math.max(values.length - 1, 1)) * width;
      const y = height - Math.max(0, Math.min(1, value || 0)) * (height - 8) - 4;
      if (index === 0) ctx.moveTo(x, y);
      else ctx.lineTo(x, y);
    });
    ctx.stroke();
  }
  if (
    markerMs !== null
    && rangeStartMs !== null
    && rangeEndMs !== null
    && rangeEndMs > rangeStartMs
    && markerMs >= rangeStartMs
    && markerMs <= rangeEndMs
  ) {
    const x = ((markerMs - rangeStartMs) / (rangeEndMs - rangeStartMs)) * width;
    ctx.strokeStyle = colors.hot;
    ctx.setLineDash([3, 3]);
    ctx.beginPath();
    ctx.moveTo(x, 0);
    ctx.lineTo(x, height);
    ctx.stroke();
    ctx.setLineDash([]);
  }
}

function renderTraces() {
  const fusion = snapshot?.histories?.fusion || [];
  const eventMs = number(snapshot?.events?.[selectedEventIndex]?.received_at_ms);
  const rangeStartMs = number(fusion[0]?.received_at_ms);
  const rangeEndMs = number(fusion[fusion.length - 1]?.received_at_ms);
  drawTrace(ui.fusionTrace, [
    { color: colors.good, values: fusion.map((row) => row.motion) },
    { color: colors.hot, values: fusion.map((row) => row.impact) },
    { color: colors.blue, values: fusion.map((row) => row.presence) },
  ], eventMs, rangeStartMs, rangeEndMs);
  const nodes = snapshot?.histories?.nodes || {};
  drawTrace(ui.nodeTrace, [
    { color: colors.quiet, values: (nodes["1"] || []).map((row) => row.presence) },
    { color: colors.warn, values: (nodes["2"] || []).map((row) => row.presence) },
    { color: colors.blue, values: (nodes["3"] || []).map((row) => row.presence) },
  ], eventMs, rangeStartMs, rangeEndMs);
}

function renderNodes() {
  for (const row of ui.nodeList.querySelectorAll("li")) {
    const node = snapshot?.nodes?.[row.dataset.node];
    row.className = node?.available || node?.transport_active ? "online" : node?.health?.quality ? "degraded" : "";
    const label = row.querySelector("b");
    label.textContent = node?.available
      ? `在线  Q=${fixed(node.health.quality)}  P=${fixed(node.response.presence)}`
      : node?.transport_active
        ? "链路在线 / 无逐节点遥测"
      : node?.health?.quality
        ? `不可用于插值  Q=${fixed(node.health.quality)}`
        : "无数据";
  }
}

function renderEvidence(event) {
  if (!event) {
    ui.evidence.innerHTML = "<div><dt>事件</dt><dd>尚未选择</dd></div>";
    return;
  }
  const preferred = ["event", "outcome", "reason", "node", "device_ms", "presence_delta", "persistent_ratio", "low_motion_ratio", "healthy_ratio"];
  const rows = preferred
    .filter((key) => event[key] !== undefined)
    .map((key) => `<div><dt>${escapeHtml(key)}</dt><dd>${escapeHtml(String(event[key]))}</dd></div>`)
    .join("");
  ui.evidence.innerHTML = rows || "<div><dt>事件</dt><dd>无可显示字段</dd></div>";
}

function renderEvents() {
  const events = snapshot?.events || [];
  if (!events.length) {
    ui.eventLog.innerHTML = '<li class="empty">暂无 ESP32 事件</li>';
    renderEvidence(null);
    return;
  }
  selectedEventIndex = Math.min(selectedEventIndex, events.length - 1);
  ui.eventLog.innerHTML = events.map((event, index) => {
    const alert = ["LOCAL_PERSISTENT_CHANGE", "FALL_LIKE_OUTCOME"].includes(event.outcome);
    return `<li data-index="${index}" class="${alert ? "alert " : ""}${index === selectedEventIndex ? "selected" : ""}">
      ${escapeHtml(event.event || "EVENT")} · ${escapeHtml(event.outcome || event.verdict || "")}
      ${event.node ? ` · N${event.node}` : ""}
    </li>`;
  }).join("");
  renderEvidence(events[selectedEventIndex]);
}

function render() {
  if (!snapshot) return;
  const fusion = snapshot.fusion || {};
  const stale = Boolean(snapshot.source?.stale);
  ui.audienceVerdict.textContent = snapshot.audience_verdict || "感知数据不可用";
  ui.engineeringVerdict.textContent = snapshot.engineering_verdict || "NONE";
  ui.verdict.className = `verdict ${stale ? "unavailable" : snapshot.engineering_verdict === "NONE" ? "stable" : snapshot.engineering_verdict === "ACTIVITY" ? "activity" : "alert"}`;
  ui.activeNodes.textContent = `${fusion.active ?? 0} / 3`;
  ui.motion.textContent = fixed(fusion.motion);
  ui.impact.textContent = fixed(fusion.impact);
  ui.presence.textContent = fixed(fusion.presence);
  ui.fusionState.textContent = fusion.state || "--";

  const state = snapshot.source?.state || "stopped";
  const mode = snapshot.source?.mode || snapshot.source?.source || "--";
  ui.sourceState.textContent = stale ? "数据不可用" : state;
  ui.sourceDetail.textContent = `${mode} · ${stale ? "数据已过期" : "数据有效"}`;
  ui.statusSource.textContent = `数据源：${mode} / ${state}`;
  ui.statusAge.textContent = `数据年龄：${snapshot.source?.data_age_ms ?? "--"} ms`;
  const malformed = snapshot.diagnostics?.malformed ?? snapshot.diagnostics?.malformed_lines ?? 0;
  const recordingErrors = snapshot.diagnostics?.recording_errors ?? 0;
  ui.statusDiagnostics.textContent = recordingErrors
    ? `异常记录：${malformed} / 录制错误：${recordingErrors}`
    : `异常记录：${malformed}`;
  ui.statusVerdict.textContent = snapshot.audience_verdict;

  const isReplay = mode === "replay";
  document.querySelectorAll(".replay-only").forEach((control) => { control.hidden = !isReplay; });
  renderNodes();
  renderEvents();
  drawScene();
  renderTraces();
}

function escapeHtml(value) {
  const span = document.createElement("span");
  span.textContent = value;
  return span.innerHTML;
}

async function fetchSnapshot() {
  try {
    const response = await fetch("/api/snapshot", { cache: "no-store" });
    if (!response.ok) throw new Error(`HTTP ${response.status}`);
    snapshot = await response.json();
    render();
  } catch (error) {
    ui.sourceDetail.textContent = `快照读取失败：${error.message}`;
  }
}

function connect() {
  clearTimeout(reconnectTimer);
  const scheme = location.protocol === "https:" ? "wss" : "ws";
  socket = new WebSocket(`${scheme}://${location.host}/ws`);
  socket.addEventListener("open", fetchSnapshot);
  socket.addEventListener("message", (event) => {
    const message = JSON.parse(event.data);
    if (message.kind === "snapshot") snapshot = message.data;
    render();
  });
  socket.addEventListener("close", () => {
    ui.sourceDetail.textContent = "连接断开，正在重试";
    reconnectTimer = setTimeout(connect, 1200);
  });
  socket.addEventListener("error", () => socket.close());
}

function replayCommand(action, value) {
  if (socket?.readyState !== WebSocket.OPEN) return;
  socket.send(JSON.stringify({ action, value }));
}

ui.eventLog.addEventListener("click", (event) => {
  const row = event.target.closest("li[data-index]");
  if (!row) return;
  selectedEventIndex = Number(row.dataset.index);
  renderEvents();
  drawScene();
});
ui.pause.addEventListener("click", () => replayCommand("pause"));
ui.resume.addEventListener("click", () => replayCommand("resume"));
ui.speed.addEventListener("change", () => replayCommand("speed", Number(ui.speed.value)));
window.addEventListener("resize", () => { drawScene(); renderTraces(); });
setInterval(() => { ui.clock.textContent = new Date().toLocaleTimeString("zh-CN", { hour12: false }); }, 1000);
connect();
