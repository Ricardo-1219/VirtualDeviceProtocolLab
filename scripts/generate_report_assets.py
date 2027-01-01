from __future__ import annotations

from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "deliverables" / "report-assets"
OUTPUT.mkdir(parents=True, exist_ok=True)

REGULAR = r"C:\Windows\Fonts\msyh.ttc"
BOLD = r"C:\Windows\Fonts\msyhbd.ttc"


def font(size: int, bold: bool = False) -> ImageFont.FreeTypeFont:
    return ImageFont.truetype(BOLD if bold else REGULAR, size)


def center_text(draw: ImageDraw.ImageDraw, box: tuple[int, int, int, int], text: str, fnt) -> None:
    bounds = draw.multiline_textbbox((0, 0), text, font=fnt, spacing=7, align="center")
    width = bounds[2] - bounds[0]
    height = bounds[3] - bounds[1]
    x = (box[0] + box[2] - width) / 2
    y = (box[1] + box[3] - height) / 2 - 1
    draw.multiline_text((x, y), text, font=fnt, fill="#172033", spacing=7, align="center")


def rounded_box(
    draw: ImageDraw.ImageDraw,
    box: tuple[int, int, int, int],
    text: str,
    *,
    fill: str,
    outline: str,
    title: str | None = None,
    radius: int = 24,
) -> None:
    draw.rounded_rectangle(box, radius=radius, fill=fill, outline=outline, width=3)
    if title:
        title_font = font(30, True)
        draw.text((box[0] + 22, box[1] + 16), title, font=title_font, fill="#0F172A")
        body_font = font(22)
        lines = text.splitlines()
        y = box[1] + 64
        for line in lines:
            draw.text((box[0] + 22, y), line, font=body_font, fill="#334155")
            y += 34
    else:
        center_text(draw, box, text, font(25, True))


def arrow(draw: ImageDraw.ImageDraw, start: tuple[int, int], end: tuple[int, int], color: str) -> None:
    draw.line([start, end], fill=color, width=5)
    x1, y1 = start
    x2, y2 = end
    if abs(x2 - x1) >= abs(y2 - y1):
        direction = 1 if x2 > x1 else -1
        points = [(x2, y2), (x2 - direction * 18, y2 - 11), (x2 - direction * 18, y2 + 11)]
    else:
        direction = 1 if y2 > y1 else -1
        points = [(x2, y2), (x2 - 11, y2 - direction * 18), (x2 + 11, y2 - direction * 18)]
    draw.polygon(points, fill=color)


def make_architecture() -> None:
    image = Image.new("RGB", (1900, 1050), "#F4F7FB")
    draw = ImageDraw.Draw(image)
    draw.text((58, 42), "系统总体架构与关键数据流", font=font(44, True), fill="#0F172A")
    draw.text(
        (60, 102),
        "独立模拟器进程经 TCP 与监控端通信，界面、业务控制、持久化和模型层职责分离",
        font=font(22),
        fill="#64748B",
    )

    rounded_box(
        draw,
        (55, 185, 390, 655),
        "• 确定性遥测\n• 心跳与 ACK\n• 延迟 / 丢包\n• 非法 JSON\n• 主动断线",
        fill="#EEF6FF",
        outline="#60A5FA",
        title="虚拟设备进程",
    )
    rounded_box(
        draw,
        (55, 735, 390, 965),
        "多个 device_simulator.exe\n每个设备一个独立 TCP 连接",
        fill="#FFFFFF",
        outline="#CBD5E1",
    )

    rounded_box(
        draw,
        (520, 255, 800, 720),
        "• UTF-8 NDJSON 按行分帧\n• 单行上限 64 KiB\n• hello 握手\n• seq 按消息类型递增\n• command / ACK\n• command_seq 关联\n• 非法字段返回 error",
        fill="#FFF7E8",
        outline="#F59E0B",
        title="本地 TCP 协议层",
    )

    rounded_box(
        draw,
        (930, 135, 1810, 315),
        "设备表 / 通信日志 / 告警 / 筛选排序 / 趋势曲线 / 命令反馈",
        fill="#F2F0FF",
        outline="#8B5CF6",
        title="Qt Widgets + Model/View + Qt Charts 展示层",
        radius=28,
    )
    rounded_box(
        draw,
        (930, 390, 1810, 585),
        "QTcpServer · 会话表 · 握手 · 序号检测 · 心跳扫描 · 命令任务 · 异常告警",
        fill="#EEF6FF",
        outline="#3B82F6",
        title="AppController 业务控制层",
        radius=28,
    )
    rounded_box(
        draw,
        (930, 650, 1810, 825),
        "QThread 独立连接 · 设备/遥测/通信/命令/告警五张表 · 历史查询",
        fill="#ECFDF5",
        outline="#10B981",
        title="DatabaseWorker 持久化层",
        radius=28,
    )
    rounded_box(
        draw,
        (930, 875, 1810, 990),
        "device_lab.db（SQLite / WAL）",
        fill="#FFFFFF",
        outline="#10B981",
    )

    arrow(draw, (392, 325), (518, 355), "#2563EB")
    arrow(draw, (518, 470), (392, 430), "#0F766E")
    draw.text((400, 275), "遥测 / 心跳", font=font(18), fill="#2563EB")
    draw.text((400, 475), "hello / ACK", font=font(18), fill="#0F766E")

    arrow(draw, (802, 395), (928, 425), "#7C3AED")
    arrow(draw, (928, 505), (802, 520), "#2563EB")
    draw.text((822, 345), "解析结果", font=font(18), fill="#7C3AED")
    draw.text((822, 532), "命令与 ACK", font=font(18), fill="#2563EB")

    arrow(draw, (1220, 388), (1220, 318), "#7C3AED")
    arrow(draw, (1400, 318), (1400, 388), "#2563EB")
    draw.text((1080, 335), "状态对象", font=font(18), fill="#7C3AED")
    draw.text((1414, 335), "用户操作", font=font(18), fill="#2563EB")

    arrow(draw, (1020, 588), (1020, 648), "#10B981")
    arrow(draw, (1190, 648), (1190, 588), "#0F766E")
    draw.text((1032, 604), "队列写入", font=font(18), fill="#047857")
    draw.text((1204, 604), "历史查询", font=font(18), fill="#0F766E")
    arrow(draw, (1370, 828), (1370, 873), "#10B981")
    draw.text((1382, 837), "SQL", font=font(18), fill="#047857")

    image.save(OUTPUT / "architecture.png", quality=95)


