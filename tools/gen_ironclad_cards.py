# -*- coding: utf-8 -*-
"""生成铁甲战士全卡池 JSON（基于当前引擎支持的 effect 集合）。

用法：python gen_ironclad_cards.py  ->  输出 Resource/data/cards/ironclad_full.json
"""
import json
import os
import io


def E(t, v=0, vu=-1, times=1, target=None, status=None, duration=0,
      valueFrom=None, attribute=None, pile=None, times_from_x=False):
    e = {"type": t, "value": v, "valueUpgraded": vu, "times": times}
    if target:
        e["target"] = target
    if status:
        e["status"] = status
    if duration:
        e["duration"] = duration
    if valueFrom:
        e["valueFrom"] = valueFrom
    if attribute:
        e["attribute"] = attribute
    if pile:
        e["pile"] = pile
    if times_from_x:
        e["timesFromX"] = True
    return e



def card(uid, name, typ, rarity, target, cost, desc, effects,
         cost_up=-1, exhaust=False, ethereal=False, can_up=True, note=None,
         x_cost=False, unplayable=False):
    d = {
        "uid": uid,
        "name": name,
        "description": desc,
        "type": typ,
        "rarity": rarity,
        "target": target,
        "cost": cost,
        "costUpgraded": cost_up,
        "canUpgrade": can_up,
    }
    # 关键字统一放数组里（不再用 boolean 字段）
    keywords = []
    if exhaust:     keywords.append("EXHAUST")
    if ethereal:    keywords.append("ETHEREAL")
    if unplayable:  keywords.append("UNPLAYABLE")
    if x_cost:      keywords.append("XCOST")
    if keywords:
        d["keywords"] = keywords
    d["effects"] = effects
    if note:
        d["note"] = note
    return d


CARDS = []

# ---------------- 基础牌 ----------------
CARDS += [
    card("ic_strike", "打击", "ATTACK", "BASIC", "SINGLE_ENEMY", 1,
         "造成 {0} 点伤害。", [E("DAMAGE", 6, 9)]),
    card("ic_defend", "防御", "SKILL", "BASIC", "NONE", 1,
         "获得 {0} 点格挡。", [E("BLOCK", 5, 8)]),
    card("ic_bash", "重击", "ATTACK", "BASIC", "SINGLE_ENEMY", 2,
         "造成 {0} 点伤害，给予 {1} 层易伤。",
         [E("DAMAGE", 8, 10), E("APPLY_STATUS", 2, 3, status="VULNERABLE")]),
]

