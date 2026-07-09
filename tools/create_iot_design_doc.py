from pathlib import Path

from docx import Document
from docx.enum.table import WD_CELL_VERTICAL_ALIGNMENT, WD_TABLE_ALIGNMENT
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Inches, Pt, RGBColor


TEMPLATE = Path("deliverables/2026-iot-template.docx")
OUT = Path("deliverables/无影守护-设计文档.docx")

TITLE = "无影守护"
SUBTITLE = "基于ESP32-S3的多链路Wi-Fi空间安全感知系统"
KEYWORDS = "Wi-Fi CSI、多节点融合、ESP32-S3、无摄像头感知、数字孪生、疑似跌倒检测"
APPLICATIONS = "智慧养老、智能家居、社区安全、隐私保护型空间监测"


def set_run_font(run, font="宋体", size=None, bold=None, color=None):
    run.font.name = font
    run._element.rPr.rFonts.set(qn("w:eastAsia"), font)
    if size is not None:
        run.font.size = Pt(size)
    if bold is not None:
        run.bold = bold
    if color is not None:
        run.font.color.rgb = RGBColor.from_string(color)


def clear_body(doc):
    body = doc._body._element
    sect_pr = None
    for child in list(body):
        if child.tag == qn("w:sectPr"):
            sect_pr = child
        body.remove(child)
    if sect_pr is not None:
        body.append(sect_pr)


def configure_styles(doc):
    section = doc.sections[0]
    section.top_margin = Inches(1)
    section.bottom_margin = Inches(1)
    section.left_margin = Inches(1)
    section.right_margin = Inches(1)

    normal = doc.styles["Normal"]
    normal.font.name = "宋体"
    normal._element.rPr.rFonts.set(qn("w:eastAsia"), "宋体")
    normal.font.size = Pt(10.5)
    normal.paragraph_format.line_spacing = 1.25
    normal.paragraph_format.space_after = Pt(6)
    normal.paragraph_format.first_line_indent = Pt(21)

    for style_name, size, color, before, after in [
        ("Heading 1", 15, "000000", 14, 8),
        ("Heading 2", 13, "000000", 10, 6),
        ("Heading 3", 11, "434343", 8, 4),
    ]:
        style = doc.styles[style_name]
        style.font.name = "黑体"
        style._element.rPr.rFonts.set(qn("w:eastAsia"), "黑体")
        style.font.size = Pt(size)
        style.font.bold = True
        style.font.color.rgb = RGBColor.from_string(color)
        style.paragraph_format.first_line_indent = None
        style.paragraph_format.space_before = Pt(before)
        style.paragraph_format.space_after = Pt(after)
        style.paragraph_format.line_spacing = 1.2


def p(doc, text="", style=None, align=None, first_line=True):
    para = doc.add_paragraph(style=style)
    if align is not None:
        para.alignment = align
    if not first_line:
        para.paragraph_format.first_line_indent = None
    if text:
        run = para.add_run(text)
        set_run_font(run)
    return para


def h(doc, text, level):
    para = doc.add_paragraph(style=f"Heading {level}")
    para.paragraph_format.first_line_indent = None
    run = para.add_run(text)
    set_run_font(run, font="黑体", bold=True)
    return para


def item(doc, text):
    para = p(doc, text, style="List Paragraph", first_line=False)
    para.paragraph_format.left_indent = Inches(0.25)
    para.paragraph_format.first_line_indent = Inches(-0.1)
    para.paragraph_format.space_after = Pt(3)
    return para


def shade(cell, fill):
    tc_pr = cell._tc.get_or_add_tcPr()
    shd = tc_pr.find(qn("w:shd"))
    if shd is None:
        shd = OxmlElement("w:shd")
        tc_pr.append(shd)
    shd.set(qn("w:fill"), fill)


