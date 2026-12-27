// CardDef.h —— 卡牌模板（只读静态数据，从 data/cards/*.json 读取）
//   CardDef     ：模板，全局唯一（"打击"只有一份定义）
//   CardInstance：实体，牌堆里的一张具体牌（uid / 升级 / 减费）
// 约定：valueUpgraded == -1 表示升级不变；duration > 0 表示临时状态持续回合数。
#ifndef CARDDEF
#define CARDDEF

#include <cstdint>
#include <string>
#include <vector>

// 牌类型：攻击/技能/能力/状态/诅咒（腐化只影响技能，暴怒只认攻击）
enum class CardType     { ATTACK, SKILL, POWER, STATUS, CURSE };

// 稀有度：只影响奖励池与 UI
enum class CardRarity   { BASIC, COMMON, UNCOMMON, RARE };

// 目标：NONE 不需要目标；SELF 自己；SINGLE_ENEMY 需选一个敌人；ALL_ENEMY 全体；RANDOM_ENEMY 随机
enum class TargetType  { NONE, SELF, SINGLE_ENEMY, ALL_ENEMY, RANDOM_ENEMY };

// 效果类型，按 effects 数组顺序结算：
//   DAMAGE       伤害（value 基础值，times 段数，valueFrom 动态来源）
//   BLOCK        格挡（吃敏捷）
//   DRAW         抽牌（value 张数，受 10 张上限）
//   GAIN_ENERGY  加能量（value）
//   APPLY_STATUS 加状态（status 哪个，value 层数，duration>0 为临时力量/敏捷）
//   HEAL         治疗（value）
//   TRANSFORM    改属性（attribute 属性名，value 增减量，HP 负数=失去生命）
//   DELIVER      把这张牌交给队友（value = 队友下标，-1 随机；所有效果结算完后执行）
//   GRANT_POWER  获得持续型能力（attribute 能力名，value 层数）
//   EXHAUST_HAND 消耗手牌（attribute 筛选，value 张数，valueFrom 可按张数结算）
//   ADD_CARD     生成卡牌（attribute 卡牌 id 或 "$SELF"，pile 去的牌堆，times 张数）
//   DOUBLE       翻倍属性（attribute = BLOCK / STRENGTH / DEXTERITY）
//   GROW         永久成长（value = 每次打出后本牌永久 +value，按卡牌实例记在 RunState）
//   LOCK         本回合限制（attribute = NO_DRAW / NO_PLAY / NO_ATTACK，回合开始自动解除）
enum class EffectType   { DAMAGE, BLOCK, DRAW, GAIN_ENERGY, APPLY_STATUS, HEAL, TRANSFORM, DELIVER,
                           GRANT_POWER,   // 获得持续型能力（能力牌），attribute = 能力名
                           EXHAUST_HAND,  // 消耗手牌，attribute = ALL/ATTACK/NON_ATTACK
                           ADD_CARD,      // 往牌堆生成卡牌，attribute = 卡牌 id（"$SELF" = 本牌复制）
                           DOUBLE,        // 翻倍某个属性，attribute = BLOCK/STRENGTH/DEXTERITY
                           GROW,          // 永久成长：每打出一次，本牌数值永久 +value
                           LOCK,          // 本回合限制：attribute = NO_DRAW/NO_PLAY/NO_ATTACK
                           UPGRADE_HAND,  // 随机升级手牌（value = 张数，升级后可升级全部）
                           PLAY_TOP,      // 免费打出抽牌堆顶的牌并消耗它
                           RETURN_DISCARD_TOP, // 将弃牌堆随机 value 张牌放到抽牌堆顶
                           PUT_BACK,      // 将手牌随机 1 张放到抽牌堆顶
                           EXHUME,        // 从消耗堆随机拿 1 张牌回手牌
                           COPY_HAND_CARD,// 随机复制手牌中一张攻击/能力牌，value = 复制张数
                           THORNS };      // 本回合受到攻击时反伤（value = 反伤伤害）

