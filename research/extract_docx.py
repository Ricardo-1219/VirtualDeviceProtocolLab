from __future__ import annotations

import json
import sys
from pathlib import Path

from docx import Document
from docx.table import Table
from docx.text.paragraph import Paragraph


def iter_block_items(parent):
    parent_element = parent.element.body if hasattr(parent, "element") else parent._tc
    for child in parent_element.iterchildren():
        if child.tag.endswith("}p"):
            yield Paragraph(child, parent)
        elif child.tag.endswith("}tbl"):
            yield Table(child, parent)


def paragraph_payload(paragraph: Paragraph) -> dict:
    return {
        "kind": "paragraph",
        "style": paragraph.style.name if paragraph.style else "",
        "text": paragraph.text,
    }


def table_payload(table: Table) -> dict:
    return {
        "kind": "table",
        "style": table.style.name if table.style else "",
        "rows": [[cell.text for cell in row.cells] for row in table.rows],
    }


def extract(path: Path) -> dict:
    document = Document(path)
    blocks = []
    for block in iter_block_items(document):
        if isinstance(block, Paragraph):
            item = paragraph_payload(block)
        else:
            item = table_payload(block)
        if item.get("text", "") or item["kind"] == "table":
            blocks.append(item)

    sections = []
    for section in document.sections:
        sections.append(
            {
                "page_width_twips": section.page_width.twips,
                "page_height_twips": section.page_height.twips,
                "left_margin_twips": section.left_margin.twips,
                "right_margin_twips": section.right_margin.twips,
                "top_margin_twips": section.top_margin.twips,
                "bottom_margin_twips": section.bottom_margin.twips,
                "header": [p.text for p in section.header.paragraphs],
                "footer": [p.text for p in section.footer.paragraphs],
            }
        )

    return {
        "path": str(path),
        "sections": sections,
        "blocks": blocks,
    }


def main() -> None:
    if len(sys.argv) < 3:
        raise SystemExit("用法：extract_docx.py <输出目录> <docx> [<docx> ...]")
    output_dir = Path(sys.argv[1])
    output_dir.mkdir(parents=True, exist_ok=True)
    for raw_path in sys.argv[2:]:
        path = Path(raw_path)
        payload = extract(path)
        stem = path.stem
        (output_dir / f"{stem}.json").write_text(
            json.dumps(payload, ensure_ascii=False, indent=2), encoding="utf-8"
        )
        lines: list[str] = []
        for block in payload["blocks"]:
            if block["kind"] == "paragraph":
                prefix = f"[{block['style']}] "
                lines.append(prefix + block["text"])
            else:
                lines.append("[表格]")
                for row_number, row in enumerate(block["rows"], 1):
                    cells = [" ".join(cell.split()) for cell in row]
                    lines.append(f"{row_number:02d} | " + " | ".join(cells))
        (output_dir / f"{stem}.txt").write_text("\n".join(lines), encoding="utf-8")


if __name__ == "__main__":
    main()
