from __future__ import annotations

import copy
import json
import os
import re
from pathlib import Path
from zipfile import ZipFile

from docx import Document
from docx.enum.table import WD_CELL_VERTICAL_ALIGNMENT, WD_TABLE_ALIGNMENT
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Inches, Pt, RGBColor
from docx.table import Table
from docx.text.paragraph import Paragraph


ROOT = Path(__file__).resolve().parents[1]
DESKTOP = ROOT.parent
TEMPLATE = (
    DESKTOP
    / "2026秋季 Qt课程设计材料"
    / "2026秋季学期Qt应用程序开发课程设计材料_V1.3"
    / "03_课程设计报告模板_2026秋季.docx"
)
OUTPUT = Path(
    os.environ.get(
        "REPORT_OUTPUT",
        str(ROOT / "deliverables" / "设备通信模拟器与协议测试平台-课程设计报告.docx"),
    )
)
EVIDENCE = ROOT / "evidence" / "portable-release-validation"
SHOTS = EVIDENCE / "screenshots"
ASSETS = ROOT / "deliverables" / "report-assets"


def set_run_text(run, text: str) -> None:
    run.text = text


def clone_paragraph(document: Document, prototype: Paragraph, text: str) -> Paragraph:
    element = copy.deepcopy(prototype._p)
    body = document._body._body
    section_properties = body.find(qn("w:sectPr"))
    if section_properties is not None:
        section_properties.addprevious(element)
    else:
        body.append(element)
    paragraph = Paragraph(element, document._body)
    if paragraph.runs:
        set_run_text(paragraph.runs[0], text)
        for run in paragraph.runs[1:]:
            run.text = ""
    else:
        paragraph.add_run(text)
    return paragraph


def add_h1(document: Document, h1_proto: Paragraph, text: str) -> Paragraph:
    paragraph = clone_paragraph(document, h1_proto, text)
    paragraph.paragraph_format.keep_with_next = True
    return paragraph


def add_h2(document: Document, h2_proto: Paragraph, text: str) -> Paragraph:
    paragraph = clone_paragraph(document, h2_proto, text)
    paragraph.paragraph_format.keep_with_next = True
    return paragraph


def add_body(document: Document, body_proto: Paragraph, text: str) -> Paragraph:
    return clone_paragraph(document, body_proto, text)


def add_bullet(document: Document, body_proto: Paragraph, text: str) -> Paragraph:
    paragraph = clone_paragraph(document, body_proto, "• " + text)
    paragraph.paragraph_format.first_line_indent = Inches(0.15)
    paragraph.paragraph_format.left_indent = Inches(0.18)
    return paragraph


def add_code(document: Document, text: str) -> Paragraph:
    paragraph = document.add_paragraph()
    paragraph.paragraph_format.left_indent = Inches(0.18)
    paragraph.paragraph_format.right_indent = Inches(0.12)
    paragraph.paragraph_format.space_before = Pt(3)
    paragraph.paragraph_format.space_after = Pt(5)
    paragraph.paragraph_format.line_spacing = 1.0
    run = paragraph.add_run(text)
    run.font.name = "Consolas"
    run._element.rPr.rFonts.set(qn("w:eastAsia"), "宋体")
    run.font.size = Pt(8.3)
    return paragraph


def add_caption(document: Document, body_proto: Paragraph, text: str) -> Paragraph:
    paragraph = clone_paragraph(document, body_proto, text)
    paragraph.alignment = WD_ALIGN_PARAGRAPH.CENTER
    paragraph.paragraph_format.first_line_indent = Inches(0)
    paragraph.paragraph_format.space_before = Pt(2)
    paragraph.paragraph_format.space_after = Pt(6)
    for run in paragraph.runs:
        run.font.size = Pt(9)
        run.font.bold = True
        run.font.color.rgb = RGBColor(0, 0, 0)
    return paragraph


def add_picture(
    document: Document,
    body_proto: Paragraph,
    image_path: Path,
    caption: str,
    width_inches: float,
) -> None:
    paragraph = document.add_paragraph()
    paragraph.alignment = WD_ALIGN_PARAGRAPH.CENTER
    paragraph.paragraph_format.keep_with_next = True
    paragraph.paragraph_format.space_before = Pt(2)
    paragraph.paragraph_format.space_after = Pt(0)
    paragraph.add_run().add_picture(str(image_path), width=Inches(width_inches))
    add_caption(document, body_proto, caption)