def margins(cell):
    tc_pr = cell._tc.get_or_add_tcPr()
    tc_mar = tc_pr.first_child_found_in("w:tcMar")
    if tc_mar is None:
        tc_mar = OxmlElement("w:tcMar")
        tc_pr.append(tc_mar)
    for name, value in [("top", 80), ("start", 120), ("bottom", 80), ("end", 120)]:
        node = tc_mar.find(qn(f"w:{name}"))
        if node is None:
            node = OxmlElement(f"w:{name}")
            tc_mar.append(node)
        node.set(qn("w:w"), str(value))
        node.set(qn("w:type"), "dxa")


def borders(table, color="A6A6A6", size="6"):
    tbl_pr = table._tbl.tblPr
    border = tbl_pr.first_child_found_in("w:tblBorders")
    if border is None:
        border = OxmlElement("w:tblBorders")
        tbl_pr.append(border)
    for edge in ["top", "left", "bottom", "right", "insideH", "insideV"]:
        element = border.find(qn(f"w:{edge}"))
        if element is None:
            element = OxmlElement(f"w:{edge}")
            border.append(element)
        element.set(qn("w:val"), "single")
        element.set(qn("w:sz"), size)
        element.set(qn("w:space"), "0")
        element.set(qn("w:color"), color)


def cell_text(cell, text, bold=False, size=9.5):
    cell.text = ""
    para = cell.paragraphs[0]
    para.paragraph_format.space_after = Pt(0)
    run = para.add_run(text)
    set_run_font(run, size=size, bold=bold)
    margins(cell)
    cell.vertical_alignment = WD_CELL_VERTICAL_ALIGNMENT.CENTER


def matrix(doc, headers, rows):
    table = doc.add_table(rows=1, cols=len(headers))
    table.alignment = WD_TABLE_ALIGNMENT.CENTER
    table.autofit = True
    borders(table)
    for index, text in enumerate(headers):
        cell = table.cell(0, index)
        cell_text(cell, text, bold=True, size=10)
        shade(cell, "EDEDED")
    for row in rows:
        cells = table.add_row().cells
        for index, text in enumerate(row):
            cell_text(cells[index], str(text))
    return table


def caption(doc, text):
    para = p(doc, text, align=WD_ALIGN_PARAGRAPH.CENTER, first_line=False)
    for run in para.runs:
        set_run_font(run, size=9)
    para.paragraph_format.space_after = Pt(8)


def info_table(doc):
    rows = [
        ("学校名称：", ""),
        ("团队名称：", ""),
        ("队长：", ""),
        ("队员1：", ""),
        ("队员2：", ""),
        ("队员3：", ""),
        ("指导教师：", ""),
    ]
    table = doc.add_table(rows=len(rows), cols=2)
    table.alignment = WD_TABLE_ALIGNMENT.CENTER
    borders(table, color="BFBFBF")
    for row, (label, value) in enumerate(rows):
        cell_text(table.cell(row, 0), label, bold=True, size=10.5)
        cell_text(table.cell(row, 1), value, size=10.5)
        shade(table.cell(row, 0), "F2F2F2")


def cover(doc):
    para = p(doc, "全国大学生物联网设计竞赛", align=WD_ALIGN_PARAGRAPH.CENTER, first_line=False)
    para.paragraph_format.space_after = Pt(42)
    for run in para.runs:
        set_run_font(run, font="黑体", size=18, bold=True)

    para = p(doc, TITLE, align=WD_ALIGN_PARAGRAPH.CENTER, first_line=False)
    para.paragraph_format.space_after = Pt(10)
    for run in para.runs:
        set_run_font(run, font="黑体", size=28, bold=True)

    para = p(doc, SUBTITLE, align=WD_ALIGN_PARAGRAPH.CENTER, first_line=False)
    para.paragraph_format.space_after = Pt(60)
    for run in para.runs:
        set_run_font(run, size=14)

    para = p(doc, "设计文档", align=WD_ALIGN_PARAGRAPH.CENTER, first_line=False)
    para.paragraph_format.space_after = Pt(80)
    for run in para.runs:
        set_run_font(run, font="黑体", size=20, bold=True)

    p(doc, "全国大学生物联网设计竞赛参赛作品", align=WD_ALIGN_PARAGRAPH.CENTER, first_line=False)
    doc.add_page_break()


