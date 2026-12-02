#!/usr/bin/env python3
"""检查 / 修复工程内文本文件的编码。

用法:
    python tools/normalize-encoding.py            # 只检查，列出非 UTF-8 文件
    python tools/normalize-encoding.py --fix      # 就地转成 UTF-8 (BOM) / UTF-8 无 BOM
    python tools/normalize-encoding.py --fix --no-bom

规则:
    * .ps1 / .c / .cpp / .h / .hpp / .java  -> UTF-8 with BOM
      （PowerShell 5.1 与 MSVC 只有看到 BOM 才会按 UTF-8 解析源码）
    * 其余文本（.md .json .gradle .py .xml .txt ...） -> UTF-8 without BOM
      （JSON/Gradle/Python 对 BOM 敏感，必须无 BOM）

默认跳过 coco2d-x/ 与 build/，它们由引擎脚本/CMake 管理。
"""

import argparse
import os
import sys

SKIP_DIRS = {"build", "out", "coco2d-x", ".git", ".vs", ".gradle", "node_modules"}
BOM_EXTS = {".ps1", ".c", ".cpp", ".h", ".hpp", ".java"}
TEXT_EXTS = BOM_EXTS | {".md", ".json", ".gradle", ".py", ".xml", ".txt", ".properties", ".mk", ".in", ".css", ".html", ".yml", ".yaml", ".jsonc"}
BOM = b"\xef\xbb\xbf"


def read_text(path):
    """Return (text, source_encoding) or (None, None) if it already is strict UTF-8."""
    raw = open(path, "rb").read()
    if raw.startswith(BOM):
        return raw[len(BOM):].decode("utf-8"), "utf-8-bom"
    try:
        return raw.decode("utf-8"), "utf-8"
    except UnicodeDecodeError:
        pass
    for enc in ("gbk", "gb18030", "big5", "latin-1"):
        try:
            return raw.decode(enc), enc
        except UnicodeDecodeError:
            continue
    return None, None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("root", nargs="?", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
    ap.add_argument("--fix", action="store_true", help="convert files in place")
    ap.add_argument("--no-bom", action="store_true", help="never write a BOM")
    args = ap.parse_args()

    root = os.path.abspath(args.root)
    changed = 0
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d not in SKIP_DIRS]
        for name in filenames:
            ext = os.path.splitext(name)[1].lower()
            if ext not in TEXT_EXTS:
                continue
            path = os.path.join(dirpath, name)
            rel = os.path.relpath(path, root)
            text, enc = read_text(path)
            if text is None:
                print("UNKNOWN  %s (无法识别，可能是二进制)" % rel)
                continue
            want_bom = (ext in BOM_EXTS) and not args.no_bom
            needs = (enc not in ("utf-8", "utf-8-bom")) or (want_bom and enc == "utf-8")
            if not needs:
                continue
            changed += 1
            print("%s  %s -> utf-8%s" % ("FIXED " if args.fix else "NEEDS ", rel, " (bom)" if want_bom else ""))
            if args.fix:
                data = (BOM if want_bom else b"") + text.encode("utf-8")
                with open(path, "wb") as fh:
                    fh.write(data)

    if changed == 0:
        print("OK: 所有文本文件都已是 UTF-8")
        return 0
    if not args.fix:
        print("\n共 %d 个文件需要转换，加 --fix 执行。" % changed)
        return 1
    print("\n已转换 %d 个文件。" % changed)
    return 0


if __name__ == "__main__":
    sys.exit(main())