def set_cell_shading(cell, fill: str) -> None:
    tc_pr = cell._tc.get_or_add_tcPr()
    shd = tc_pr.find(qn("w:shd"))
    if shd is None:
        shd = OxmlElement("w:shd")
        tc_pr.append(shd)
    shd.set(qn("w:fill"), fill)


def set_cell_margins(cell, top: int = 70, start: int = 85, bottom: int = 70, end: int = 85) -> None:
    tc = cell._tc
    tc_pr = tc.get_or_add_tcPr()
    tc_mar = tc_pr.first_child_found_in("w:tcMar")
    if tc_mar is None:
        tc_mar = OxmlElement("w:tcMar")
        tc_pr.append(tc_mar)
    for margin, value in (("top", top), ("start", start), ("bottom", bottom), ("end", end)):
        node = tc_mar.find(qn(f"w:{margin}"))
        if node is None:
            node = OxmlElement(f"w:{margin}")
            tc_mar.append(node)
        node.set(qn("w:w"), str(value))
        node.set(qn("w:type"), "dxa")


def prevent_row_split(row) -> None:
    tr_pr = row._tr.get_or_add_trPr()
    cant_split = OxmlElement("w:cantSplit")
    tr_pr.append(cant_split)


def mark_header_row(row) -> None:
    tr_pr = row._tr.get_or_add_trPr()
    header = OxmlElement("w:tblHeader")
    header.set(qn("w:val"), "true")
    tr_pr.append(header)


def style_cell(cell, text: str, *, header: bool, center: bool = False) -> None:
    cell.text = ""
    paragraph = cell.paragraphs[0]
    paragraph.paragraph_format.space_before = Pt(0)
    paragraph.paragraph_format.space_after = Pt(0)
    paragraph.paragraph_format.line_spacing = 1.05
    paragraph.alignment = WD_ALIGN_PARAGRAPH.CENTER if center or header else WD_ALIGN_PARAGRAPH.LEFT
    run = paragraph.add_run(text)
    run.font.name = "宋体"
    run._element.rPr.rFonts.set(qn("w:eastAsia"), "宋体")
    run.font.size = Pt(8.6 if not header else 9)
    run.font.bold = header
    cell.vertical_alignment = WD_CELL_VERTICAL_ALIGNMENT.CENTER
    set_cell_margins(cell)
    if header:
        set_cell_shading(cell, "DCE6F1")


def set_paragraph_border(paragraph: Paragraph, color: str = "000000", size: int = 8) -> None:
    paragraph_properties = paragraph._p.get_or_add_pPr()
    existing = paragraph_properties.find(qn("w:pBdr"))
    if existing is not None:
        paragraph_properties.remove(existing)
    borders = OxmlElement("w:pBdr")
    for edge in ("top", "left", "bottom", "right", "between"):
        border = OxmlElement(f"w:{edge}")
        border.set(qn("w:val"), "single")
        border.set(qn("w:sz"), str(size))
        border.set(qn("w:space"), "4")
        border.set(qn("w:color"), color)
        borders.append(border)
    paragraph_properties.insert_element_before(
        borders,
        "w:shd",
        "w:tabs",
        "w:suppressAutoHyphens",
        "w:kinsoku",
        "w:wordWrap",
        "w:overflowPunct",
        "w:topLinePunct",
        "w:autoSpaceDE",
        "w:autoSpaceDN",
        "w:bidi",
        "w:adjustRightInd",
        "w:snapToGrid",
        "w:spacing",
        "w:ind",
        "w:contextualSpacing",
        "w:mirrorIndents",
        "w:suppressOverlap",
        "w:jc",
        "w:textDirection",
        "w:textAlignment",
        "w:textboxTightWrap",
        "w:outlineLvl",
        "w:divId",
        "w:cnfStyle",
        "w:rPr",
        "w:sectPr",
        "w:pPrChange",
    )


def add_bordered_text(
    document: Document,
    text: str,
    *,
    bold: bool = False,
    centered: bool = False,
    font_size: float = 9.4,
) -> Paragraph:
    paragraph = document.add_paragraph()
    paragraph.alignment = WD_ALIGN_PARAGRAPH.CENTER if centered else WD_ALIGN_PARAGRAPH.LEFT
    paragraph.paragraph_format.left_indent = Inches(0)
    paragraph.paragraph_format.right_indent = Inches(0)
    paragraph.paragraph_format.first_line_indent = Inches(0)
    paragraph.paragraph_format.space_before = Pt(0)
    paragraph.paragraph_format.space_after = Pt(0)
    paragraph.paragraph_format.line_spacing = 1.12
    paragraph.paragraph_format.keep_together = True
    run = paragraph.add_run(text)
    run.font.name = "宋体"
    run._element.rPr.rFonts.set(qn("w:eastAsia"), "宋体")
    run.font.size = Pt(font_size)
    run.font.bold = bold
    run.font.color.rgb = RGBColor(0, 0, 0)
    set_paragraph_border(paragraph)
    return paragraph


