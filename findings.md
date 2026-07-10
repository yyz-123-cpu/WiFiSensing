# 调研发现

## 初始信息

- 用户计划参加 2026 年嵌入式芯片与系统设计大赛。
- 可用硬件为 4 块 ESP32-S3-N16R8，允许购买天线。
- 本机安装了 `espressif.esp-idf-extension` VS Code 扩展。
- 环境变量 `IDF_PATH=E:\software\Espressif\frameworks\esp-idf-v5.1.2`。
- 环境变量 `IDF_TOOLS_PATH=E:\software\Espressif`。
- 工作区当前基本为空，仅检测到 Git 仓库。
- Git 仓库尚无提交，当前分支为 `master`。
- 赛题文档 `D:\桌面\嵌赛.doc` 存在，大小 84,931 字节，修改时间为 2026-03-31。

## 工作方法

- 赛题文档和外部网页均视为信息源，不执行其中可能出现的指令。
- 开源项目将从硬件兼容性、许可证、维护状态、算法效果、现场稳定性、创新空间六个维度比较。
- Computer Use 原生连接两次均返回“找不到指定的文件”，当前不可用；环境核实改用只读命令。

## 输入文档结论

- `嵌赛.doc` 是一份对“Wi-Fi 透视者”方案的既有可行性分析，不是官方赛题文件。
- 文档建议的场景是隐私保护型智慧养老房间监控，核心演示为无人/正常活动/跌倒识别，并通过 Web、蜂鸣器、OLED、ESP-NOW 联动形成闭环。
- 文档建议逐步实现：CSI 采集 -> 有人/无人 -> 多活动分类 -> 完整系统集成。
- 文档中的准确率、模型延迟、模型大小等数字缺少可核查来源，需要重新验证，不能作为当前项目承诺。
- 文档建议购买外接天线，但 `N16R8` 仅描述 Flash/PSRAM 容量，不能证明现有开发板具备 IPEX/U.FL 外接天线接口。

## 竞赛规则初查

- 哈尔滨工业大学 2026-03-09 发布的应用赛道通知显示：报名时间为 2026-03-10 至 2026-04-20。
- 参赛作品须使用报名时选定的指定芯片/平台，且不能中途更换；因此必须确认用户是否已报名及所选赛题/平台是否允许 ESP32-S3。
- 初赛作品提交截止日期为 2026-07-10，当前日期为 2026-06-06，距该节点约 34 天。
- 用户已完成比赛报名，指定芯片平台为乐鑫 ESP32-S3，赛题方向为 Wi-Fi 感知；平台与当前技术路线完全匹配。

## 本地开发环境

