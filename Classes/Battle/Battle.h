#ifndef BATTLE_H
#define BATTLE_H

#include <vector>
#include "Core/RunState.h"
#include "Core/Rng.h"
#include "Card/CardInstance.h"
#include "Enemy/Enemy.h"

enum class Phase{
    PLAYER,
    ENEMY,
    VICTORY,
    DEFEAT
};

struct BattleResult{
    bool victory = false;
    int hpLeft = 0;
    int goldEarned = 0;
};

class Battle{
public:
    Battle(RunState& runState, std::uint32_t seed);
    void addEnemy(const Enemy& enemy);
    void start();
    
    bool playCard(std::size_t handIndex, int targetIndext = -1);
    void drawToHand(int n);
    void endTurn();
    bool finished() const;
    BattleResult result() const;

    // 实现讲头n张牌从一个牌堆转移到另一个牌堆（n=0转移全部）
    void moveCards(std::vector<CardInstance>& v1,
        std::vector<CardInstance>& v2,
        int n = 0); 

    // UI
    const std::vector<CardInstance>& hand() const;   // 查看手牌堆
    const std::vector<Enemy>& enemies() const;       // 返回敌人
    int getEnergy() const;                                 // 返回剩余能量
    int getPlayerBlock() const;                            // 返回角色格挡值
    Phase getPhase() const;                                // 返回对战状态（轮到谁）
    

private:
    RunState& run;
    Rng rng;

    // 手牌堆、抽牌堆、弃牌堆、消耗牌堆
    std::vector<CardInstance> handCards, drawCards, discardCards, exhaustCards;
    std::vector<Enemy> enemies;     // 敌人堆
    int maxEnergy = 0;              // 局内最大能量
    int energy = 0;                 // 当前能量
    int cardPerTurn = 0;            // 每回合抽牌数
    int cardSum = 0;                // 总手牌数量
    int playBlock = 0;              // 当前护甲
    int turn = 0;                   // 回合数
    Phase phase = Phase::PLAYER;    // 行动方
};
#endif
