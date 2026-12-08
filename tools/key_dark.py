# -*- coding: utf-8 -*-
"""把深色背景的发光图转成透明 PNG：按亮度做 alpha。

用法：
    python key_dark.py <输入> <输出> [lo] [hi]
    亮度 <= lo 全透明，>= hi 全不透明，中间线性过渡。
"""
import sys
from PIL import Image


def key(src: str, dst: str, lo: int = 14, hi: int = 64) -> None:
    im = Image.open(src).convert("RGB")
    w, h = im.size
    px = im.load()

    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    op = out.load()

    for y in range(h):
        for x in range(w):
            r, g, b = px[x, y]
            lum = (r * 299 + g * 587 + b * 114) // 1000
            if lum <= lo:
                a = 0
            elif lum >= hi:
                a = 255
            else:
                a = int(255 * (lum - lo) / (hi - lo))
            if a > 0:
                op[x, y] = (r, g, b, a)

    out.save(dst, "PNG")
    print(dst, out.size)


if __name__ == "__main__":
    lo = int(sys.argv[3]) if len(sys.argv) > 3 else 14
    hi = int(sys.argv[4]) if len(sys.argv) > 4 else 64
    key(sys.argv[1], sys.argv[2], lo, hi)
