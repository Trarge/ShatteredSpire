#include "Rules/PowerHooks.h"

#include "Battle/Battle.h"
#include "Card/CardDatabase.h"
#include "cocos2d.h"

USING_NS_CC;

PowerHooks& PowerHooks::instance()
{
    static PowerHooks hooks;
    return hooks;
}

// ---- 回合开始 ----
void PowerHooks::onTurnStart(Battle& battle, PlayerSlot& slot)
{
    Character& c = slot.character;

    // 恶魔形态：每回合获得力量
    if (const int v = c.power("demon_form")) c.strength += v;

    // 残忍：失去 1 点生命并抽牌
    if (const int v = c.power("brutality")) {
        battle.loseHp(slot, 1);
        battle.drawCards(slot, v);
    }

    // 狂暴：获得 2 点能量和 1 层易伤
    if (c.power("berserk")) {
        c.energy += 2;
        c.vulnerable += 1;
    }
}

// ---- 回合结束（调用时护甲已清，所以这里加的格挡能保留到敌方回合）----
void PowerHooks::onTurnEnd(Battle& battle, PlayerSlot& slot)
{
    Character& c = slot.character;

    // 金属化：获得格挡（会再触发主宰）
    if (const int v = c.power("metallicize")) battle.gainBlock(slot, v);

    // 自燃：失去 1 点生命，对所有敌人造成伤害
    if (const int v = c.power("combust")) {
        battle.loseHp(slot, 1);
        battle.damageAllEnemies(v);
    }
}

// ---- 获得格挡 ----
void PowerHooks::onGainBlock(Battle& battle, PlayerSlot& slot, int /*amount*/)
{
    // 主宰：获得格挡时对随机敌人造成伤害
    if (const int v = slot.character.power("juggernaut")) battle.damageRandomEnemy(v);
}

// ---- 失去生命 ----
void PowerHooks::onLoseHp(Battle& /*battle*/, PlayerSlot& slot, int /*amount*/)
{
    // 破裂：失去生命时获得力量
    if (const int v = slot.character.power("rupture")) slot.character.strength += v;
}

// ---- 有牌被消耗 ----
void PowerHooks::onExhaust(Battle& battle, PlayerSlot& slot)
{
    Character& c = slot.character;

    // 无痛：获得格挡
    if (const int v = c.power("feel_no_pain")) battle.gainBlock(slot, v);

    // 黑暗之拥：抽牌
    if (const int v = c.power("dark_embrace")) battle.drawCards(slot, v);
}

// ---- 抽到牌（只对状态牌/诅咒生效）----
void PowerHooks::onCardDrawn(Battle& battle, PlayerSlot& slot, const CardInstance& drawn)
{
    const CardDef* d = CardDatabase::instance().find(drawn.defId);
    if (!d) return;
    if (d->type != CardType::STATUS && d->type != CardType::CURSE) return;

    Character& c = slot.character;

    // 进化：再抽牌
    if (const int v = c.power("evolve")) battle.drawCards(slot, v);

    // 火焰吐息：对所有敌人造成伤害
    if (const int v = c.power("fire_breathing")) battle.damageAllEnemies(v);
}

// ---- 打出攻击牌 ----
void PowerHooks::onAttackPlayed(Battle& battle, PlayerSlot& slot)
{
    // 暴怒：获得格挡
    if (const int v = slot.character.power("rage")) battle.gainBlock(slot, v);
}