# ---------------- 普通牌 ----------------
CARDS += [
    card("ic_anger", "愤怒", "ATTACK", "COMMON", "SINGLE_ENEMY", 1, cost_up=0,
         desc="造成 {0} 点伤害。",
         effects=[E("DAMAGE", 6, 8)],
         note="原版会把一张复制加入弃牌堆，引擎暂无「复制卡牌」效果"),
    card("ic_armaments", "武装", "SKILL", "COMMON", "SELF", 1,
         "获得 {0} 点格挡。", [E("BLOCK", 5, 7)],
         note="原版升级手牌一张，引擎暂无「升级手牌」效果"),
    card("ic_body_slam", "全身撞击", "ATTACK", "COMMON", "SINGLE_ENEMY", 1, cost_up=0,
         desc="造成等同于格挡的伤害。",
         effects=[E("DAMAGE", 0, -1, valueFrom="BLOCK")]),
    card("ic_clash", "碰撞", "ATTACK", "COMMON", "SINGLE_ENEMY", 0,
         "造成 {0} 点伤害。", [E("DAMAGE", 14, 18)],
         note="原版要求手牌只有攻击牌，条件未实现"),
    card("ic_cleave", "顺劈斩", "ATTACK", "COMMON", "ALL_ENEMY", 1,
         "对所有敌人造成 {0} 点伤害。", [E("DAMAGE", 8, 11, target="ALL_ENEMY")]),
    card("ic_clothesline", "晾衣绳", "ATTACK", "COMMON", "SINGLE_ENEMY", 2,
         "造成 {0} 点伤害，给予 {1} 层虚弱。",
         [E("DAMAGE", 12, 14), E("APPLY_STATUS", 2, 3, status="WEAK")]),
    card("ic_flex", "屈伸", "SKILL", "COMMON", "SELF", 0,
         "获得 {0} 点临时力量（本回合）。",
         [E("APPLY_STATUS", 2, 4, status="STRENGTH", duration=1)]),
    card("ic_havoc", "浩劫", "SKILL", "COMMON", "SELF", 1,
         "抽 {0} 张牌。", [E("DRAW", 1, 1)],
         note="原版打出牌堆顶一张牌并消耗，引擎无此效果，改为抽 1 张"),
    card("ic_headbutt", "头槌", "ATTACK", "COMMON", "SINGLE_ENEMY", 1,
         "造成 {0} 点伤害，抽 {1} 张牌。",
         [E("DAMAGE", 9, 12), E("DRAW", 1, 1)],
         note="原版把弃牌堆一张放回牌堆顶，改为抽 1 张"),
    card("ic_heavy_blade", "重刃", "ATTACK", "COMMON", "SINGLE_ENEMY", 2,
         "造成 {0} 点伤害。", [E("DAMAGE", 14, 18)],
         note="原版力量 ×3（升级 ×5），倍率未实现，只吃一次力量"),
    card("ic_iron_wave", "铁斩波", "ATTACK", "COMMON", "SINGLE_ENEMY", 1,
         "造成 {0} 点伤害，获得 {1} 点格挡。",
         [E("DAMAGE", 5, 7), E("BLOCK", 5, 7)]),
    card("ic_perfected_strike", "完美打击", "ATTACK", "COMMON", "SINGLE_ENEMY", 2,
         "造成 {0} 点伤害。", [E("DAMAGE", 6, 9)],
         note="原版每张带「打击」的牌 +2/3，未实现"),
    card("ic_pommel_strike", "剑柄打击", "ATTACK", "COMMON", "SINGLE_ENEMY", 1,
         "造成 {0} 点伤害，抽 {1} 张牌。",
         [E("DAMAGE", 9, 10), E("DRAW", 1, 2)]),
    card("ic_shrug_it_off", "耸肩无视", "SKILL", "COMMON", "SELF", 1,
         "获得 {0} 点格挡，抽 1 张牌。",
         [E("BLOCK", 8, 11), E("DRAW", 1, 1)]),
    card("ic_sword_boomerang", "回旋剑", "ATTACK", "COMMON", "SINGLE_ENEMY", 1,
         "造成 {0} 点伤害 {1} 次。",
         [E("DAMAGE", 3, 4, times=3)],
         note="原版随机目标，改为固定目标"),
    card("ic_thunderclap", "闪电霹雳", "ATTACK", "COMMON", "ALL_ENEMY", 1,
         "对所有敌人造成 {0} 点伤害。", [E("DAMAGE", 4, 7, target="ALL_ENEMY")],
         note="原版还会给所有敌人 1 层易伤；APPLY_STATUS 目前只支持单体，已省略"),
    card("ic_true_grit", "真正的勇气", "SKILL", "COMMON", "SELF", 1,
         "获得 {0} 点格挡。", [E("BLOCK", 7, 9)],
         note="原版随机消耗一张手牌，引擎无「消耗手牌」效果"),
    card("ic_twin_strike", "双重打击", "ATTACK", "COMMON", "SINGLE_ENEMY", 1,
         "造成 {0} 点伤害 {1} 次。", [E("DAMAGE", 5, 7, times=2)]),
    card("ic_warcry", "战吼", "SKILL", "COMMON", "SELF", 0,
         "抽 {0} 张牌。", [E("DRAW", 1, 2)],
         note="原版把一张手牌放回牌堆顶，未实现"),
    card("ic_wild_strike", "狂野打击", "ATTACK", "COMMON", "SINGLE_ENEMY", 1,
         "造成 {0} 点伤害。", [E("DAMAGE", 12, 17)],
         note="原版会往弃牌堆加入一张「伤口」，引擎无「生成卡牌」效果"),
]

