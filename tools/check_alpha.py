# -*- coding: utf-8 -*-
"""检查图片是否真的带透明通道，并统计透明像素占比。"""
import sys
from PIL import Image


def check(path: str) -> None:
    im = Image.open(path)
    print(f"{path}")
    print(f"  格式={im.format} 模式={im.mode} 尺寸={im.size}")
    if im.mode in ("RGBA", "LA") or (im.mode == "P" and "transparency" in im.info):
        rgba = im.convert("RGBA")
        alpha = rgba.getchannel("A")
        hist = alpha.histogram()
        total = im.size[0] * im.size[1]
        transparent = sum(hist[:16])      # alpha < 16
        opaque = sum(hist[240:])          # alpha > 240
        print(f"  透明像素 {transparent / total:.1%}  不透明 {opaque / total:.1%}")
    else:
        print("  ❌ 没有 alpha 通道（白底）")


if __name__ == "__main__":
    for p in sys.argv[1:]:
        check(p)