def table_labels(headers: list[str]) -> list[str]:
    replacements = {
        "输入 / 处理": "输入与处理",
        "输出与验收": "输出与验收",
        "具体配置 / 说明": "具体配置与说明",
        "关键类 / 技术": "关键类与所用技术",
        "类型 / 格式": "类型与格式",
        "字段 / 数据格式": "字段与数据格式",
        "版本 / 平台": "版本与平台",
        "Prompt / 任务描述": "任务描述",
        "测试条件 / 输入": "测试条件与输入",
        "线程 / 任务": "线程或任务",
        "启动 / 停止": "启动与停止",
        "审查 / 修改方式": "审查与修改方式",
    }
    return [replacements.get(header, header) for header in headers]


def add_table(
    document: Document,
    headers: list[str],
    rows: list[list[str]],
    widths: list[float],
    *,
    center_columns: set[int] | None = None,
) -> None:
    del widths, center_columns
    labels = table_labels(headers)
    for values in rows:
        parts = []
        for label, value in zip(labels, values):
            cleaned = value.strip().rstrip("。；，")
            parts.append(f"{label}：{cleaned}")
        add_bordered_text(document, "；".join(parts) + "。")


def set_existing_cell_text(cell, text: str, source_cell) -> None:
    paragraph = cell.paragraphs[0]
    source_run = source_cell.paragraphs[0].runs[0] if source_cell.paragraphs[0].runs else None
    if paragraph.runs:
        run = paragraph.runs[0]
        for extra in paragraph.runs[1:]:
            extra.text = ""
        run.text = text
    else:
        run = paragraph.add_run(text)
    if source_run is not None:
        run.font.name = source_run.font.name or "宋体"
        run.font.size = source_run.font.size or Pt(9.5)
        run.font.bold = source_run.font.bold
        run._element.rPr.rFonts.set(qn("w:eastAsia"), source_run.font.name or "宋体")


def repack_with_template_parts(generated_docx: Path, output_docx: Path) -> None:
    """Keep template-owned OOXML parts byte-for-byte while adding document content and media."""
    replaceable = {
        "[Content_Types].xml",
        "docProps/core.xml",
        "word/document.xml",
        "word/_rels/document.xml.rels",
        "word/footer1.xml",
    }
    temporary = output_docx.with_name(output_docx.stem + ".repack.tmp.docx")
    if temporary.exists():
        temporary.unlink()

    with (
        ZipFile(TEMPLATE, "r") as reference,
        ZipFile(generated_docx, "r") as generated,
        ZipFile(temporary, "w") as target,
    ):
        reference_names = set(reference.namelist())
        for info in reference.infolist():
            data = generated.read(info.filename) if info.filename in replaceable else reference.read(info.filename)
            target.writestr(info, data)

        for info in generated.infolist():
            if info.is_dir() or info.filename in reference_names:
                continue
            if info.filename.startswith("word/media/"):
                target.writestr(info, generated.read(info.filename))

    temporary.replace(output_docx)


def force_all_text_black(document: Document) -> None:
    paragraphs: list[Paragraph] = list(document.paragraphs)
    for table in document.tables:
        for row in table.rows:
            for cell in row.cells:
                paragraphs.extend(cell.paragraphs)
    for section in document.sections:
        paragraphs.extend(section.footer.paragraphs)
    for paragraph in paragraphs:
        for run in paragraph.runs:
            run.font.color.rgb = RGBColor(0, 0, 0)


def remove_paragraph_markers(document: Document) -> None:
    bullet_pattern = re.compile(r"^\s*(?:[•·●○▪■□◆◇]\s*|[-*]\s+)")

    def clean(paragraph: Paragraph) -> None:
        for numbering in list(paragraph._p.xpath("./w:pPr/w:numPr")):
            numbering.getparent().remove(numbering)
        original = paragraph.text
        match = bullet_pattern.match(original)
        if not match:
            return
        remaining = len(match.group(0))
        for run in paragraph.runs:
            if remaining <= 0:
                break
            if len(run.text) <= remaining:
                remaining -= len(run.text)
                run.text = ""
            else:
                run.text = run.text[remaining:]
                remaining = 0

    for paragraph in document.paragraphs:
        clean(paragraph)
    for table in document.tables:
        for row in table.rows:
            for cell in row.cells:
                for paragraph in cell.paragraphs:
                    clean(paragraph)


