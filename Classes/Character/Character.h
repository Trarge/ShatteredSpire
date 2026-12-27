#ifndef SHATTERED_SPIRE_CHARACTER_H
#define SHATTERED_SPIRE_CHARACTER_H

#include <algorithm>
#include <cstdint>
#include <string>
#include <unordered_map>
#include "Card/CardDef.h"   // StatusType

/**
 * @brief 一个玩家角色在「一场战斗内」的完整状态（多人时每个玩家一个）。
 *
 * 设计要点：
 *   * 血量在这里，每个角色独立；RunState.hp 只作为「本地玩家」的镜像（战斗结束写回）。
 *   * 伤害/格挡公式集中在本文件，避免「易伤」在几十张牌里各写一遍。
 *   * 手牌不在这里（存放在 Battle 里，与 characters 下标一一对应）。
 */
struct Character
{
    std::uint32_t uid = 0;          // 玩家唯一编号：同一角色可被多人选，靠它区分
    std::string id   = "ironclad";
    std::string name = "铁甲战士";

    int maxHp = 80;
    int hp    = 80;

    int block     = 0;     // 当前格挡
    int energy    = 3;     // 当前能量
    int maxEnergy = 3;     // 每回合能量上限

    // 状态层数
    int strength   = 0;    // 力量：每次伤害 +层数
    int tmpStrength = 0;   // 临时力量
    int tmpStrengthTime = 0;    // 临时力量持续回合数
    int dexterity  = 0;    // 敏捷：每次格挡 +层数
    int tmpDexterity = 0;  // 临时敏捷
    int tmpDexterityTime = 0;   // 临时敏捷持续回合数
    int vulnerable = 0;    // 易伤：受到的伤害 ×1.5（按回合递减）
    int weak       = 0;    // 虚弱：造成的伤害 ×0.75（按回合递减）
    int poison     = 0;    // 中毒：回合开始扣血，然后层数 -1

    // 本回合限制（由 LOCK 效果设置，回合开始清除）
    bool noDrawThisTurn   = false;   // 本回合不能再抽牌
    bool noPlayThisTurn   = false;   // 本回合不能再出牌
    bool noAttackThisTurn = false;   // 本回合不能再打出攻击牌

    // 梦魇：下回合开始时加入手牌的复制
    std::string nightmareCardId;
    bool nightmareUpgraded = false;
    int  nightmareCount = 0;

    // 持续型能力（POWER 牌）：键是能力名，值是层数
    //   metallicize / combust / demon_form / juggernaut / rupture / evolve /
    //   feel_no_pain / fire_breathing / dark_embrace / brutality / berserk /
    //   barricade / corruption
    std::unordered_map<std::string, int> powers;

    int  power(const std::string& id) const
    {
        auto it = powers.find(id);
        return it == powers.end() ? 0 : it->second;
    }

    void addPower(const std::string& id, int n)
    {
        if (n == 0) return;
        int& v = powers[id];
        v += n;
        if (v <= 0) powers.erase(id);
    }

    bool alive() const { return hp > 0; }

    // ---------- 伤害 / 格挡换算 ----------

    // 我方打出去的伤害：基础值 + 力量 + 临时力量，虚弱打折
    int totalStrength() const { return strength + tmpStrength; }
    int totalDexterity() const { return dexterity + tmpDexterity; }

    int outgoingDamage(int base) const
    {
        int d = std::max(0, base + totalStrength());
        if (weak > 0) d = d * 3 / 4;
        return std::max(0, d);
    }

    // 我方受到的伤害：易伤加成（扣格挡在 takeDamage 里做）
    int incomingDamage(int raw) const
    {
        int d = std::max(0, raw);
        if (vulnerable > 0) d = d * 3 / 2;
        if (power("intangible") > 0) d = std::min(d, 1);
        return d;
    }

    // 获得格挡：基础值 + 敏捷 + 临时敏捷
    int blockGain(int base) const
    {
        return std::max(0, base + totalDexterity());
    }

    // 承受一次伤害：先扣格挡再扣血，返回「实际掉的血」
    int takeDamage(int raw)
    {
        const int dmg      = incomingDamage(raw);
        const int absorbed = std::min(block, dmg);
        block -= absorbed;

        const int lost = dmg - absorbed;
        hp = std::max(0, hp - lost);
        return lost;
    }

    // 治疗：只会加血（n <= 0 时无效）。掉血/烧血请走 Battle::loseHp（那边会触发破裂等能力）
    int heal(int n)
    {
        if (!alive() || n <= 0) return 0;
        const int before = hp;
        hp = std::min(maxHp, hp + n);
        return hp - before;
    }

    // ---------- 回合流程 ----------

    // 战斗开始：清格挡/状态、回能量；血量保留（跨战斗延续）
    void resetForBattle()
    {
        block      = 0;
        energy     = maxEnergy;
        strength   = 0;
        tmpStrength  = 0;
        tmpStrengthTime = 0;
        dexterity  = 0;
        tmpDexterity = 0;
        tmpDexterityTime = 0;
        vulnerable = 0;
        weak       = 0;
        poison     = 0;
        noDrawThisTurn   = false;
        noPlayThisTurn   = false;
        noAttackThisTurn = false;
        powers.clear();
        nightmareCardId.clear();
        nightmareUpgraded = false;
        nightmareCount = 0;
    }

    // 自己回合开始：清掉上回合留下的护甲（壁垒除外），能量回满
    // 注意：护甲必须保留到敌方回合结束，所以不在 endTurn 里清
    void startTurn()
    {
        // 残影：下回合开始时保留格挡；壁垒则永久保留
        const bool keepBlock = power("barricade") > 0 || power("blur") > 0;
        if (power("blur") > 0) addPower("blur", -1);
        if (!keepBlock) block = 0;
        energy = maxEnergy;

        // 上回合的"本回合限制"到此失效
        if (power("thorns") > 0) powers.erase("thorns");   // 荆棘只持续到下次自己回合开始
        powers.erase("discarded_this_turn");
        powers.erase("attacks_played_this_turn");
        noDrawThisTurn   = false;
        noPlayThisTurn   = false;
        noAttackThisTurn = false;
    }

    // 自己回合结束：护甲清空，回合类状态递减
    void endTurn(int turn = -1)
    {
        // 护甲在自己回合开始时清除（startTurn），这里不动，才能挡敌方回合
        if (vulnerable > 0) --vulnerable;
        if (weak > 0)       --weak;
        // 中毒在回合开始结算（Battle::applyPlayerPoison），这里不递减
        // 结束临时状态
        if(tmpDexterityTime > 0)    tmpDexterityTime--;
        if (tmpDexterityTime == 0){
            tmpDexterity = 0;
        }
        if(tmpStrengthTime > 0)     tmpStrengthTime--;
        if(tmpStrengthTime == 0){
            tmpStrength = 0;
        }
        // 无形：每次自己回合结束时层数 -1；幽灵形态每回合掉 1 点敏捷
        if (power("intangible") > 0) addPower("intangible", -1);
        if (const int wraith = power("wraith_form")) dexterity -= wraith;
    }

    void addStatus(StatusType type, int stacks)
    {
        switch (type) {
        case StatusType::STRENGTH:   strength   += stacks; break;
        case StatusType::DEXTERITY:  dexterity  += stacks; break;
        case StatusType::VULNERABLE: vulnerable += stacks; break;
        case StatusType::WEAK:       weak       += stacks; break;
        case StatusType::POISON:     poison     += stacks; break;
        }
    }
};

#endif // SHATTERED_SPIRE_CHARACTER_H
