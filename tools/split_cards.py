# -*- coding: utf-8 -*-
"""把现有卡牌按类别拆分到不同文件（一次性迁移脚本）。

分类规则：
  · 角色卡    → <character>.json（ironclad.json / silent.json / …）
  · 无色卡    → colorless.json
  · 诅咒卡    → curses.json
  · 状态卡    → status.json（伤口/眩晕/燃烧这类，由卡牌生成、不可打出）

每个文件都带 pool 字段，index.json 负责挂载。
"""
import json
import os
import io

CARDS_DIR = os.path.join("Resource", "data", "cards")

# uid -> 角色（按 StS 归属；未列出的默认 ironclad）
SILENT_UIDS = {"adrenaline", "poison_blade"}


def read(path):
    if not os.path.exists(path):
        return []
    with io.open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def write(path, cards):
    body = json.dumps(cards, ensure_ascii=False, indent=4)
    with io.open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(body + "\n")
    print("wrote %-42s %3d cards" % (path, len(cards)))


def main():
    # 1. 合并旧文件（ch1_cards.json + ironclad_full.json），按 uid 去重
    merged = {}
    for name in ("ch1_cards.json", "ironclad_full.json"):
        for c in read(os.path.join(CARDS_DIR, name)):
            merged.setdefault(c["uid"], c)

    buckets = {
        "ironclad": [],
        "silent": [],
        "colorless": [],
        "curses": [],
        "status": [],
    }

    for c in merged.values():
        t = c.get("type")
        cust = c.get("colorless")
        if t == "STATUS":
            buckets["status"].append(c)
        elif t == "CURSE":
            buckets["curses"].append(c)
        elif c["uid"] in SILENT_UIDS:
            buckets["silent"].append(c)
        elif c.get("colorless"):
            buckets["colorless"].append(c)
        else:
            buckets["ironclad"].append(c)

    for pool, cards in buckets.items():
        write(os.path.join(CARDS_DIR, pool + ".json"), cards)

    # 2. 更新索引
    index = {
        "files": [
            {"path": "ironclad.json",  "pool": "ironclad"},
            {"path": "silent.json",    "pool": "silent"},
            {"path": "colorless.json", "pool": "colorless"},
            {"path": "curses.json",    "pool": "curse"},
            {"path": "status.json",    "pool": "status"},
        ]
    }
    with io.open(os.path.join(CARDS_DIR, "index.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(json.dumps(index, ensure_ascii=False, indent=4) + "\n")
    print("wrote index.json")

    # 3. 删除旧文件（避免重复加载）
    for name in ("ch1_cards.json", "ironclad_full.json"):
        p = os.path.join(CARDS_DIR, name)
        if os.path.exists(p):
            os.remove(p)
            print("removed", p)


if __name__ == "__main__":
    main()