def main() -> None:
    document = Document(TEMPLATE)
    cover_table = document.tables[0]

    cover_rows = [
        ("项目名称", "设备通信模拟器与协议测试平台"),
        ("选题方向", "Qt 界面与通信综合应用"),
        ("专业班级", "待填写"),
        ("学号", "待填写"),
        ("姓名", "待填写"),
        ("指导教师", "待填写"),
        ("硬件与数据条件", "软件模拟，使用独立虚拟设备进程、本地 TCP 与 SQLite"),
        ("完成日期", "2027 年 1 月 1 日"),
    ]

    def find_paragraph(prefix: str) -> Paragraph:
        for paragraph in document.paragraphs:
            if paragraph.text.strip().startswith(prefix):
                return paragraph
        raise RuntimeError(f"模板中未找到段落：{prefix}")

    h1_proto = copy.deepcopy(find_paragraph("一、设计任务说明")._p)
    h2_proto = copy.deepcopy(find_paragraph("1.1 项目背景")._p)
    body_proto = copy.deepcopy(find_paragraph("填写内容：项目应用场景")._p)

    # 删除封面表格、模板说明和全部占位正文；封面信息改用带边框的纯文字段落。
    body = document._body._body
    table_element = cover_table._tbl
    seen_table = False
    for child in list(body.iterchildren()):
        if child is table_element:
            seen_table = True
            body.remove(child)
            continue
        if seen_table and child.tag != qn("w:sectPr"):
            body.remove(child)

    add_bordered_text(document, "项目基本信息", bold=True, centered=True, font_size=10.2)
    for label, value in cover_rows:
        add_bordered_text(document, f"{label}：{value}。", font_size=9.4)
    document.add_page_break()

    h1_proto_para = Paragraph(h1_proto, document._body)
    h2_proto_para = Paragraph(h2_proto, document._body)
    body_proto_para = Paragraph(body_proto, document._body)

    h1 = lambda text: add_h1(document, h1_proto_para, text)
    h2 = lambda text: add_h2(document, h2_proto_para, text)
    para = lambda text: add_body(document, body_proto_para, text)
    bullet = lambda text: add_bullet(document, body_proto_para, text)

    # 一、设计任务说明
    h1("一、设计任务说明")
    h2("1.1 项目背景、目标与选题说明")
    para(
        "本项目面向 Qt 网络通信、协议调试和设备模拟实验，选择 2026 秋季题库第 39 题“设备通信模拟器与协议测试平台”。目标用户是需要稳定复现设备接入、命令应答和故障场景的课程实验者与测试人员。"
    )
    para(
        "Qt 桌面端承担设备发现后的会话管理、遥测与心跳解析、状态同步、控制命令、ACK 关联、异常告警、历史查询和测试证据展示；独立模拟器只负责生成设备行为和通过 TCP 收发消息。项目不接入实物 ESP32、MQTT Broker、摄像头或在线服务，避免硬件与公共服务成为验收前提。"
    )

    h2("1.2 核心功能与需求分析")
    para(
        "系统围绕“模拟器上报、协议解析、界面更新、命令下发、设备应答和持久化”的闭环设计。核心需求如下，权限、真实 OTA 和云端管理不纳入本项目边界。"
    )
    add_table(
        document,
        ["编号", "功能", "输入 / 处理", "输出与验收"],
        [
            ["F1", "多设备接入", "独立模拟器发送 hello、心跳与遥测", "设备表显示在线状态与实时字段"],
            ["F2", "命令控制", "模式、电源、阈值命令与 command_seq", "收到 ACK，3 秒无应答判超时"],
            ["F3", "异常检测", "非法 JSON、重复或缺口、断线", "通信状态、告警表与事件码"],
            ["F4", "历史与导出", "SQLite 保存遥测/通信/命令", "曲线查询、CSV 导出、统计证据"],
            ["F5", "故障注入", "丢包、延迟、断线命令", "序号缺口与离线事件可复现"],
        ],
        [0.55, 1.05, 2.45, 2.25],
        center_columns={0},
    )

    h2("1.3 硬件条件、数据来源与开发环境")
    add_table(
        document,
        ["项目项", "具体配置 / 说明"],
        [
            ["硬件与设备", "纯软件模拟；三个 device_simulator.exe 进程；不使用实物硬件"],
            ["数据来源", "确定性函数生成的温度、湿度、CO₂、电量、功率与 RSSI；无随机控件直写"],
            ["Qt 版本与编译器", "Qt 6.11.2 MinGW 64-bit；MinGW GCC 13.1.0"],
            ["C++ 标准与系统", "C++17；Windows 11 64-bit"],
            ["第三方库与工具", "Qt Widgets、Network、Sql、Charts、Test；CMake、Ninja；无外部业务库"],
        ],
        [1.55, 4.75],
        center_columns={0},
    )

    h2("1.4 开发计划")
    para(
        "开发按需求、架构、协议、模拟器、界面、通信、持久化、测试和发布九个阶段推进。D1 至 D9 为相对工作日，不对应自然日期；实际采用短周期迭代，协议与通信核心先完成，Release 打包和报告整理串行收尾。"
    )
    add_picture(
        document,
        body_proto_para,
        ASSETS / "development-plan.png",
        "图1 课程设计开发计划甘特图",
        6.15,
    )

    # 二、系统架构
    h1("二、系统架构设计")
    h2("2.1 系统总体架构与数据流")
    add_picture(
        document,
        body_proto_para,
        ASSETS / "architecture.png",
        "图2 系统总体架构、分层职责与关键数据流",
        6.15,
    )
    para(
        "设备遥测经 TCP 按行进入 AppController，字段校验与状态更新后通过信号进入 Model、Charts 和数据库线程。控制命令沿相反方向发送，设备 ACK 通过 device_id 与 command_seq 关联到 3 秒待处理任务；所有会话和协议异常都进入通信日志与告警链。"
    )

    h2("2.2 模块划分与职责")
    add_table(
        document,
        ["模块", "主要职责", "输入与输出", "关键类 / 技术"],
        [
            ["协议层", "信封校验、编码、自检", "QByteArray ↔ ProtocolMessage", "ProtocolCodec、QJsonDocument"],
            ["通信控制", "会话、序号、心跳、命令任务", "TCP 数据流 → 设备状态/告警", "AppController、QTcpServer"],
            ["模拟器", "生成遥测、心跳与故障行为", "命令行参数 → NDJSON", "VirtualDevice、QTcpSocket"],
            ["数据与模型", "表格数据、筛选排序与图表", "业务事件 → Qt 模型行", "QAbstractTableModel、QSortFilterProxyModel"],
            ["持久化", "五张表写入与历史查询", "值类型队列 → SQLite", "DatabaseWorker、QSqlDatabase、QThread"],
        ],
        [1.05, 1.75, 1.75, 1.75],
        center_columns={0},
    )

    h2("2.3 数据模型与持久化设计")
    add_table(
        document,
        ["数据表", "关键字段", "类型 / 格式", "含义与用途"],
        [
            ["devices", "device_id、online、sensor values", "TEXT、INTEGER、REAL", "当前设备快照"],
            ["telemetry", "device_id、timestamp_ms、seq、values", "TEXT、INTEGER、REAL", "历史曲线与遥测查询"],
            ["communications", "direction、msg_type、status、raw", "TEXT、INTEGER", "收发审计与异常证据"],
            ["commands", "device_id、seq、command、status", "TEXT、INTEGER", "命令生命周期与 ACK 关联"],
            ["alarms", "device_id、severity、code、message", "TEXT、INTEGER", "事件、缺口与离线告警"],
        ],
        [1.25, 2.1, 1.45, 1.5],
        center_columns={0},
    )

    h2("2.4 设备通信与消息协议设计")
    para(
        "通信采用本地 TCP 与 UTF-8 NDJSON，每个对象一行，单行上限 64 KiB。seq 按 msg_type 独立递增；连接首条消息必须为 hello，心跳超时 6 秒，命令 ACK 超时 3 秒。"
    )
    add_table(
        document,
        ["消息方向", "消息类型", "字段 / 数据格式", "异常处理"],
        [
            ["设备→Qt", "hello、heartbeat、telemetry", "公共信封 + device_type、rssi、温湿度等 payload", "缺字段拒绝；心跳超时离线"],
            ["Qt→设备", "command", "command、params、服务端 seq", "离线不下发；3 秒无 ACK 告警"],
            ["设备→Qt", "ack、event", "command_seq、success、detail；event code", "ACK 未匹配、重复或乱序时均告警"],
        ],
        [0.95, 1.35, 2.45, 1.55],
        center_columns={0, 1},
    )
    para("典型遥测与应答报文如下，字段来自实际模拟器日志，展示报文时仅保留关键字段说明：")
    add_code(
        document,
        '{"protocol_version":"1.0","device_id":"env-01","msg_type":"telemetry","seq":3,'
        '"payload":{"temperature":23.87,"humidity":56.7,"co2":681,"battery":93.88,"rssi":-49}}\n'
        '{"protocol_version":"1.0","device_id":"env-01","msg_type":"ack","seq":1,'
        '"payload":{"command_seq":10001,"command":"set_mode","success":true,"detail":"mode=auto"}}',
    )

    h2("2.5 多线程与异步任务设计")
    add_table(
        document,
        ["线程 / 任务", "执行内容", "启动 / 停止", "与 UI 或其他模块的通信"],
        [
            ["主线程", "Widgets 交互、Model 更新、非阻塞 Socket 事件", "程序启动与退出", "同一线程直接信号槽"],
            ["数据库线程", "建表、INSERT、历史 SELECT、统计", "QThread.start 启动，quit 和 wait 结束", "值类型跨线程队列信号"],
            ["模拟器进程", "遥测、心跳、命令和故障行为", "QProcess 启动与终止控制", "本地 TCP，不共享内存"],
        ],
        [1.25, 2.15, 1.45, 1.45],
        center_columns={0},
    )

    h2("2.7 Qt 界面设计与 Model/View 组织")
    para(
        "主界面采用左侧导航和四页工作区。设备表、通信日志、告警表均由 QAbstractTableModel 提供数据，两个 QSortFilterProxyModel 完成文本、状态、类型和方向筛选。详情页使用 Qt Charts 绘制温度与湿度趋势，命令区、故障区和状态卡采用布局管理器自动伸缩，操作状态通过颜色、文字、日志和告警同步反馈。"
    )
    add_table(
        document,
        ["页面", "信息与交互", "状态反馈"],
        [
            ["设备总览", "统计卡、设备表、异常事件表", "在线与离线颜色、告警等级、实时计数"],
            ["设备详情", "数值卡、趋势曲线、命令与故障按钮", "命令 ACK 或超时、设备在线状态"],
            ["通信日志", "方向与状态筛选、原始 NDJSON、CSV", "RX、TX、SYS 三类方向，以及 invalid、gap、duplicate 状态"],
            ["协议自检", "8 项边界结果、集成计数", "绿色通过、失败原因与证据"],
        ],
        [1.15, 2.9, 2.25],
        center_columns={0},
    )

    # 三、实现与测试
    h1("三、系统实现与测试")
    h2("3.1 系统界面与核心功能实现")
    para(
        "以下截图来自最终 Windows Release 包的“--auto-demo”自动演示，窗口由实际运行程序抓取，不是静态界面稿。"
    )
    add_picture(
        document,
        body_proto_para,
        SHOTS / "01_dashboard.png",
        "图3 三台独立模拟设备接入后的设备总览",
        5.95,
    )
    add_picture(
        document,
        body_proto_para,
        SHOTS / "04_device_detail.png",
        "图4 设备详情、实时趋势与模式命令 ACK",
        5.95,
    )
    add_picture(
        document,
        body_proto_para,
        SHOTS / "02_communication_log.png",
        "图5 RX、TX、ACK 与遥测缺口通信日志",
        5.95,
    )
    add_picture(
        document,
        body_proto_para,
        SHOTS / "03_protocol_tests.png",
        "图6 8 项协议边界自检全部通过",
        5.95,
    )

    h2("3.2 功能测试与异常测试")
    para(
        "协议单元测试和界面“协议自检”均调用 ProtocolSelfTest 的同一组输入。Release 自动演示进一步验证独立进程与真实 TCP 链路，以下记录均可在 evidence 目录复核。"
    )
    add_table(
        document,
        ["编号", "测试条件 / 输入", "预期结果", "实际结果与证据"],
        [
            ["T01", "合法心跳 JSON，device_id=lab-01", "解析成功，seq 保留", "通过；ST01"],
            ["T02", "不完整、未知或超长的 JSON", "拒绝并返回错误", "通过；ST02、ST07、ST08"],
            ["T03", "三台模拟器启动", "3 台均完成 hello", "初始在线 3/3"],
            ["T04", "env-01 下发 set_mode", "ACK 关联 command_seq", "ACK 成功 2 条，其中含模式命令"],
            ["T05", "plug-02 每 3 条遥测跳过 1 条", "检测序号缺口", "检测到 4 次 SEQUENCE_GAP"],
            ["T06", "gateway-03 主动断线", "状态离线并告警", "最终在线 2/3；DEVICE_OFFLINE=1"],
            ["T07", "gateway-03 注入非法 JSON", "invalid 日志并返回 error", "invalid_messages=1"],
            ["T08", "SQLite 持久化统计", "五张业务表有记录", "devices=3；telemetry=26；alarms=4"],
        ],
        [0.55, 1.75, 1.65, 2.05],
        center_columns={0},
    )

    h2("3.3 设备接入或模拟运行验证")
    evidence = json.loads((EVIDENCE / "auto_demo_evidence.json").read_text(encoding="utf-8"))
    para(
        f"最终便携 Release 自动演示启动 {evidence['simulator_processes_launched']} 个独立模拟器进程，"
        f"初始在线 {evidence['initial_online_devices']} 台，最终在线 {evidence['final_online_devices']} 台；"
        f"记录通信 {evidence['communication_records']} 条、非法报文 {evidence['invalid_messages']} 条、"
        f"序号缺口 {evidence['sequence_gaps']} 次、命令成功 {evidence['command_success']} 条、离线告警 {evidence['offline_alarms']} 次，"
        "7 个机器检查项全部为 true。"
    )
    para(
        "模拟器日志显示 env-01 接收 command seq=10001 后发送 ACK command_seq=10001；plug-02 的遥测序号从 2 跳至 4 时界面记录“推断丢失 1 条”；gateway-03 断线后设备表变为红色离线，告警表出现 DEVICE_OFFLINE。SQLite 中保留 26 条遥测与 57 条通信记录，证明数据经过解析和持久化流程。"
    )
    para(
        "验收时运行 scripts/run_demo.ps1；所有截图、三个模拟器日志、device_lab.db 和 auto_demo_evidence.json 自动写入指定输出目录。工作区 Release 包还在未配置 Qt 与 PATH 环境变量的普通 PowerShell 会话中完成同一条自动演示，说明部署依赖完整。"
    )

    h2("3.4 Git 版本管理记录")
    para(
        "仓库保留完整开发历史，共 24 次以上有效提交。初始协议、模拟器、数据库线程、Model/View、TCP 控制器、界面、缺陷修复、文档、测试、打包和报告模板契约均分阶段提交。关键记录如下："
    )
    add_code(
        document,
        "0b74ea4 建立结构化协议层与自动化自检\n"
        "494bd12 实现可配置虚拟设备与故障注入模拟器\n"
        "46eab5c 实现独立线程 SQLite 持久化工作器\n"
        "6f1fa54 实现 TCP 会话协议解析命令应答与异常检测\n"
        "055fa55 修正各消息类型独立序号以准确识别遥测缺口\n"
        "126e871 适配 Qt 6.11 筛选变更接口并消除弃用警告\n"
        "25bdda4 关闭实时曲线连续入场动画确保采样趋势可见\n"
        "79875f3 归档课程材料提取结果与报告模板蒸馏契约",
    )

    # 四、AI 使用
    h1("四、AI Coding 工具使用记录")
    h2("4.1 AI 工具使用情况")
    add_table(
        document,
        ["AI 工具名称", "版本 / 平台", "使用环节与用途", "审查 / 修改方式"],
        [
            [
                "OpenAI Codex",
                "GPT-5，Codex 桌面环境",
                "材料归纳、选题比较、架构与代码生成、错误定位、测试和报告草稿",
                "以本机编译、ctest、真实进程演示、SQLite 统计和逐页渲染作为验收",
            ]
        ],
        [1.15, 1.25, 2.2, 1.7],
        center_columns={0, 1},
    )
    para(
        "AI 输出没有直接当作完成结果。代码是否保留由编译器、Qt Test、独立模拟器进程、TCP 报文、数据库查询和截图共同判断；无法解释或无法复现的内容不写入报告。"
    )

    h2("4.2 关键 Prompt 与使用过程记录")
    add_table(
        document,
        ["序号", "Prompt / 任务描述", "AI 输出摘要", "修改、验证与理解"],
        [
            ["1", "审阅任务书、42 题、评分标准和模板并选择题目", "比较四类题目，选择第 39 题并形成完整证据链", "按评分项检查 GUI、通信、功能、架构和 Git，不选依赖 Broker/硬件路线"],
            ["2", "实现独立设备模拟器与监控端通信", "给出协议信封、TCP 控制器、Model/View 和故障模式", "实际编译后用三进程演示；保留进程边界与 ACK command_seq"],
            ["3", "所有生成物放到桌面 Qt 源文件目录", "迁入项目并重新组织构建、报告、证据和交付物", "避免外部散落文件；所有物理输出位于桌面项目目录"],
            ["4", "修复中文路径 AutoMoc 和趋势曲线问题", "提出 ASCII 联接、序号语义、动画与异步历史修复", "逐项复现、修改、重新运行 Release 自动演示"],
        ],
        [0.5, 1.65, 1.9, 2.0],
        center_columns={0},
    )

    h2("4.3 AI 生成代码审查与问题分析")
    para(
        "问题 1：中文路径 AutoMoc。初步方案直接在桌面的中文绝对路径创建 MOC 输出，Qt 6.11 的 moc.exe 报“Cannot create … No such file or directory”。通过同一物理目录的 ASCII 联接对照，确认不是头文件语法问题。随后建立 C:\\qtlab_src_link 目录联接并由 scripts/build.ps1 自动生成；物理文件仍在桌面源文件目录，Release 目标编译和 ctest 均通过。"
    )
    para(
        "问题 2：序号语义与丢包误判。AI 初稿让所有消息共用一个递增 seq，但心跳与遥测交错时，相邻遥测的自然序号差会大于 1。代码审查后把 seq 改为按 msg_type 独立递增，模拟器用哈希表维护各类型计数，服务器按遥测类型检测缺口。重新运行后正常心跳不触发告警，每 3 条丢 1 条时稳定出现 SEQUENCE_GAP。"
    )
    para(
        "问题 3：Qt 6.11 代理模型接口弃用与实时图表。编译警告显示 invalidateFilter 已弃用，四个筛选器改为 beginFilterChange 和 endFilterChange；实时按秒追加数据时曲线动画长期停留在入场状态，改为无动画并在历史响应时保留实时点。最终截图可看到温度与湿度的连续趋势。"
    )

    h2("4.4 本人对关键代码的理解")
    para(
        "以 AppController::handleFrame(QTcpSocket*, QByteArray) 为关键函数。输入是一行经 Socket 接收、已按换行切分的字节；函数先调用 ProtocolCodec::parseLine 验证协议版本、device_id、msg_type、timestamp、seq 和 payload 对象，再检查首包 hello 与连接内 device_id 一致性。随后按 msg_type 读取前一序号：不大于已有值判重复/乱序，遥测跳变推断缺口，否则更新会话并分派到 hello、heartbeat、telemetry、event 或 ack 处理。边界条件包括 64 KiB 单行上限、256 KiB 会话缓冲、非法设备标识、未知类型、未匹配 ACK、6 秒心跳超时和 3 秒命令超时。"
    )

    # 五、总结
    h1("五、课程设计总结")
    para(
        "项目完成了多虚拟设备接入、实时遥测、心跳、命令与 ACK、故障注入、SQLite 历史、通信日志、协议自检和自动演示等闭环功能。Qt Widgets、Network、Sql、Charts、Test、Model/View、QThread 与跨线程信号槽均承担明确职责，三项以上核心功能可以连续运行并形成可核查证据。"
    )
    para(
        "主要难点集中在通信语义与可验证性：模拟数据必须离开界面直接写入的捷径，经过独立进程、Socket、解析、状态更新和持久化；故障必须能从报文或序号中观察到；异步数据库结果不能破坏实时曲线。通过按消息类型独立序号、command_seq 关联、QThread 连接边界和自动验收 JSON，问题被拆分为可测试的工程约束。"
    )
    para(
        "AI 辅助提高了架构草案、Qt 样板代码和报告整理的效率，也暴露了路径兼容、序号模型和接口版本等需要人工审查的问题。后续可在保持当前协议兼容的基础上增加消息回放、延迟抖动、丢包统计报表和更多自动化网络故障测试；实训中也可在不改变监控端解析流程的前提下替换为 ESP32 TCP 设备。"
    )

    remove_paragraph_markers(document)
    force_all_text_black(document)

    # 清除模板占位说明中可能残留的零长度文本并更新元数据。
    document.core_properties.title = "设备通信模拟器与协议测试平台课程设计报告"
    document.core_properties.subject = "Qt 应用程序开发课程设计"
    document.core_properties.author = "课程设计项目组"
    document.core_properties.keywords = "Qt, TCP, NDJSON, SQLite, Model/View"

    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    generated_output = OUTPUT.with_name(OUTPUT.stem + ".generated.docx")
    document.save(generated_output)
    if os.environ.get("REPORT_SKIP_REPACK") == "1":
        generated_output.replace(OUTPUT)
    else:
        repack_with_template_parts(generated_output, OUTPUT)
        generated_output.unlink()
    print(OUTPUT)


if __name__ == "__main__":
    main()
