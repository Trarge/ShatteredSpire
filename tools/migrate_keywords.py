#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""把卡牌 JSON 里的布尔关键字改成 keywords 数组（一次性迁移脚本）。

旧格式：
    "exhaust": true, "ethereal": false, "unplayable": true, "xCost": true

新格式：
    "keywords": ["EXHAUST", "UNPLAYABLE"]

用法（仓库根目录执行）：
    python tools/migrate_keywords.py
"""

import json
import os

CARD_DIR = os.path.join("Resource", "data", "cards")
FILES = ["colorless.json", "curses.json", "ironclad.json", "silent.json", "status.json"]
FLAGS = [("exhaust", "EXHAUST"), ("ethereal", "ETHEREAL"),
         ("unplayable", "UNPLAYABLE"), ("xCost", "XCOST")]


def migrate(card):
    keywords = []
    for flag, keyword in FLAGS:
        if card.pop(flag, False):
            keywords.append(keyword)

    out = {}
    for key, value in card.items():
        out[key] = value
        if key == "canUpgrade" and keywords:
            out["keywords"] = keywords
    if keywords and "keywords" not in out:
        out["keywords"] = keywords
    return out


def main():
    for name in FILES:
        path = os.path.join(CARD_DIR, name)
        with open(path, encoding="utf-8") as f:
            cards = json.load(f)

        cards = [migrate(card) for card in cards]

        with open(path, "w", encoding="utf-8", newline="\n") as f:
            json.dump(cards, f, ensure_ascii=False, indent=4)
            f.write("\n")
        print("migrated %-16s %d cards" % (name, len(cards)))


if __name__ == "__main__":
    main()