# ---------------- 罕见牌 ----------------
CARDS += [
    card("ic_battle_trance", "战斗三味线", "SKILL", "UNCOMMON", "SELF", 0,
         "抽 {0} 张牌，本回合不能再抽牌。",
         [E("DRAW", 3, 4), E("LOCK", attribute="NO_DRAW")]),
    card("ic_blood_for_blood", "血债血偿", "ATTACK", "UNCOMMON", "SINGLE_ENEMY", 4, cost_up=3,
         desc="造成 {0} 点伤害。", effects=[E("DAMAGE", 18, 22)],
         note="原版每失去 1 点生命费用 -1，未实现"),
    card("ic_bloodletting", "放血", "SKILL", "UNCOMMON", "SELF", 0,
         "失去 3 点生命，获得 {0} 点能量。",
         [E("TRANSFORM", -3, -3, attribute="HP"), E("GAIN_ENERGY", 2, 3)]),
    card("ic_burning_pact", "燃烧契约", "SKILL", "UNCOMMON", "SELF", 1,
         "抽 {0} 张牌。", [E("DRAW", 2, 3)],
         note="原版消耗一张手牌，引擎无此效果"),
    card("ic_carnage", "杀戮", "ATTACK", "UNCOMMON", "SINGLE_ENEMY", 2,
         "造成 {0} 点伤害。", [E("DAMAGE", 20, 28)], ethereal=True),
    card("ic_combust", "自燃", "POWER", "UNCOMMON", "SELF", 1,
         "（暂未实现）", [E("BLOCK", 0)],
         note="每回合失去 1 点生命并对所有敌人造成 5/7 伤害；引擎没有「回合结束时触发」的能力机制"),
    card("ic_dark_embrace", "黑暗之拥", "POWER", "UNCOMMON", "SELF", 2,
         "（暂未实现）", [E("BLOCK", 0)],
         note="每消耗一张牌抽 1 张；引擎没有「能力触发」机制"),
    card("ic_disarm", "缴械", "SKILL", "UNCOMMON", "SINGLE_ENEMY", 1,
         "使目标失去 {0} 点力量。",
         [E("TRANSFORM", -2, -3, target="SINGLE_ENEMY", attribute="STRENGTH")],
         exhaust=True),
    card("ic_dropkick", "飞踢", "ATTACK", "UNCOMMON", "SINGLE_ENEMY", 1,
         "造成 {0} 点伤害，获得 1 点能量，抽 1 张牌。",
         [E("DAMAGE", 5, 8), E("GAIN_ENERGY", 1, 1), E("DRAW", 1, 1)],
         note="原版需目标有易伤才给能量/抽牌，条件未实现"),
    card("ic_dual_wield", "二刀流", "SKILL", "UNCOMMON", "SELF", 1,
         "（暂未实现）", [E("BLOCK", 0)],
         note="复制手牌中的攻击/能力牌；引擎没有「生成卡牌」能力"),
    card("ic_entrench", "坚守", "SKILL", "UNCOMMON", "SELF", 2, cost_up=1,
         desc="（暂未实现）", effects=[E("BLOCK", 0)],
         note="翻倍当前格挡；引擎没有「按当前值翻倍」效果"),
    card("ic_evolve", "进化", "POWER", "UNCOMMON", "SELF", 1,
         "（暂未实现）", [E("BLOCK", 0)],
         note="抽到状态牌时抽 1 张；引擎没有「能力触发」机制"),
    card("ic_feel_no_pain", "无痛", "POWER", "UNCOMMON", "SELF", 1,
         "（暂未实现）", [E("BLOCK", 0)],
         note="消耗牌时获得格挡；引擎没有「能力触发」机制"),
    card("ic_fire_breathing", "火焰吐息", "POWER", "UNCOMMON", "SELF", 1,
         "（暂未实现）", [E("BLOCK", 0)],
         note="抽到状态牌时造成伤害；引擎没有「能力触发」机制"),
    card("ic_flame_barrier", "火焰屏障", "SKILL", "UNCOMMON", "SELF", 2,
         "获得 {0} 点格挡。", [E("BLOCK", 12, 16)],
         note="原版还有反伤，引擎无「荆棘」属性"),
    card("ic_ghostly_armor", "幽魂护甲", "SKILL", "UNCOMMON", "SELF", 1,
         "获得 {0} 点格挡。", [E("BLOCK", 10, 13)], ethereal=True),
    card("ic_hemokinesis", "血液沸腾", "ATTACK", "UNCOMMON", "SINGLE_ENEMY", 1,
         "失去 2 点生命，造成 {0} 点伤害。",
         [E("TRANSFORM", -2, -2, attribute="HP", target="SELF"), E("DAMAGE", 15, 20)]),
    card("ic_infernal_blade", "地狱之刃", "SKILL", "UNCOMMON", "SELF", 1,
         "（暂未实现）", [E("BLOCK", 0)],
         note="随机生成一张攻击牌；引擎没有「生成卡牌」能力"),
    card("ic_inflame", "燃烧", "POWER", "UNCOMMON", "SELF", 1,
         "获得 {0} 点力量。", [E("APPLY_STATUS", 2, 3, status="STRENGTH")]),
    card("ic_intimidate", "威吓", "SKILL", "UNCOMMON", "SINGLE_ENEMY", 0,
         "给予 {0} 层虚弱。", [E("APPLY_STATUS", 1, 2, status="WEAK")],
         exhaust=True,
         note="原版作用于所有敌人；APPLY_STATUS 目前只支持单体，改为单体"),
    card("ic_metallicize", "金属化", "POWER", "UNCOMMON", "SELF", 1,
         "（暂未实现）", [E("BLOCK", 0)],
         note="回合结束获得格挡；引擎没有「能力触发」机制"),
    card("ic_power_through", "强行突破", "SKILL", "UNCOMMON", "SELF", 1,
         "获得 {0} 点格挡。", [E("BLOCK", 15, 20)],
         note="原版往弃牌堆加入 2 张「伤口」，引擎无「生成卡牌」效果"),
    card("ic_pummel", "猛击", "ATTACK", "UNCOMMON", "SINGLE_ENEMY", 1,
         "造成 {0} 点伤害 {1} 次。", [E("DAMAGE", 2, 3, times=4)], exhaust=True),
    card("ic_rage", "暴怒", "SKILL", "UNCOMMON", "SELF", 0,
         "（暂未实现）", [E("BLOCK", 0)],
         note="本回合每打出一张攻击牌获得格挡；引擎没有「能力触发」机制"),
    card("ic_rampage", "暴走", "ATTACK", "UNCOMMON", "SINGLE_ENEMY", 1,
         "造成 {0} 点伤害。", [E("DAMAGE", 8, 10)],
         note="原版每次打出本场伤害 +5/8，引擎没有「卡牌自身成长」机制"),
    card("ic_reckless_charge", "鲁莽冲锋", "ATTACK", "UNCOMMON", "SINGLE_ENEMY", 0,
         "造成 {0} 点伤害。", [E("DAMAGE", 7, 10)],
         note="原版往抽牌堆加入一张「眩晕」，引擎无「生成卡牌」效果"),
    card("ic_rupture", "破裂", "POWER", "UNCOMMON", "SELF", 1,
         "（暂未实现）", [E("BLOCK", 0)],
         note="失去生命时获得力量；引擎没有「能力触发」机制"),
    card("ic_searing_blow", "灼烧打击", "ATTACK", "UNCOMMON", "SINGLE_ENEMY", 2,
         "造成 {0} 点伤害。", [E("DAMAGE", 12, 16)],
         note="原版每次升级 +4，引擎的升级值只支持一档"),
    card("ic_second_wind", "再生", "SKILL", "UNCOMMON", "SELF", 1,
         "获得 {0} 点格挡。", [E("BLOCK", 5, 7)],
         note="原版消耗所有非攻击牌、每张获得格挡，引擎无「消耗手牌」效果"),
    card("ic_seeing_red", "见红", "SKILL", "UNCOMMON", "SELF", 1,
         "获得 {0} 点能量。", [E("GAIN_ENERGY", 2, 3)], exhaust=True),
    card("ic_sentinel", "哨卫", "SKILL", "UNCOMMON", "SELF", 1,
         "获得 {0} 点格挡。", [E("BLOCK", 5, 8)],
         note="原版被消耗时获得 2/3 能量，未实现"),
    card("ic_sever_soul", "断魂", "ATTACK", "UNCOMMON", "SINGLE_ENEMY", 2,
         "造成 {0} 点伤害。", [E("DAMAGE", 16, 22)],
         note="原版消耗所有非攻击牌，引擎无「消耗手牌」效果"),
    card("ic_shockwave", "冲击波", "SKILL", "UNCOMMON", "SINGLE_ENEMY", 2,
         "给予 {0} 层虚弱和易伤。",
         [E("APPLY_STATUS", 3, 5, status="WEAK"),
          E("APPLY_STATUS", 3, 5, status="VULNERABLE")],
         exhaust=True,
         note="原版作用于所有敌人；APPLY_STATUS 目前只支持单体，改为单体"),
    card("ic_spot_weakness", "看破弱点", "SKILL", "UNCOMMON", "SELF", 1,
         "获得 {0} 点力量。", [E("APPLY_STATUS", 3, 4, status="STRENGTH")],
         note="原版需目标处于攻击意图才触发，条件未实现，改为必定获得"),
    card("ic_uppercut", "上勾拳", "ATTACK", "UNCOMMON", "SINGLE_ENEMY", 2,
         "造成 {0} 点伤害，给予 {1} 层虚弱和 {2} 层易伤。",
         [E("DAMAGE", 13, 13),
          E("APPLY_STATUS", 1, 2, status="WEAK"),
          E("APPLY_STATUS", 1, 2, status="VULNERABLE")]),
    card("ic_whirlwind", "旋风斩", "ATTACK", "UNCOMMON", "ALL_ENEMY", 3,
         "对所有敌人造成 {0} 点伤害 {1} 次。",
         [E("DAMAGE", 5, 8, times=3, target="ALL_ENEMY")],
         note="原版 X 费用（打 X 次），引擎不支持 X 费用，改为固定 3 费 3 次"),
]