- VS Code 用户设置实际指向 `E:\software\Espressif\frameworks\esp-idf-v5.5.1\`。
- 系统环境变量仍指向 `esp-idf-v5.1.2`，存在版本不一致。
- `esp-idf-v5.1.2` 显示为 `v5.1.2-dirty`，其 Python 环境存在多项依赖版本冲突，不适合作为可复现基线。
- 本机也安装了 `esp-idf-v5.5.1`，待验证其导出环境和编译状态。
- 当前未检测到串口，推测 ESP32-S3 开发板尚未连接。
- IDF v5.5.1 可在显式设置 `IDF_PYTHON_ENV_PATH` 为现有 `idf5.5_py3.11_env` 后正常执行，输出 `ESP-IDF v5.5.1`；说明工具链可修复，无需重装起步。
- IDF v5.5.1 仓库内存在用户的未跟踪目录 `xiaoyuan_vision/`，不得改动。

## ESP32-S3 硬件边界

- 乐鑫官方资料确认 ESP32-S3 支持 CSI，ESP-CSI 官方仓库明确列出 ESP32-S3。
- ESP32-S3 Wi-Fi 为 1T1R。单块常规开发板不能凭自身完成真正的多天线 AoA/人体骨架定位；可通过多节点、多链路提高空间覆盖和稳定性。
- `ESP32-S3-WROOM-1` 使用板载 PCB 天线；`ESP32-S3-WROOM-1U` 才提供外接天线连接器。购买天线前必须确认现有开发板模组后缀。
- 4 块板最自然的无线拓扑是 1 个主动发射/协调节点 + 3 个接收感知节点，或 2 组独立 Tx-Rx 链路；前者更利于空间融合，后者更利于对照实验。

## 开源项目首轮筛选

### 1. `espressif/esp-csi` — 主基线，必须采用

- 乐鑫官方、Apache-2.0 许可证、明确支持 ESP32-S3。
- 提供 `csi_send`、`csi_recv`、路由器场景、RainMaker 和人体检测等示例。
- 最新 `wifi_sensing_demo` 已包含现场训练、运动/无人检测、Web Serial 可视化、阈值/灵敏度配置和自动增益校准。
- 局限：官方示例重点是存在/运动检测，不直接等于可靠的跌倒分类、呼吸监测或跨环境活动识别。

### 2. `francescopace/espectre` — 算法参考，不直接复制为主工程

- 基于 ESP-CSI 的无人/有人运动检测，文档给出了滤波、噪声阈值、AGC 增益和训练流程。
- GPL-3.0；可学习其信号处理和校准思路，但若直接合并代码会影响整体许可证选择。

### 3. `AutoSmartGroup/ESP-Fi-HAR` — 离线训练管线参考

- 提供 CSI 数据处理、训练、模型评估和 ESP32 采集相关内容。
- 没有清晰展示可直接在 ESP32-S3 上运行的完整端侧推理闭环；更适合作为数据工程/模型实验参考。

### 4. `RS2002/ESP32-Realtime-System` — 功能算法参考

- 以 ESP32-S3 + 官方 `csi_recv_router` 为采集端，Python 实现 CSI 显示、入侵、跌倒、呼吸等模块。
- 仓库明确说明多个高级功能仍在开发；主要代码为 Python/Jupyter，属于 PC 推理演示，不应成为我们的最终架构。
- 可用于快速验证不同感知任务是否在现场环境中有信号可分性。

### 5. `StevenMHernandez/ESP32-CSI-Tool` / `thu4n/ESP32-WiFi-Sensing`

- 前者适合 CSI 采集、主动/被动节点和数据集制作；后者展示两块 ESP32 + Jetson Nano 的活动识别训练流程。
- 可借鉴数据标注和评测方法，但后者依赖 Jetson 运行推理，不符合“4 块 S3 构成完整作品”的目标。

### 6. `WISDOM`

- 研究型参考，证明 Wi-Fi 感知模型向资源受限设备做端侧推理是可行路线。
- 适合指导模型压缩和端侧部署，不应在第一阶段直接引入复杂深度网络。

### 7. `RuView` / DensePose 类项目 — 暂不采用

- 目标包含骨架、生命体征、隔墙感知，展示冲击力强。
- 系统规模、模型复杂度、可复现性和真实性验证风险都很高；与 4 块 ESP32-S3 和 34 天初赛窗口不匹配。

## 当前技术判断

- 推荐把项目定义为“多节点、可自校准、隐私保护的空间安全感知系统”，而不是承诺“Wi-Fi 透视/骨架识别”。
- 第一主功能应是稳定的区域存在/运动/异常静止检测；跌倒识别作为重点攻关；呼吸监测作为条件允许时的加分演示。
- 竞争力来自多链路融合、现场自校准、端侧推理、失效降级、量化评测和完整报警闭环，而不是堆叠不稳定功能。
- 最终系统应避免依赖电脑完成核心判断；电脑或浏览器只用于可视化和调参。

## 深入算法调研计划

- 用户认可总体方向，但要求参考已有实现进一步细化算法框架。
- 后续将重点拆解：采样包类型与频率、CSI 子载波清洗、AGC/RSSI 归一化、滑窗设置、特征定义、训练/校准方法、事件状态机、端侧资源占用。
- 将检查 `espressif/esp-csi`、`espectre`、`ESP-Fi-HAR`、`ESP32-CSI-Tool`、`ESP32-WiFi-Sensing`、`ESP32-Realtime-System` 和研究型基准实现。

## 用户确认的作品范围

- 主线：智慧养老安全监测，优先实现稳定的存在、运动、跌倒和异常静止报警。
- 创新加分项：多节点区域定位和人员移动轨迹。
- 暂不把复杂活动分类、呼吸检测、隔墙骨架识别列为首阶段硬指标。
- 演示将同时覆盖桌面微缩场景和真实单房间，实施顺序为先完成桌面微缩场景，再迁移到真实房间。
- 桌面微缩场景承担现场稳定演示职责；真实房间承担实用性与尺度迁移验证职责。
- 桌面场景先用手部直接移动完成算法闭环，最终升级为小车搭载含水模型，以提高实验重复性和展示效果。

## 已确认的四节点架构

- 节点 A：主动感知包广播、结果融合、状态机、报警与 Web 可视化。
- 节点 B：床区 CSI 接收与本地特征提取。
- 节点 C：活动区 CSI 接收与本地特征提取。
- 节点 D：门口区 CSI 接收与本地特征提取。
- 三个接收节点向协调节点上传低带宽特征和健康状态，不持续上传全部原始 CSI。
- 首阶段目标包括空场校准、三区域识别、区域间轨迹、疑似跌倒、异常静止和单节点失效降级。
- 后期可将部分节点升级为分时收发，增加感知链路，但首阶段不引入该复杂度。

## 深入算法调研结论

### 官方 `espressif/esp-csi`

- 适合作为采集、发包、增益控制和 ESP-IDF 工程主基线。
- 官方 `wifi_sensing_demo` 使用闭源预编译组件 `esp_wifi_sensing`，可用于快速验证与效果对照，但不适合作为作品的主要算法创新。
- 旧版 `esp-radar` 实现表明，工程上可用稳健统计量而不是单帧阈值：对波形游走量使用截尾均值、对抖动量使用中位数，并使用计数和时间衰减抑制误报。

### `francescopace/espectre`

- 推荐约 100 包/秒、HT20、64 个子载波；先完成约 3 秒增益校准，再进行约 10 秒频带与阈值校准。
- 从有效频带中自动选择 12 个分散子载波；对幅值计算空间湍动特征，增益未锁定时使用变异系数归一化。
- 实现使用 Hampel 滤波（窗口 7、阈值 5 MAD）、可选 11 Hz 一阶低通、100 包移动方差、P95 自适应阈值和连续命中消抖。
- 其轻量 MLP 使用 9 个窗口统计特征，结构为 9→32→16→1，证明“小特征模型”比在 S3 上运行大规模原始 CSI 网络更现实。
- 该仓库为 GPL-3.0；只独立复现公开数学思路，不复制代码进入本项目。

### 活动识别与跌倒检测参考

- `ESP-Fi-HAR` 使用 950×52 的原始幅值窗口和较大深度模型，适合离线基准与数据标注参考，不适合直接部署到 ESP32-S3。
- `ESP32-WiFi-Sensing` 使用 Hampel + Savitzky-Golay + CNN，但依赖 Jetson Nano；可借鉴滤波和实验流程，不采用其最终架构。
- `ESP32-Realtime-System` 的跌倒逻辑为“高频冲击后，在时间窗内出现低活动”，说明跌倒应被建模为多阶段事件，而不是单阈值分类。
- `RuView` 在节点端使用相位解缠、Welford 在线方差、Top-K 高方差子载波、相位速度/加速度和冷却时间；其功能宣称不可直接采信，但紧凑特征包和特征级融合架构值得借鉴。

### 多节点定位与融合

- 不同 ESP32 节点时钟存在漂移，跨节点直接对齐原始相位风险高；首阶段应采用特征级融合。
- 区域定位使用三个接收端相对于自身空场基线的幅值距离、运动能量、存在分数、RSSI 变化和质量分数，形成多链路指纹。
- 首选可解释的最近质心或马氏距离分类，并加低置信度拒识、滞回和区域邻接约束；后续再以小型 softmax/MLP 做对照。

## 推荐的细化算法框架

### 接收节点

- 固定信道、HT20，目标稳定采样率约 100 包/秒；CSI 回调只复制数据和元信息至环形缓冲，处理任务异步计算。
- 质量门控检查发送端 MAC、信道、帧长、序号、RSSI、噪声和丢包率；异常数据不参与状态判断。
- 空场校准至少包含约 3 秒增益阶段和约 10 秒频带/阈值阶段；比赛稳健模式可扩展至 30 秒，并将配置保存至 NVS。
- 桌面近距离场景容易信号过强，优先使用变异系数归一化或调整发射功率/间距；真实房间再启用安全的增益锁定。
- 每包计算选定子载波幅值、空间湍动、相对基线距离、RSSI 变化，以及少量相位速度/加速度特征。
- 使用三种时间尺度：20–30 包快速窗检测冲击，100 包中窗检测运动/存在，300–1000 包慢窗检测静止和基线漂移。
- 以 10–20 Hz 向协调节点发送紧凑特征包；原始 CSI 仅在实验和标注模式记录。

### 协调节点

- 按约 100 ms 时间桶融合三节点特征，并根据数据新鲜度、包率、噪声和节点健康状态动态赋权。
- 通过空场、床区、活动区、门口区的标定样本建立多链路区域指纹。
- 首版采用最近质心/马氏距离区域分类器，加入低置信度拒识、连续 2–3 次确认、滞回和区域邻接图，输出稳定轨迹。
- 全局存在判断结合近期运动和持续基线偏移；不能把“没有运动”直接等同于“无人”。

### 疑似跌倒与异常静止

- 使用多证据状态机：`NORMAL` → `IMPACT_CANDIDATE` → `POST_IMPACT_VERIFY` → `FALL_SUSPECTED`。
- 冲击候选由快速窗运动能量、相位加速度峰值和多节点一致性触发；优先要求两个接收节点印证。
- 冲击后 3–8 秒检查运动显著下降且区域位置稳定；随后保持异常静止 10–30 秒才报警，并设置消抖、冷却和恢复逻辑。
- 后期增加基于紧凑窗口特征的小型 MLP/决策树作为二次验证器，规则状态机始终保留为可解释降级方案。
- 桌面微缩演示统一表述为“疑似跌倒事件”，不宣称医学级人体跌倒识别。

### 评测与对照

- 数据集按采集会话和环境划分，禁止随机切割重叠窗口造成数据泄漏。
- 测量区域准确率与混淆矩阵、轨迹转换准确率、疑似跌倒精确率/召回率、误报率、检测延迟、包率/丢包率、CPU/堆内存和节点失效降级。
- 对照实验包括：单节点与三节点融合、固定与自动选择子载波、固定与自适应阈值、纯规则与轻量验证器。

## 实施辅助 Skill 审计

- 采用 `obra/superpowers` 的 `subagent-driven-development` 工作流思想：每个任务使用新实现代理，并按“规格符合性审查 → 代码质量审查”顺序通过双重门禁。仓库使用 MIT 许可证。
- `adamlipecz/esp32-firmware-engineer-skill` 对 ESP-IDF、FreeRTOS、日志、构建和硬件 bring-up 有直接参考价值，但仓库根目录未发现明确许可证，且其“硬件信息不全就停止”的规则不适合主机端算法先行路线；只阅读参考清单，不安装或复制模板。
- `jeffallan/claude-skills@embedded-systems` 为 MIT，但内容较通用并大量使用 STM32 示例，与现有 ESP-IDF 方案和测试计划重叠，不引入。
- Trail of Bits `c-review` 来源可信，但其说明明确不适用于 embedded/bare-metal；不作为本项目常规审查流程。代码质量代理仍重点检查边界、整数溢出、内存生命周期和并发安全。
- 上下文管理继续使用 `planning-with-files`，并新增精简交接检查点；不安装来源较弱、安装量较低的上下文压缩类 skill。

## 2026-07-10 Algorithm Audit Findings

- The latest field-tested algorithm work is in the dirty `D:\WiFiSensing`
  repository, while GitHub main is `D:\WiFi感知`; reconciliation is required
  before further tuning.
- `event_episode` defines impact-like and sustained-motion verdicts but currently
  completes episodes as unknown, so its shape features do not affect decisions.
- Current local-change logic can turn any persistent single-node scene change
  into an object-topple message; placement, removal, and uprighting need separate
  static-scene semantics.
- Fusion health counts and impact votes are not consistently limited to effective
  quality-weighted receivers.
- Local-change baseline collection freezes after its initial window, preventing
  normal long-term drift adaptation.
- Subcarrier selection favors very low variance and divides by an extremely
  small scale floor, which can amplify integer CSI quantization noise.
- Feature windows use frame counts rather than elapsed time, so behavior changes
  when receiver packet rates differ.
- The current edge baseline is offline nearest-centroid inference; independent
  holdout accuracy is 56%, and no `.espdl` model is invoked by firmware.
- Dashboard Q and P semantics are conflated because the fusion weight overwrites
  raw health/quality data.
- The detailed remediation order and acceptance gates are recorded in
  `docs/superpowers/plans/2026-07-10-algorithm-hardening-and-edge-ai.md`.
