#ifndef ENEMY_DEF_H
#define ENEMY_DEF_H

#include <string>
#include <vector>
#include "Card/CardDef.h"   // StatusType

// 怪物等级：决定它出现在普通/精英/首领遭遇里
enum class EnemyRole {
    NORMAL,   // 小怪
    ELITE,    // 精英
    BOSS      // 首领
};

// 敌人的一次行动
enum class EnemyActionType {
    ATTACK,   // 对随机（以后改成按仇恨）玩家造成 value × times 伤害
    BLOCK,    // 自己获得 value 点格挡
    BUFF,     // 自己获得 status 状态 value 层
    ADD_CARD  // 向玩家牌堆加入 cardId 指定的负面牌（times 张，pile = DRAW/DISCARD/HAND）
};

enum class EnemyAttackType{
    RANDOM,
    ALL,
    PARTICULAR
};

struct EnemyAction {
    EnemyActionType type = EnemyActionType::ATTACK;
    int value = 0;                              // 伤害 / 格挡 / 状态层数
    int times = 1;                              // 多段攻击

    EnemyAttackType attackType = EnemyAttackType::RANDOM;  // 打谁：随机 / 全体 / 指定
    int target = 0;                             // attackType == PARTICULAR 时的玩家下标

    StatusType status = StatusType::STRENGTH;   // BUFF 用哪个状态

    std::string cardId;                         // ADD_CARD：要加入的卡牌 id
    std::string pile = "DISCARD";               // ADD_CARD：DRAW 随机插入抽牌堆 / DISCARD 弃牌堆
};

/**
 * @brief 敌人模板（从 json 读取，只读共享）。
 */
struct EnemyDef {
    std::string id;        // "cultist"
    std::string name;      // "邪教徒"
    EnemyRole role = EnemyRole::NORMAL; // 小怪/精英/首领
    int maxHp = 20;
    std::vector<EnemyAction> actions;   // 循环执行
};

#endif // ENEMY_DEF_H