# ---------------- 稀有牌 ----------------
CARDS += [
    card("ic_barricade", "壁垒", "POWER", "RARE", "SELF", 3, cost_up=2,
         desc="（暂未实现）", effects=[E("BLOCK", 0)],
         note="格挡不再在回合开始清除；引擎没有「能力触发/规则修改」机制"),
    card("ic_berserk", "狂暴", "POWER", "RARE", "SELF", 0,
         "（暂未实现）", [E("BLOCK", 0)],
         note="每回合 +2 能量并获得易伤；引擎没有「能力触发」机制"),
    card("ic_bludgeon", "重锤", "ATTACK", "RARE", "SINGLE_ENEMY", 3,
         "造成 {0} 点伤害。", [E("DAMAGE", 32, 42)]),
    card("ic_brutality", "残忍", "POWER", "RARE", "SELF", 0,
         "（暂未实现）", [E("BLOCK", 0)],
         note="每回合失去 1 生命并抽 1 张；引擎没有「能力触发」机制"),
    card("ic_corruption", "腐化", "POWER", "RARE", "SELF", 3, cost_up=2,
         desc="（暂未实现）", effects=[E("BLOCK", 0)],
         note="技能牌费用变 0 且被消耗；引擎没有「修改卡牌费用」机制"),
    card("ic_demon_form", "恶魔形态", "POWER", "RARE", "SELF", 3, cost_up=2,
         desc="（暂未实现）", effects=[E("BLOCK", 0)],
         note="每回合获得力量；引擎没有「能力触发」机制"),
    card("ic_double_tap", "双发", "SKILL", "RARE", "SELF", 1,
         "（暂未实现）", [E("BLOCK", 0)],
         note="下一张攻击牌打出两次；引擎没有「卡牌重复结算」机制"),
    card("ic_exhume", "掘墓", "SKILL", "RARE", "SELF", 1, cost_up=0,
         desc="（暂未实现）", effects=[E("BLOCK", 0)], exhaust=True,
         note="把一张已消耗的牌拿回手牌；引擎没有「回收消耗牌」效果"),
    card("ic_feed", "进食", "ATTACK", "RARE", "SINGLE_ENEMY", 1,
         "造成 {0} 点伤害，最大生命 +{1}。",
         [E("DAMAGE", 10, 12), E("TRANSFORM", 3, 4, attribute="MAX_HP")],
         exhaust=True,
         note="原版只在击杀时加最大生命，条件未实现（改为必定加）"),
    card("ic_fiend_fire", "恶魔之火", "ATTACK", "RARE", "SINGLE_ENEMY", 2,
         "造成 {0} 点伤害。", [E("DAMAGE", 7, 10)],
         note="原版消耗整手牌、每张造成伤害，引擎无「消耗手牌」效果"),
    card("ic_immolate", "献祭", "ATTACK", "RARE", "ALL_ENEMY", 2,
         "对所有敌人造成 {0} 点伤害。", [E("DAMAGE", 21, 28, target="ALL_ENEMY")],
         note="原版往弃牌堆加入一张「燃烧」，引擎无「生成卡牌」效果"),
    card("ic_impervious", "铜墙铁壁", "SKILL", "RARE", "SELF", 2,
         "获得 {0} 点格挡。", [E("BLOCK", 30, 40)], exhaust=True),
    card("ic_juggernaut", "主宰", "POWER", "RARE", "SELF", 2,
         "（暂未实现）", [E("BLOCK", 0)],
         note="每次获得格挡时造成伤害；引擎没有「能力触发」机制"),
    card("ic_limit_break", "突破极限", "SKILL", "RARE", "SELF", 1, cost_up=0,
         desc="获得 {0} 点力量。", effects=[E("APPLY_STATUS", 3, 3, status="STRENGTH")],
         exhaust=True,
         note="原版是力量翻倍；引擎没有「按当前值翻倍」效果，改为固定 +3"),
    card("ic_offering", "供奉", "SKILL", "RARE", "SELF", 0,
         "失去 6 点生命，获得 2 点能量，抽 {0} 张牌。",
         [E("TRANSFORM", -6, -6, attribute="HP"),
          E("GAIN_ENERGY", 2, 2),
          E("DRAW", 3, 5)]),
    card("ic_reaper", "收割", "ATTACK", "RARE", "ALL_ENEMY", 2,
         "对所有敌人造成 {0} 点伤害，回复 {1} 点生命。",
         [E("DAMAGE", 4, 5, target="ALL_ENEMY"), E("HEAL", 4, 5)],
         exhaust=True,
         note="原版按造成的总伤害回血，引擎没有「伤害转治疗」效果，改为固定回复"),
]



