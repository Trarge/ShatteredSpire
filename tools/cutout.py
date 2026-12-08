# -*- coding: utf-8 -*-
"""把白底 JPEG 转成透明 PNG（像素风，按亮度做 alpha 渐变，避免白边）。

用法：
    python cutout.py <输入> <输出>
"""
import sys
from PIL import Image


def cutout(src: str, dst: str, lo: int = 214, hi: int = 242) -> None:
    im = Image.open(src).convert("RGB")
    w, h = im.size
    px = im.load()

    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    op = out.load()

    for y in range(h):
        for x in range(w):
            r, g, b = px[x, y]
            m = min(r, g, b)
            if m >= hi:
                a = 0
            elif m <= lo:
                a = 255
            else:
                a = int(255 * (hi - m) / (hi - lo))
            if a > 0:
                op[x, y] = (r, g, b, a)

    bbox = out.getbbox()
    if bbox:
        out = out.crop(bbox)

    out.save(dst, "PNG")
    print(dst, out.size)


if __name__ == "__main__":
    cutout(sys.argv[1], sys.argv[2])
