# -*- coding: utf-8 -*-
"""把带透明通道的图片转成 PNG，并裁掉四周透明空白。

用法：
    python webp2png.py <输入> <输出>
"""
import sys
from PIL import Image


def convert(src: str, dst: str) -> None:
    im = Image.open(src).convert("RGBA")
    bbox = im.getbbox()
    if bbox:
        im = im.crop(bbox)
    im.save(dst, "PNG")
    print(dst, im.size)


if __name__ == "__main__":
    convert(sys.argv[1], sys.argv[2])