# ---------------- 新机制回填 ----------------
# 持续型能力 / 消耗手牌 / 生成卡牌 / X 费 / 翻倍

# 状态牌（由 ADD_CARD 生成；unplayable = 不可打出）
CARDS += [
    card("ic_wound", "伤口", "STATUS", "BASIC", "NONE", 0, "（状态牌，无法打出）",
         [E("BLOCK", 0)], unplayable=True),
    card("ic_dazed", "眩晕", "STATUS", "BASIC", "NONE", 0, "（状态牌，无法打出）",
         [E("BLOCK", 0)], unplayable=True),
    card("ic_burn", "燃烧", "STATUS", "BASIC", "NONE", 0, "（状态牌，无法打出）",
         [E("BLOCK", 0)], unplayable=True),
]


def _replace(c):
    for i, x in enumerate(CARDS):
        if x["uid"] == c["uid"]:
            CARDS[i] = c
            return
    CARDS.append(c)


# —— 持续型能力（POWER 牌，靠 Battle 的触发点生效）——
_replace(card("ic_combust", "自燃", "POWER", "UNCOMMON", "SELF", 1,
              "每回合结束时失去 1 点生命，对所有敌人造成 {0} 点伤害。",
              [E("GRANT_POWER", 5, 7, attribute="combust")]))