// 卡牌关键字：位标志，可组合（def.hasKeyword(CardKeyword::EXHAUST)）
// 对应 JSON 字段：exhaust / ethereal / unplayable / xCost
enum class CardKeyword : std::uint32_t {
    NONE       = 0,
    EXHAUST    = 1u << 0,   // 消耗：打出后进消耗堆
    ETHEREAL   = 1u << 1,   // 虚无：回合结束仍留在手里则消耗
    UNPLAYABLE = 1u << 2,   // 不可打出（诅咒/状态牌）
    XCOST      = 1u << 3,   // X 费：打出时消耗全部能量
    INNATE     = 1u << 4,   // 固有：战斗开始时必定在起手牌
};

inline std::uint32_t operator|(CardKeyword a, CardKeyword b) {
    return static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b);
}
inline std::uint32_t operator|(std::uint32_t a, CardKeyword b) {
    return a | static_cast<std::uint32_t>(b);
}

// 状态：力量(+伤害)、敏捷(+格挡)、易伤(受伤×1.5)、虚弱(伤害×0.75)、中毒(回合开始扣血)
enum class StatusType   { STRENGTH, DEXTERITY, VULNERABLE, WEAK, POISON };

// 一个效果；各字段的用途见 EffectType 注释
struct CardEffect{
    EffectType type ;          // 效果类型

    int  value;                // 主数值；DELIVER 时 = 队友下标（-1 随机）
    int  valueUpgraded;        // 升级后的 value，-1 = 不变
    int  times;                // DAMAGE 段数 / ADD_CARD 张数；timesFromX 时取 X
    TargetType target;         // 本效果目标，缺省继承整张牌
    StatusType status;         // APPLY_STATUS 的状态，也可作 TRANSFORM 的属性名兜底
    int  duration;             // APPLY_STATUS：>0 临时状态持续回合数，0 永久

    // 语义随 type 变化：TRANSFORM 属性名 / GRANT_POWER 能力名 /
    // EXHAUST_HAND 筛选 / ADD_CARD 卡牌 id / DOUBLE 属性名
    std::string attribute;

    // DAMAGE 动态基础值：BLOCK / ENERGY / HAND_SIZE / X / STRENGTH_X_TIMES；空 = 只用 value
    std::string valueFrom;

    // ADD_CARD 目标牌堆：DRAW（随机插入）/ DISCARD / HAND；缺省 DISCARD
    std::string pile;

    bool timesFromX = false;   // true = times 取 X 费牌的 X（旋风斩）
    int  timesUpgraded = -1;   // 升级后的 times/力量倍率，-1 = 不变（重刃）
    std::string condition;     // 效果条件：TARGET_VULNERABLE / TARGET_KILLED / ENEMY_INTENDS_ATTACK
};

// 一张牌的模板；JSON 里不写的字段用注释中的缺省值
struct CardDef{
    std::string uid;            // 全局唯一 id（存档/查询/生成都用它）
    std::string name;           // 显示名，缺省 = uid
    std::string description;    // 卡面描述；{0}{1} 会替换成对应效果的数值（UI 负责）

    CardType type;              // 牌类型
    CardRarity rarity;          // 稀有度
    std::string pool;           // 卡池，缺省 = 文件名（ironclad / silent / colorless…）

    TargetType target;          // 整张牌默认目标；SINGLE_ENEMY 时调用方必须给合法下标
    int cost;                   // 费用；-1 表示 X 费牌（配合 xCost）
    int costUpgraded;           // 升级后费用，-1 = 不变

    bool canUpgrade;            // 是否可升级
    std::string condition;      // 可打出条件：ONLY_ATTACKS_IN_HAND（碰撞）

    // 关键字位掩码：EXHAUST / ETHEREAL / UNPLAYABLE / XCOST 的组合
    std::uint32_t keywords = 0;

    bool hasKeyword(CardKeyword k) const {
        return (keywords & static_cast<std::uint32_t>(k)) != 0;
    }
    void setKeyword(CardKeyword k, bool on = true) {
        if (on) keywords |=  static_cast<std::uint32_t>(k);
        else    keywords &= ~static_cast<std::uint32_t>(k);
    }

    // 效果列表，按顺序结算；DELIVER 永远最后处理
    std::vector<CardEffect> effects;
};

#endif
