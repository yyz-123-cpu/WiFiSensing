# 当前实施上下文（精简检查点）

更新日期：2026-06-12

## 当前目标

执行 `docs/superpowers/plans/2026-06-06-phase-1-single-link-csi-foundation.md`，建立可测试的单链路 CSI 基础。

## 当前状态

- 分支：`codex/phase-1-single-link-csi`
- 已确认设计：`docs/superpowers/specs/2026-06-06-wifi-sensing-safety-system-design.md`
- 当前任务：Task 9 已完成并验证；进入 Task 10 双板硬件验收
- 目前没有连接到电脑的串口设备
- ESP-IDF 可用版本：`E:\software\Espressif\frameworks\esp-idf-v5.5.1`
- Python 环境：`E:\software\Espressif\python_env\idf5.5_py3.11_env`
- 主机 C 编译器：`D:\vscode\mingw64\bin\gcc.exe`
- ESP-IDF 在中文工作区路径下会把 `D:\WiFi感知` 错转码为 `D:\WiFi鎰熺煡`；IDF 构建必须通过指向同一仓库的临时 ASCII 路径映射执行。
- 固件构建统一使用真实纯 ASCII detached worktree：`C:\codex-wifi-idf-build`。构建前将它 checkout 到待验证提交，并显式加入 Ninja、CMake、Xtensa 工具路径及 `ESP_ROM_ELF_DIR=E:\software\Espressif\tools\esp-rom-elfs\20241011`。
- ASCII worktree 当前已对齐 `7aac5a8` 且干净。
- 双角色必须使用不同 build 目录和 build-local `sdkconfig`，并显式传入 `sdkconfig.coordinator` / `sdkconfig.receiver`；否则两份固件可能都落到 coordinator。
- 硬件执行清单：`docs/bringup/phase-1-hardware-checklist.md`

## 已完成提交

- `c2187ef`：Task 1 工程脚手架、主机 CTest、ESP-IDF 首次构建；双审查通过。
- `152c753` + `0e4d42c`：Task 2 CSI 帧类型、质量门控、I/Q 幅值转换和边界测试；独立审查发现的奇数长度与极值幅值测试缺口已修复，规格与质量审查通过。
- `1a4b0ef`：Task 3 Welford 在线统计与 Hampel 过滤；host CTest 与 ESP-IDF v5.5.1 完整构建通过，等待下一任务代理独立审查。
- `c84f0d8`：Task 4 空场校准与稳定子载波选择；真实 RED/GREEN、host CTest 和 ESP-IDF v5.5.1 增量构建通过，等待下一任务代理独立审查。
- `f6fdff8`：Task 5 单链路特征流水线；真实 RED/GREEN、严格警告编译、host CTest 和 ESP-IDF v5.5.1 增量构建通过，等待下一任务代理独立审查。Pipeline 结构体 872 字节、无堆分配。
- `c914989`：Task 5 审查修复，拒绝越界校准索引。
- `e3b0115`：Task 5 审查修复，快速窗口保留冲击峰值并计算每帧空间变异系数；最终 Task 5 规格与质量双审查通过。
- `dde5f94`：Task 6 版本化 30 字节特征包、定点量化和 CRC-16/CCITT-FALSE；host CTest 普通/严格构建 2/2 通过，ESP-IDF 强制重新配置后真实编译协议组件。
- `6973a06`：Task 7 固定容量 lock-free SPSC CSI 队列与 ESP-IDF CSI 回调适配器；修复并发覆盖导致 consumer 永久自旋的问题，host CTest 普通/严格构建 3/3 通过，ESP-IDF 强制重新配置后真实编译组件。
- `130a05a`：Task 8 单链路 ESP-NOW coordinator/receiver 运行时；双角色独立构建与审查通过。
- `7aac5a8`：Task 9 串口采集工具、Python 测试和可复现双板 bring-up 清单；最终独立复审无 blocking/important 问题。

## 最新验证

- Python：`python -B -m unittest discover -s tests/python`，20/20 通过。
- Host CTest：普通与严格警告构建均 3/3 通过。
- ESP-IDF v5.5.1 隔离构建：coordinator `0xbba50`，receiver `0xbdd90`。
- 生成角色宏分别为 `CONFIG_SENSING_ROLE_COORDINATOR` 与 `CONFIG_SENSING_ROLE_RECEIVER`。
- coordinator SHA-256：`E4B863C4CBE320EC5D799F60223E734675AB47428E94C4AB50D290661342D9FE`
- receiver SHA-256：`A71DB322E1286F5642DD5446B831B67F51C05E3AEDA46EE6F2A1EC7644752AF6`

## 执行规则

- 每个任务使用独立实现代理，不并行派发会写同一工作区的实现任务。
- 实现代理必须先测试失败，再最小实现，再验证并提交。
- 每个任务提交后先做规格符合性审查，再做代码质量审查；问题修复并复审后才能进入下一任务。
- `.research` 只用于调研，不纳入项目提交。
- 主线程只保留协调信息；重要决定、测试结果和阻塞写入磁盘文件。
- 审查代理若自行遍历导致空转，改为向独立代理提供完整差异与明确审查清单；不得省略审查结论。

## 下一步

连接两块 ESP32-S3，严格执行 `docs/bringup/phase-1-hardware-checklist.md`。当前唯一阻塞是没有检测到串口设备；不要在没有真实采集证据时宣告 Phase 1 完成。