_replace(card("ic_dark_embrace", "黑暗之拥", "POWER", "UNCOMMON", "SELF", 2,
              "每当一张牌被消耗，抽 {0} 张牌。",
              [E("GRANT_POWER", 1, 2, attribute="dark_embrace")]))
_replace(card("ic_evolve", "进化", "POWER", "UNCOMMON", "SELF", 1,
              "每当抽到状态牌，抽 {0} 张牌。",
              [E("GRANT_POWER", 1, 2, attribute="evolve")]))
_replace(card("ic_feel_no_pain", "无痛", "POWER", "UNCOMMON", "SELF", 1,
              "每当一张牌被消耗，获得 {0} 点格挡。",
              [E("GRANT_POWER", 3, 4, attribute="feel_no_pain")]))
_replace(card("ic_fire_breathing", "火焰吐息", "POWER", "UNCOMMON", "SELF", 1,
              "每当抽到状态牌，对所有敌人造成 {0} 点伤害。",
              [E("GRANT_POWER", 6, 10, attribute="fire_breathing")]))
_replace(card("ic_metallicize", "金属化", "POWER", "UNCOMMON", "SELF", 1,
              "回合结束时获得 {0} 点格挡。",
              [E("GRANT_POWER", 3, 4, attribute="metallicize")]))
