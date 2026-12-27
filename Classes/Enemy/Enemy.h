#ifndef ENEMY_H
#define ENEMY_H
// 大部分与玩家一致

#include <algorithm>
#include <string>
#include "Card/CardDef.h"   // StatusType

struct Enemy
{
    std::string defId;    // 指向 EnemyDef（"cultist"），空 = 用内置行为
    std::string name;     // "邪教徒"

    int maxHp = 0;
    int hp    = 0;
    int block = 0;

    int strength   = 0;
    int vulnerable = 0;   // 受到的伤害 ×1.5（按回合递减）
    int weak       = 0;   // 造成的伤害 ×0.75（按回合递减）
    int poison     = 0;   // 中毒：回合开始扣血，然后层数 -1
    int tmpStrength = 0;  // 临时力量（例如尖啸；敌人回合结束时到期）
    int tmpStrengthTime = 0;
    int choke = 0;        // 勒脖：本回合玩家再出牌时失去的生命
    bool corpseExplosion = false; // 尸爆：死亡时对其它敌人造成自身最大生命伤害
    int damageMultiplier = 1; // 联机按玩家人数放大每只敌人的输出，普通战斗为1

    // 敌人打玩家时用的伤害（基础 + 力量，虚弱打折）
    int outgoingDamage(int base) const
    {
        int d = std::max(0, base + strength + tmpStrength);
        if (weak > 0) d = d * 3 / 4;
        return std::max(0, d) * std::max(1, damageMultiplier);
    }

    // 承受伤害：先扣格挡，返回实际掉的血
    int takeDamage(int raw)
    {
        int dmg = std::max(0, raw);
        if (vulnerable > 0) dmg = dmg * 3 / 2;

        const int absorbed = std::min(block, dmg);
        block -= absorbed;
        hp = std::max(0, hp - (dmg - absorbed));
        return dmg - absorbed;
    }

    bool alive() const { return hp > 0; }

    // 敌人回合开始：清掉上回合留下的护甲
    // （BLOCK 行动加的护甲要保留到玩家回合，让他们打，而不是刚加就清）
    void startTurn()
    {
        block = 0;
    }

    // 敌人回合结束：回合类状态递减
    void endTurn()
    {
        if (vulnerable > 0) --vulnerable;
        if (weak > 0)       --weak;
        if (tmpStrengthTime > 0) {
            --tmpStrengthTime;
            if (tmpStrengthTime == 0) tmpStrength = 0;
        }
    }

    void addStatus(StatusType type, int stacks)
    {
        switch (type) {
        case StatusType::STRENGTH:   strength   += stacks; break;
        case StatusType::VULNERABLE: vulnerable += stacks; break;
        case StatusType::WEAK:       weak       += stacks; break;
        case StatusType::POISON:     poison     += stacks; break;
        default: break;                                    // 敏捷对敌人暂不生效
        }
    }
};

#endif // ENEMY_H
