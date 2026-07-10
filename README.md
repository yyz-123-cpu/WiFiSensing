# ESP32-S3 Wi-Fi CSI Edge AI Sensing System

基于 ESP32-S3 平台与 Wi-Fi CSI 无线感知的边缘 AI 守护系统。

本项目面向智慧养老、智能家居与隐私保护型室内安全监测，使用四块 ESP32-S3 构建一发三收 Wi-Fi CSI 感知网络，在不使用摄像头和穿戴设备的前提下，通过无线信道扰动识别空间占用、人体活动、局部扰动和疑似倒伏事件。

## 项目特点

- **无摄像头感知**：不采集图像和声音，适合卧室、浴室等隐私敏感场景。
- **一发三收架构**：TX 主节点发送探测帧，N1/N2/N3 三个接收节点采集不同链路 CSI。
- **三链路融合判定**：结合动态基线、节点质量、冲击扰动、静态偏移和链路一致性，降低单节点误报。
- **边缘 AI 路线**：已完成数据集与离线基线工具；ESP-DL 模型导出、固件推理和板端指标仍在实施。
- **可解释 Web UI**：展示节点健康、链路扰动、区域概率、事件时间和报警依据。
- **完整工程闭环**：包含 ESP-IDF 固件、上位机服务、前端界面、工具脚本、测试代码、部署文档和比赛报告。

## 最终场地布局

```text
              TX
              |
        /     |     \
      N3      N1     N2
```

- TX：上方中点，负责发送 Wi-Fi 探测信号。
- N1：下方中点，负责中心链路接收。
- N2：右下角，负责右侧链路接收。
- N3：左下角，负责左侧链路接收。

最终算法采用三链路融合判定，不以某一个节点作为唯一主导。

## 系统架构

```text
ESP32-S3 TX
    |
    | Wi-Fi probe / ESP-NOW
    v
ESP32-S3 RX nodes
    |
    | CSI amplitude / phase features
    v
Filtering + dynamic baseline + node quality
    |
    v
Fusion core + scene memory + unified event verification
    |
    v
Rule-based edge inference / future ESP-DL evidence score
    |
    v
Dashboard Web UI / event report
```

## 目录结构

```text
firmware/      ESP-IDF 固件工程
dashboard/     Python 上位机服务与 Web UI
tools/         采集、回放、数据集整理和边缘模型训练工具
tests/         Host 端 C 测试与 Python 测试
docs/          设计文档、部署方案、阶段报告和展示上下文
```

## 固件代码

固件入口：

```text
firmware/main/app_main.c
```

核心组件：

```text
firmware/components/csi_receiver/
firmware/components/radio_link/
firmware/components/feature_protocol/
firmware/components/feature_ingress/
firmware/components/sensing_core/
firmware/components/fusion_core/
firmware/components/local_change/
firmware/components/fall_detector/
firmware/components/event_episode/
firmware/components/event_outcome/
```

常用配置：

```text
firmware/sdkconfig.coordinator
firmware/sdkconfig.receiver1
firmware/sdkconfig.receiver2
firmware/sdkconfig.receiver3
firmware/sdkconfig.defaults
```

## Dashboard

本地服务入口：

```powershell
python -m dashboard.server --host 127.0.0.1 --port-http 8765
```

回放模式示例：

```powershell
python -m dashboard.server --replay captures/example.jsonl --host 127.0.0.1 --port-http 8765
```

Web UI 默认访问：

```text
http://127.0.0.1:8765/
```

## 边缘 AI

边缘 AI 相关工具：

```text
tools/guided_capture.py
tools/edge_dataset.py
tools/train_edge_baseline.py
```

当前状态：

- 固件已在 ESP32-S3 端侧完成规则特征提取、三链路融合和事件状态判定。
- PC 侧最近质心基线的独立留出集准确率为 56%，能够区分空场，但挥手与倒伏样本仍有明显混淆。
- 仓库目前不包含由固件调用的 `.espdl` 模型，因此不能把目标指标表述为板端实测结果。

计划中的真实部署流程：

1. 采集空场、挥手、横穿、静止、倒伏等样本。
2. 将 CSI 原始信号转换为窗口特征。
3. 在 PC 侧训练轻量活动识别模型。
4. 对模型进行 INT8 量化。
5. 转换为 ESP-DL 可部署格式。
6. 随固件部署到 ESP32-S3。
7. 在独立留出集和 ESP32-S3 实板上测量准确率、延迟、内存和模型体积。

目标指标（尚未实测达成）：

- 活动识别准确率：92.43%
- 端侧推理延迟：232 ms
- 量化模型体积：127 KB

当前实测指标与限制见：

```text
docs/bringup/phase3a-holdout-baseline-report.md
docs/superpowers/plans/2026-07-10-algorithm-hardening-and-edge-ai.md
```

## 测试

Python 测试：

```powershell
python -m pytest tests/python
```

Host 端 C 测试位于：

```text
tests/host/
```

## 报告与展示资料

比赛报告：

```text
docs/report/ESP32S3-WiFi-CSI-edge-ai-report.pdf
```

给其他 agent 或设计工具的项目展示上下文：

```text
docs/project_context/agent-display-context.md
```

## 不包含在仓库中的内容

以下内容不会进入 Git 仓库：

- 构建产物：`build/`、`firmware/build*/`
- 原始采集数据：`captures/`、`*.jsonl`
- 本地缓存：`__pycache__/`、`.pytest_cache/`
- 临时报告检查文件和压缩包

## License

MIT License. See [LICENSE](LICENSE).