_replace(card("ic_rage", "暴怒", "POWER", "UNCOMMON", "SELF", 0,
              "本回合每当打出攻击牌，获得 {0} 点格挡。",
              [E("GRANT_POWER", 3, 5, attribute="rage")],
              note="能力在回合结束后清除（原版只持续本回合）"))
_replace(card("ic_rupture", "破裂", "POWER", "UNCOMMON", "SELF", 1,
              "每当失去生命，获得 {0} 点力量。",
              [E("GRANT_POWER", 1, 2, attribute="rupture")]))
_replace(card("ic_barricade", "壁垒", "POWER", "RARE", "SELF", 3, cost_up=2,
              desc="格挡不再在回合结束时消失。",
              effects=[E("GRANT_POWER", 1, 1, attribute="barricade")]))
_replace(card("ic_berserk", "狂暴", "POWER", "RARE", "SELF", 0,
              "每回合开始获得 2 点能量和 1 层易伤。",
              [E("GRANT_POWER", 1, 1, attribute="berserk")]))
_replace(card("ic_brutality", "残忍", "POWER", "RARE", "SELF", 0,
              "每回合开始失去 1 点生命并抽 {0} 张牌。",
              [E("GRANT_POWER", 1, 1, attribute="brutality")]))
_replace(card("ic_corruption", "腐化", "POWER", "RARE", "SELF", 3, cost_up=2,
              desc="技能牌费用变为 0，打出后消耗。",
              effects=[E("GRANT_POWER", 1, 1, attribute="corruption")]))
_replace(card("ic_demon_form", "恶魔形态", "POWER", "RARE", "SELF", 3, cost_up=2,
              desc="每回合开始获得 {0} 点力量。",
              effects=[E("GRANT_POWER", 2, 3, attribute="demon_form")]))
_replace(card("ic_juggernaut", "主宰", "POWER", "RARE", "SELF", 2,
              "每当获得格挡，对随机敌人造成 {0} 点伤害。",
              [E("GRANT_POWER", 5, 7, attribute="juggernaut")]))

# —— 消耗手牌 ——
_replace(card("ic_true_grit", "真正的勇气", "SKILL", "COMMON", "SELF", 1,
              "获得 {0} 点格挡，消耗一张手牌。",
              [E("BLOCK", 7, 9), E("EXHAUST_HAND", 1, 1, attribute="ALL")],
              note="原版随机消耗，这里按手牌顺序取第一张"))
_replace(card("ic_burning_pact", "燃烧契约", "SKILL", "UNCOMMON", "SELF", 1,
              "消耗一张手牌，抽 {0} 张牌。",
              [E("EXHAUST_HAND", 1, 1, attribute="ALL"), E("DRAW", 2, 3)]))
_replace(card("ic_second_wind", "再生", "SKILL", "UNCOMMON", "SELF", 1,
              "消耗所有非攻击牌，每张获得 {0} 点格挡。",
              [E("EXHAUST_HAND", 5, 7, attribute="NON_ATTACK", valueFrom="BLOCK_PER_CARD")]))
_replace(card("ic_sever_soul", "断魂", "ATTACK", "UNCOMMON", "SINGLE_ENEMY", 2,
              "消耗所有非攻击牌，造成 {0} 点伤害。",
              [E("EXHAUST_HAND", 0, 0, attribute="NON_ATTACK"), E("DAMAGE", 16, 22)]))
_replace(card("ic_fiend_fire", "恶魔之火", "ATTACK", "RARE", "SINGLE_ENEMY", 2,
              "消耗整手牌，每张造成 {0} 点伤害。",
              [E("EXHAUST_HAND", 7, 10, attribute="ALL", valueFrom="DAMAGE_PER_CARD")],
              note="原版先消耗整手牌再按张数造成伤害（同一效果内完成）"))