def make_gantt() -> None:
    width, height = 1800, 1120
    image = Image.new("RGB", (width, height), "#FFFFFF")
    draw = ImageDraw.Draw(image)
    draw.text((65, 40), "课程设计开发计划甘特图", font=font(42, True), fill="#0F172A")
    draw.text(
        (67, 100),
        "相对工作日计划；实际采用 AI 辅助的短周期迭代，核心通信、协议自检和自动证据优先完成",
        font=font(21),
        fill="#64748B",
    )

    left, top = 380, 235
    day_width = 155
    row_height = 88
    tasks = [
        ("需求分析与选题审阅", 0, 1, "#2563EB", "已完成"),
        ("架构与协议设计", 1, 2, "#3B82F6", "已完成"),
        ("协议库与单元测试", 2, 2, "#0EA5E9", "已完成"),
        ("独立虚拟设备模拟器", 2, 3, "#06B6D4", "已完成"),
        ("Qt 界面与 Model/View", 3, 2, "#8B5CF6", "已完成"),
        ("通信控制与故障注入", 4, 2, "#A855F7", "已完成"),
        ("SQLite 与后台线程", 5, 2, "#10B981", "已完成"),
        ("集成测试与截图证据", 7, 1, "#F59E0B", "已完成"),
        ("Release 打包与报告", 7, 2, "#F97316", "已完成"),
    ]

    for day in range(9):
        x = left + day * day_width
        draw.line([(x, top - 45), (x, top + len(tasks) * row_height)], fill="#E2E8F0", width=2)
        draw.text(
            (x + 42, top - 82),
            f"D{day + 1}",
            font=font(22, True),
            fill="#475569",
        )

    for index, (name, start, duration, color, status) in enumerate(tasks):
        y = top + index * row_height
        if index % 2 == 0:
            draw.rectangle([55, y, width - 55, y + row_height], fill="#F8FAFC")
        draw.text((68, y + 25), name, font=font(23, True), fill="#1E293B")
        x1 = left + start * day_width + 6
        x2 = left + (start + duration) * day_width - 6
        draw.rounded_rectangle([x1, y + 20, x2, y + 62], radius=15, fill=color)
        status_font = font(18, True)
        status_width = draw.textlength(status, font=status_font)
        draw.text(
            ((x1 + x2 - status_width) / 2, y + 29),
            status,
            font=status_font,
            fill="#FFFFFF",
        )

    draw.line([(left, top - 45), (left, top + len(tasks) * row_height)], fill="#94A3B8", width=3)
    draw.text(
        (68, height - 62),
        "说明：D1–D9 为相对工作日，不对应具体自然日期。",
        font=font(19),
        fill="#64748B",
    )
    image.save(OUTPUT / "development-plan.png", quality=95)


if __name__ == "__main__":
    make_architecture()
    make_gantt()
    print(OUTPUT / "architecture.png")
    print(OUTPUT / "development-plan.png")
