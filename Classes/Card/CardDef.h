// 对所有卡的信息
#ifndef CARDDEF
#define CARDDEF

#include <string>
#include <vector>

enum class CardType     { ATTACK, SKILL, POWER, STATUS, CURSE };
enum class CardRarity   { BASIC, COMMON, UNCOMMON, RARE };
enum class TargetType  { NONE, SELF, SINGLE_ENEMY, ALL_ENEMY, RANDOM_ENEMY };
enum class EffectType   { DAMAGE, BLOCK, DRAW, GAIN_ENERGY, APPLY_STATUS, HEAL, TRANSFORM, DELIVER };
enum class StatusType   { STRENGTH, DEXTERITY, VULNERABLE, WEAK, POISON };

struct CardEffect{
    EffectType type ;
    int  value;         // 基础值；DELIVER 时 = 目标队友下标（-1 = 随机队友，不含自己）
    int  valueUpgraded;       // 升级后的值（-1 表示不变）
    int  times;         // 多段：如「5 点伤害 × 3」
    TargetType target;
    StatusType status;
    int  duration;         // 状态层数
    std::string attribute; // TRANSFORM 用：要改的属性名
    std::string valueFrom; // 动态数值来源（DAMAGE 用）：BLOCK / ENERGY / HAND_SIZE；空 = 只用 value
                           //   STRENGTH / DEXTERITY / MAX_HP / HP / MAX_ENERGY / ENERGY / BLOCK
                           //   留空则回退到 status 字段（把 status 当作属性）
};

struct CardDef{
    std::string uid;     // "strick"
    std::string name;   // "打击"
    std::string description;    // 卡牌描述
    CardType type;      // 牌类型
    CardRarity rarity;
    std::string pool;   // 所属卡池：ironclad / silent / colorless（不写则用文件名）
    TargetType target;
    int cost;
    int costUpgraded;
    bool exhaust;       // 是否消耗
    bool ethereal;      // 是否虚无
    bool canUpgrade;    // 是否可以升级
    std::vector<CardEffect> effects;
};

#endif