# —— 生成卡牌 ——
_replace(card("ic_anger", "愤怒", "ATTACK", "COMMON", "SINGLE_ENEMY", 1, cost_up=0,
              desc="造成 {0} 点伤害，将本牌的一张复制加入弃牌堆。",
              effects=[E("DAMAGE", 6, 8), E("ADD_CARD", 0, -1, attribute="$SELF", pile="DISCARD")]))
_replace(card("ic_wild_strike", "狂野打击", "ATTACK", "COMMON", "SINGLE_ENEMY", 1,
              "造成 {0} 点伤害，将一张「伤口」加入弃牌堆。",
              [E("DAMAGE", 12, 17), E("ADD_CARD", 0, -1, attribute="ic_wound", pile="DISCARD")]))
_replace(card("ic_reckless_charge", "鲁莽冲锋", "ATTACK", "UNCOMMON", "SINGLE_ENEMY", 0,
              "造成 {0} 点伤害，将一张「眩晕」加入抽牌堆。",
              [E("DAMAGE", 7, 10), E("ADD_CARD", 0, -1, attribute="ic_dazed", pile="DRAW")]))
_replace(card("ic_immolate", "献祭", "ATTACK", "RARE", "ALL_ENEMY", 2,
              "对所有敌人造成 {0} 点伤害，将一张「燃烧」加入弃牌堆。",
              [E("DAMAGE", 21, 28, target="ALL_ENEMY"),
               E("ADD_CARD", 0, -1, attribute="ic_burn", pile="DISCARD")]))

# —— X 费 ——
_replace(card("ic_whirlwind", "旋风斩", "ATTACK", "UNCOMMON", "ALL_ENEMY", -1,
              "消耗全部能量，对所有敌人造成 {0} 点伤害 X 次。",
              [E("DAMAGE", 5, 8, target="ALL_ENEMY", times_from_x=True)],
              x_cost=True))

# —— 翻倍 / 力量倍率 ——
_replace(card("ic_entrench", "坚守", "SKILL", "UNCOMMON", "SELF", 2, cost_up=1,
              desc="格挡翻倍。", effects=[E("DOUBLE", 0, -1, attribute="BLOCK")]))
_replace(card("ic_limit_break", "突破极限", "SKILL", "RARE", "SELF", 1, cost_up=0,
              desc="力量翻倍。", effects=[E("DOUBLE", 0, -1, attribute="STRENGTH")],
              exhaust=True))
_replace(card("ic_heavy_blade", "重刃", "ATTACK", "COMMON", "SINGLE_ENEMY", 2,
              "造成 {0} 点伤害，力量按 3 倍计算。",
              [E("DAMAGE", 14, 18, valueFrom="STRENGTH_X_TIMES", times=3)],
              note="升级只提升基础伤害，倍率仍是 3 倍"))

# 与 ch1_cards.json 重复的牌（已有同名/同效果卡），这里跳过，避免卡池出现两份
SKIP_UIDS = {
    "ic_strike", "ic_defend", "ic_bash", "ic_cleave", "ic_twin_strike",
    "ic_pommel_strike", "ic_shrug_it_off", "ic_flex", "ic_body_slam",
}
CARDS = [c for c in CARDS if c["uid"] not in SKIP_UIDS]

def main():
    base = os.path.join("Resource", "data", "cards")
    managed = {c["uid"] for c in CARDS}

    def load(name):
        p = os.path.join(base, name)
        if not os.path.exists(p):
            return []
        with io.open(p, "r", encoding="utf-8") as f:
            return json.load(f)

    # 手写卡（打击/防御/重击…）不归生成器管理，原样保留
    existing_iron   = [c for c in load("ironclad.json") if c["uid"] not in managed]
    existing_status = [c for c in load("status.json")   if c["uid"] not in managed]

    iron   = existing_iron   + [c for c in CARDS if c["type"] not in ("STATUS", "CURSE")]
    status = existing_status + [c for c in CARDS if c["type"] in ("STATUS", "CURSE")]

    for name, cards in (("ironclad.json", iron), ("status.json", status)):
        p = os.path.join(base, name)
        with io.open(p, "w", encoding="utf-8", newline="\n") as f:
            f.write(json.dumps(cards, ensure_ascii=False, indent=4) + "\n")
        print("wrote %-40s %3d cards" % (p, len(cards)))


if __name__ == "__main__":
    main()