def front_matter(doc):
    heading = h(doc, "设计作品名称", 1)
    heading.alignment = WD_ALIGN_PARAGRAPH.CENTER
    title = p(doc, TITLE, align=WD_ALIGN_PARAGRAPH.CENTER, first_line=False)
    for run in title.runs:
        set_run_font(run, font="黑体", size=18, bold=True)
    subtitle = p(doc, SUBTITLE, align=WD_ALIGN_PARAGRAPH.CENTER, first_line=False)
    for run in subtitle.runs:
        set_run_font(run, size=11)
    p(doc, "基础信息（由参赛队提交前填写）", align=WD_ALIGN_PARAGRAPH.CENTER, first_line=False)
    info_table(doc)
    doc.add_page_break()

    h(doc, "摘要", 1)
    abstract = (
        "传统室内安全监测常依赖摄像头、红外或穿戴设备，容易受到隐私顾虑、遮挡、暗光、佩戴依从性等因素影响。"
        "本作品“无影守护”面向智慧养老和隐私保护型空间监测场景，利用四块 ESP32-S3 构建一发三收的 Wi-Fi CSI 感知网络，"
        "在不采集图像、不要求用户佩戴设备的前提下，从无线信道扰动中识别空间占用、运动区域、移动轨迹以及“快速冲击后持续静止”的疑似跌倒事件。"
        "系统采用固定信道 CSI 采集、接收节点本地质量门控和窗口特征提取、协调节点多节点特征级融合与事件状态机相结合的架构。"
        "通过现场自动校准、相对基线建模、短时扰动过滤和事件片段判别，系统能够降低挥手、临时移动等行为造成的误报，并在节点掉线或链路质量下降时给出降级提示。"
        "作品同时设计数字孪生式可视化界面，实时呈现节点健康、区域响应、轨迹、事件时间线和报警依据，使不可见的 Wi-Fi 感知过程可视、可解释、可复验。"
        "核心判断运行在 ESP32-S3 端侧；上位机或树莓派主要承担展示、日志记录和调试工作；云端大模型仅接收脱敏结构化事件，用于生成安全报告和处置建议。"
        "阶段性样机已经在约 60 cm × 50 cm 桌面微缩场景中完成三接收节点联调、挥手负样本和水瓶倒伏正样本验证，为后续迁移到真实房间提供了可复用的算法接口和工程基础。"
    )
    p(doc, abstract)
    p(doc, "关键词：" + KEYWORDS, first_line=False)
    p(doc, "应用领域：" + APPLICATIONS, first_line=False)
    doc.add_page_break()

    h(doc, "目  录", 1)
    for line in [
        "1  设计需求分析",
        "1.1  应用背景",
        "1.2  用户需求",
        "1.3  设计目标与约束",
        "2  特色与创新",
        "2.1  无摄像头隐私保护感知",
        "2.2  多节点特征级融合",
        "2.3  可解释数字孪生界面",
        "3  功能设计",
        "3.1  系统功能总览",
        "3.2  感知与校准功能",
        "3.3  报警与可视化功能",
        "4  系统实现",
        "4.1  总体架构",
        "4.2  感知层实现",
        "4.3  传输层实现",
        "4.4  控制层实现",
        "4.5  软件及开发环境",
        "4.6  云应用设计",
        "5  其他内容",
        "5.1  样机部署与阶段性测试",
        "5.2  成本估算",
        "5.3  风险与改进方向",
        "6  参考文献",
    ]:
        p(doc, line, first_line=False)
    doc.add_page_break()


