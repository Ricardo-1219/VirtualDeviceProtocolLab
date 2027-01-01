from __future__ import annotations

from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile


ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "deliverables" / "设备通信模拟器与协议测试平台-源代码.zip"

INCLUDE_FILES = [
    ".gitignore",
    "CMakeLists.txt",
    "README.md",
    "deliverables/设备通信模拟器与协议测试平台-课程设计报告.docx",
    "deliverables/交付说明.md",
]
INCLUDE_DIRECTORIES = [
    ".git",
    "src",
    "tests",
    "resources",
    "docs",
    "scripts",
    "research",
    "packaging",
    "deliverables/report-assets",
    "evidence/portable-release-validation",
]


def files_for(directory: Path):
    for path in sorted(directory.rglob("*")):
        if path.is_file():
            yield path


def main() -> None:
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    if OUTPUT.exists():
        OUTPUT.unlink()

    entries: list[Path] = [ROOT / item for item in INCLUDE_FILES]
    for relative in INCLUDE_DIRECTORIES:
        directory = ROOT / relative
        if not directory.exists():
            raise FileNotFoundError(f"打包目录不存在：{directory}")
        entries.extend(files_for(directory))

    with ZipFile(OUTPUT, "w", compression=ZIP_DEFLATED, compresslevel=9) as archive:
        for path in entries:
            archive.write(path, path.relative_to(ROOT).as_posix())

    print(OUTPUT)


if __name__ == "__main__":
    main()
