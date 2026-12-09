#ifndef RELIC_DEF_H
#define RELIC_DEF_H

#include <string>
#include <vector>

#include "Card/CardDef.h"

enum class RelicRarity
{
    STARTER,
    COMMON,
    UNCOMMON,
    RARE,
    BOSS,
    SHOP
};

enum class RelicTrigger
{
    NONE,
    ON_PICKUP,
    ON_BATTLE_START,
    ON_TURN_START,
    ON_CARD_PLAYED,
    ON_PLAYER_HP_LOSS,
    ON_ENEMY_KILLED,
    ON_TURN_END,
    ON_BATTLE_VICTORY
};

enum class RelicCardFilter
{
    ANY,
    ATTACK,
    SKILL,
    POWER
};

enum class RelicTargetScope
{
    SELF,
    NEXT_ALLY,
    ALL_ALLIES,
    ATTACKER_ENEMY,
    ALL_ENEMIES,
    RANDOM_ENEMY
};

enum class RelicEffectType
{
    BLOCK,
    DRAW,
    GAIN_ENERGY,
    HEAL,
    FIXED_DAMAGE,
    APPLY_STATUS,
    GAIN_GOLD,
    MODIFY_MAX_HP
};

struct RelicEffect
{
    RelicEffectType type = RelicEffectType::BLOCK;
    RelicTargetScope scope = RelicTargetScope::SELF;
    int value = 0;
    StatusType status = StatusType::STRENGTH;  // 仅 APPLY_STATUS 效果读取
};

struct RelicDef
{
    std::string id;
    std::string name;
    std::string description;
    RelicRarity rarity = RelicRarity::COMMON;
    std::string pool;
    std::string starterFor;

    RelicTrigger trigger = RelicTrigger::NONE;
    RelicCardFilter cardFilter = RelicCardFilter::ANY;
    int threshold = 0;
    bool firstTurnOnly = false;
    bool oncePerBattle = false;
    int passiveMaxEnergy = 0;
    int passiveDrawPerTurn = 0;
    std::vector<RelicEffect> effects;
};

#endif // RELIC_DEF_H