def body(doc):
    h(doc, "1  设计需求分析", 1)
    h(doc, "1.1  应用背景", 2)
    p(doc, "我国居家养老、独居老人照护、社区安全和值守空间管理对低成本、低侵入式感知设备的需求正在增加。摄像头方案直观但会采集可识别图像，容易引发隐私顾虑；红外、毫米波和穿戴式设备各有成本、遮挡或佩戴依从性限制。Wi-Fi 信号已经广泛存在于室内环境，ESP32-S3 等低成本芯片具备 2.4 GHz Wi-Fi 能力，并可在一定条件下获取信道状态信息（CSI）[1-2]。因此，利用无线链路扰动进行空间状态感知，是一种兼顾成本、隐私和部署便利性的方向。")
    p(doc, "本作品选择智慧养老与隐私保护型空间监测作为主要应用场景，目标不是把 Wi-Fi 包装成摄像头式成像，而是建立一个可解释、可校准、可复验的安全感知系统：当房间内出现人员活动、区域移动、异常冲击后静止等状态变化时，系统给出结构化事件和可视化证据，辅助家属、护理人员或社区值守人员及时处置。")

    h(doc, "1.2  用户需求", 2)
    for text in [
        "隐私保护：系统不采集人脸、身体图像和语音内容，正常运行时不上传原始 CSI，只传输低维特征和事件结论。",
        "弱光和遮挡适应：Wi-Fi 信号不依赖可见光，可在夜间、局部遮挡或普通家具环境中继续工作。",
        "低成本部署：硬件以 ESP32-S3 开发板为核心，适合宿舍、家庭、养老床位和社区样板间快速布设。",
        "误报控制：对挥手、短时经过、调试触碰等临时扰动，应记录为活动或未知事件，而不是直接报警。",
        "可解释展示：报警时需要能看到触发节点、响应曲线、确认耗时和判据，而不仅是一个红色提示。",
    ]:
        item(doc, text)

    h(doc, "1.3  设计目标与约束", 2)
    p(doc, "作品使用四块 ESP32-S3-N16R8 组成一发三收网络：一个协调节点负责周期感知帧、特征接收、融合判断和状态输出，三个接收节点分别观测不同空间方向。桌面微缩阶段采用约 60 cm × 50 cm 场景，后续通过重新校准和区域指纹采集迁移到真实单房间。")
    matrix(doc, ["目标类别", "设计目标"], [
        ["实时性", "接收节点约 100 包/秒 CSI 采样，10 Hz 输出紧凑特征；协调节点按约 100 ms 时间桶融合。"],
        ["稳定性", "空场校准失败可重试，节点超过 500 ms 未更新降低权重，超过 3 s 标记离线。"],
        ["可解释性", "每个报警事件保留触发节点、presence_delta、persistent_ratio、low_motion_ratio、确认耗时等依据。"],
        ["端侧运行", "核心检测和事件判断运行在 ESP32-S3，PC/树莓派只承担展示、记录和离线分析。"],
        ["隐私与安全", "感知广播不承载个人信息，云端只接收脱敏结构化事件，不上传原始 CSI 和图像。"],
    ])
    caption(doc, "表1-1 作品设计目标")

    h(doc, "2  特色与创新", 1)
    h(doc, "2.1  无摄像头隐私保护感知", 2)
    p(doc, "作品以 Wi-Fi CSI 的链路扰动作为感知对象，不采集图像和可识别语音，适合卧室、卫生间外侧、养老床旁等对隐私敏感的区域。与摄像头相比，系统输出的是“区域响应、运动强度、持续静止、事件可信度”等结构化信息；与单点红外相比，系统可利用多条无线链路的空间差异观察环境变化。")
    h(doc, "2.2  多节点特征级融合", 2)
    p(doc, "系统不依赖单个接收节点的瞬时阈值，而是将三个接收节点的质量、运动、存在、冲击和相对基线变化融合。接收节点先在本地完成 CSI 清洗、质量门控和窗口统计，再通过 ESP-NOW 上传紧凑特征[3]。协调节点根据新鲜度、包率、丢包率和校准质量动态赋权，既降低链路偶发波动带来的误报，也为区域定位和移动轨迹提供基础。")
    h(doc, "2.3  事件片段判别与可解释报警", 2)
    p(doc, "疑似跌倒和物体倒伏都不是单点阈值事件，而是“冲击或局部突变 -> 持续变化 -> 低运动确认”的时间片段。本作品将短时扰动、确认窗口和最终事件分开表达：挥手可被记录为活动，但不会通过持续静止判据；真正的倒伏事件需要达到持续比例和低运动比例要求。数字孪生界面同步显示事件时间、确认耗时、节点响应和报警证据，使评委和用户能够理解系统为什么报警。")

    h(doc, "3  功能设计", 1)
    h(doc, "3.1  系统功能总览", 2)
    matrix(doc, ["功能模块", "功能说明", "用户价值"], [
        ["空间占用检测", "判断环境稳定、有人活动或存在持续状态变化。", "替代摄像头完成基础安全监测。"],
        ["区域响应与轨迹", "根据三接收节点的相对响应估计活动区域和移动趋势。", "帮助判断事件发生位置。"],
        ["疑似跌倒/倒伏检测", "识别快速冲击后持续静止或局部状态持续改变。", "及时发现高风险安全事件。"],
        ["自动校准", "上电后建立当前环境基线，检查 CSI 包率和链路质量。", "减少换房间、换摆位后的人工调参。"],
        ["节点健康监测", "显示在线状态、质量分数、数据新鲜度和异常记录。", "让系统故障可见，避免静默失效。"],
        ["数字孪生可视化", "展示热图、曲线、事件列表、确认耗时和报警依据。", "增强演示效果和使用可信度。"],
    ])
    caption(doc, "表3-1 系统主要功能")
    h(doc, "3.2  感知与校准功能", 2)
    p(doc, "校准模式要求目标空间尽量静止，系统统计各接收节点的 CSI 有效包率、幅值稳定性和特征基线。校准完成后，接收节点持续输出 motion、presence、impact、quality 等指标；协调节点只在空场稳定时缓慢更新背景，避免把静止目标错误吸收到背景中。")
    h(doc, "3.3  报警与可视化功能", 2)
    p(doc, "当系统检测到局部变化或冲击事件时，页面先进入“确认中”状态，并展示关联节点、变化幅度和实时曲线。若变化持续约 10 秒且低运动比例达标，页面显示“物体倒伏已确认”或“疑似跌倒事件”，同时记录首次检测时间、确认时间和确认耗时。该机制既保留响应速度，也给误报过滤留下证据窗口。")

    h(doc, "4  系统实现", 1)
    h(doc, "4.1  总体架构", 2)
    p(doc, "系统采用“感知层、传输层、控制层、软件及开发环境、云应用”五层架构。感知层由三块 ESP32-S3 接收节点和一块协调节点组成；传输层使用固定信道 Wi-Fi 感知帧和 ESP-NOW 特征回传；控制层在协调节点完成状态机与融合判断；软件层包含 ESP-IDF 固件、主机端测试、串口记录和 Web 可视化；云应用层接收脱敏事件并生成报告。")
    matrix(doc, ["层次", "组成", "关键实现"], [
        ["感知层", "ESP32-S3 协调节点、3 个 CSI 接收节点、板载 PCB 天线", "固定信道、HT20、CSI 回调、环形缓冲区、窗口特征。"],
        ["传输层", "ESP-NOW 单播/广播、USB 串口调试", "感知帧约 100 Hz，特征帧约 10 Hz，版本化协议和序号校验。"],
        ["控制层", "协调节点融合任务和事件状态机", "质量加权、多节点融合、确认窗口、节点降级策略。"],
        ["软件环境", "ESP-IDF、C/C++、Python、HTML/CSS/JavaScript、VS Code", "固件构建、单元测试、串口采集、WebSocket/脚本快照仪表盘。"],
        ["云应用", "结构化事件接口、报告生成服务", "仅上传脱敏事件，不上传图像和原始 CSI；输出处置建议。"],
    ])
    caption(doc, "表4-1 系统技术架构")
    h(doc, "4.2  感知层实现", 2)
    p(doc, "ESP32-S3 支持 2.4 GHz Wi-Fi 和丰富外设资源[1]，适合低成本多节点部署。接收节点开启 CSI 能力后，Wi-Fi 回调仅完成帧来源、信道、长度和序号检查，并将 CSI 数据复制到预分配环形缓冲区，避免在回调中进行复杂计算。独立处理任务对幅值和相位变化进行滤波、归一化和窗口统计，输出运动能量、存在响应、冲击分数、链路质量等特征。")
    h(doc, "4.2.1  CSI 质量门控", 3)
    p(doc, "每个 CSI 帧至少检查发送端 MAC、固定信道、帧长、RSSI、噪声底和序号连续性。无效帧不参与基线和事件判断。节点按秒统计 CSI 包率、丢包率和缓冲区溢出次数，若平均有效采样率低于阈值则提示调整距离、天线方向或节点位置。")
    h(doc, "4.2.2  特征提取", 3)
    p(doc, "系统不直接把原始 CSI 输入大型神经网络，而是采用轻量特征：短窗能量变化、相对基线偏移、稳健异常值比例、冲击峰值、低运动比例和节点健康质量。这样既降低 ESP32-S3 端侧计算压力，也让每个报警事件具备可解释字段。")
    h(doc, "4.3  传输层实现", 2)
    p(doc, "协调节点通过固定信道周期广播不含个人信息的感知帧，三个接收节点在同一信道获取 CSI，并以错开的时间槽通过 ESP-NOW 回传特征。ESP-NOW 是乐鑫定义的无连接 Wi-Fi 通信协议，适合低延迟设备间通信[3]。特征包采用版本号、节点 ID、设备时间、序号和定点数特征字段，协议版本不一致或超时的数据会被拒绝。")
    h(doc, "4.4  控制层实现", 2)
    p(doc, "控制层运行在协调节点上，按约 100 ms 时间桶聚合最新特征。融合权重由数据新鲜度、节点质量、CSI 包率、丢包率和校准状态共同决定。状态机包含 NORMAL、ACTIVITY、LOCAL_VERIFYING、OBJECT_TOPPLE_CONFIRMED、FALL_LIKE_CONFIRMED、UNAVAILABLE 等状态。")
    p(doc, "对于疑似跌倒或倒伏事件，系统先记录 EPISODE_START 或 LOCAL_CHANGE_START，再进入确认窗口；若持续变化比例、低运动比例和健康节点比例均满足要求，则输出 EPISODE_END 或 LOCAL_CHANGE_END，并计算从首次检测到最终确认的延迟。该延迟会在页面中显示，便于评估系统响应速度。")
    h(doc, "4.5  软件及开发环境", 2)
    p(doc, "固件基于 ESP-IDF v5.5.1 开发，使用 C11、FreeRTOS、ESP-NOW、Wi-Fi CSI API、NVS 和 CMake/CTest。开发环境为 VS Code + ESP-IDF 插件。上位机使用 Python 解析串口结构化日志，aiohttp 提供本地 HTTP/WebSocket 服务，原生 HTML/CSS/JavaScript 绘制数字孪生界面。测试体系包含主机端 C 单元测试、Python 串口解析与状态归约测试、前端静态测试和真实硬件验收记录。")
    h(doc, "4.6  云应用设计", 2)
    p(doc, "云端不参与实时判决，只接收经过脱敏的结构化事件，例如事件类型、时间、区域、节点健康、确认耗时和报警依据。云端大模型可根据这些字段生成安全报告、护理建议和复盘摘要，例如“某区域出现冲击后持续静止，建议电话确认或上门查看”。这种设计保留云应用的表达和管理能力，同时避免上传图像、声音和原始 CSI。")

    h(doc, "5  其他内容", 1)
    h(doc, "5.1  样机部署与阶段性测试", 2)
    p(doc, "当前样机采用约 60 cm × 50 cm 桌面微缩场景。COM3 为协调节点并连接母板，COM4、COM5、COM8 分别作为三个接收节点。所有节点暂使用 ESP32-S3 板载 PCB 天线。演示物体为水瓶，直立作为基线，倒下作为目标状态变化。")
    matrix(doc, ["测试项目", "现象与结果"], [
        ["空场/直立基线", "系统完成校准后页面显示环境稳定，三节点在线并输出健康状态。"],
        ["挥手负样本", "水瓶附近挥手 3-5 秒会产生短时扰动，但最终回到环境稳定，不触发物体倒伏。"],
        ["瓶倒正样本", "水瓶倒下后关联节点 presence 从约 0.20-0.26 上升到 1.00，确认窗口后显示物体倒伏已确认。"],
        ["可解释证据", "事件列表显示节点、变化幅度、持续比例、低运动比例和确认耗时。"],
        ["页面稳定性", "本地仪表盘支持 WebSocket 和脚本快照兜底，减少展示卡顿。"],
    ])
    caption(doc, "表5-1 桌面微缩样机阶段性测试")
    h(doc, "5.2  成本估算", 2)
    matrix(doc, ["项目", "数量", "估算单价", "估算金额", "说明"], [
        ["ESP32-S3 开发板", "4", "40-80 元", "160-320 元", "一发三收核心硬件。"],
        ["USB 数据线/供电线", "4", "5-15 元", "20-60 元", "供电、烧录和调试。"],
        ["外接天线或 1U 模组（可选）", "4", "10-30 元", "40-120 元", "提升摆位自由度，当前阶段可暂不用。"],
        ["树莓派 5 或 PC（可选）", "1", "已有设备", "0 元", "用于本地展示和记录，不参与核心判断。"],
        ["结构件、底板和固定材料", "若干", "20-80 元", "20-80 元", "用于样机整理和展示。"],
    ])
    caption(doc, "表5-2 样机成本估算")
    p(doc, "在不计算已有电脑或树莓派的情况下，基础样机成本约 200-500 元，适合竞赛样机和小规模场景验证。若后续更换外接天线模组，主要提升部署便利性和信号可控性，不改变软件架构。")
    h(doc, "5.3  风险与改进方向", 2)
    for text in [
        "环境迁移风险：不同房间的墙体、家具和人体反射差异明显，需要通过自动校准和区域指纹采集降低迁移成本。",
        "天线与摆位风险：板载 PCB 天线方向性有限，后续可采用 ESP32-S3-WROOM-1U 和外接天线提升布置一致性。",
        "多人场景风险：当前重点验证单人或单目标状态变化，多人同时活动时需要引入更严格的事件分离策略。",
        "云应用完善：后续可增加事件订阅、手机通知、报告导出和长期趋势分析，但保持原始感知数据不出本地。",
    ]:
        item(doc, text)

    h(doc, "6  参考文献", 1)
    for ref in [
        "[1] Espressif Systems. ESP32-S3 Series Datasheet[EB/OL]. https://www.espressif.com/sites/default/files/documentation/esp32-s3_datasheet_en.pdf.",
        "[2] Espressif Systems. Introduction to ESP-CSI Solution[EB/OL]. https://docs.espressif.com/projects/esp-techpedia/en/latest/esp-friends/solution-introduction/esp-csi/esp-csi-solution.html.",
        "[3] Espressif Systems. ESP-NOW: ESP-IDF Programming Guide[EB/OL]. https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/network/esp_now.html.",
        "[4] Espressif Systems. esp-csi: Applications based on Wi-Fi CSI[EB/OL]. https://github.com/espressif/esp-csi.",
        "[5] Halperin D, Hu W, Sheth A, Wetherall D. Tool release: gathering 802.11n traces with channel state information[J]. ACM SIGCOMM Computer Communication Review, 2011, 41(1): 53.",
        "[6] Ma Y, Zhou G, Wang S. WiFi sensing with channel state information: a survey[J]. ACM Computing Surveys, 2019, 52(3): 1-36.",
    ]:
        para = p(doc, ref, first_line=False)
        para.paragraph_format.first_line_indent = None


def main():
    doc = Document(str(TEMPLATE))
    clear_body(doc)
    configure_styles(doc)
    cover(doc)
    front_matter(doc)
    body(doc)
    doc.core_properties.title = TITLE
    doc.core_properties.subject = SUBTITLE
    doc.core_properties.author = ""
    doc.core_properties.comments = "2026年全国大学生物联网设计竞赛设计文档"
    OUT.parent.mkdir(parents=True, exist_ok=True)
    doc.save(str(OUT))
    print(OUT.resolve())


if __name__ == "__main__":
    main()
