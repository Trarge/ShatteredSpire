#include "Relic/RelicDatabase.h"

#include "Core/Rng.h"

#include <algorithm>

#include <cocos2d.h>
#include "json/document.h"
#include "json/error/en.h"

#include <utility>

namespace {

using rapidjson::Value;
using RelicDefinitions = std::unordered_map<RelicId, RelicDef>;

template <typename Enum>
using EnumName = std::pair<const char*, Enum>;

const EnumName<RelicRarity> rarityNames[] = {
    {"STARTER", RelicRarity::STARTER}, {"COMMON", RelicRarity::COMMON},
    {"UNCOMMON", RelicRarity::UNCOMMON}, {"RARE", RelicRarity::RARE},
    {"BOSS", RelicRarity::BOSS}, {"SHOP", RelicRarity::SHOP},
};

const EnumName<RelicTrigger> triggerNames[] = {
    {"NONE", RelicTrigger::NONE}, {"ON_PICKUP", RelicTrigger::ON_PICKUP},
    {"ON_BATTLE_START", RelicTrigger::ON_BATTLE_START}, {"ON_TURN_START", RelicTrigger::ON_TURN_START},
    {"ON_CARD_PLAYED", RelicTrigger::ON_CARD_PLAYED}, {"ON_PLAYER_HP_LOSS", RelicTrigger::ON_PLAYER_HP_LOSS},
    {"ON_ENEMY_KILLED", RelicTrigger::ON_ENEMY_KILLED}, {"ON_TURN_END", RelicTrigger::ON_TURN_END},
    {"ON_BATTLE_VICTORY", RelicTrigger::ON_BATTLE_VICTORY},
};

const EnumName<RelicCardFilter> cardFilterNames[] = {
    {"ANY", RelicCardFilter::ANY}, {"ATTACK", RelicCardFilter::ATTACK},
    {"SKILL", RelicCardFilter::SKILL}, {"POWER", RelicCardFilter::POWER},
};

const EnumName<RelicTargetScope> scopeNames[] = {
    {"SELF", RelicTargetScope::SELF}, {"NEXT_ALLY", RelicTargetScope::NEXT_ALLY},
    {"ALL_ALLIES", RelicTargetScope::ALL_ALLIES}, {"ATTACKER_ENEMY", RelicTargetScope::ATTACKER_ENEMY},
    {"ALL_ENEMIES", RelicTargetScope::ALL_ENEMIES}, {"RANDOM_ENEMY", RelicTargetScope::RANDOM_ENEMY},
};

const EnumName<RelicEffectType> effectNames[] = {
    {"BLOCK", RelicEffectType::BLOCK}, {"DRAW", RelicEffectType::DRAW},
    {"GAIN_ENERGY", RelicEffectType::GAIN_ENERGY}, {"HEAL", RelicEffectType::HEAL},
    {"FIXED_DAMAGE", RelicEffectType::FIXED_DAMAGE}, {"APPLY_STATUS", RelicEffectType::APPLY_STATUS},
    {"GAIN_GOLD", RelicEffectType::GAIN_GOLD}, {"MODIFY_MAX_HP", RelicEffectType::MODIFY_MAX_HP},
};

const EnumName<StatusType> statusNames[] = {
    {"STRENGTH", StatusType::STRENGTH}, {"DEXTERITY", StatusType::DEXTERITY},
    {"VULNERABLE", StatusType::VULNERABLE}, {"WEAK", StatusType::WEAK},
    {"POISON", StatusType::POISON},
};

template <typename T>
bool readValue(const Value& value, T& out)
{
    if (!value.Is<T>()) return false;
    out = value.Get<T>();
    return true;
}

bool readValue(const Value& value, std::string& out)
{
    if (!value.IsString()) return false;
    out.assign(value.GetString(), value.GetStringLength());
    return true;
}

template <typename T>
bool readField(const Value& object, const char* key, T& out, std::string& error, bool required = false)
{
    const auto member = object.FindMember(key);
    if (member == object.MemberEnd()) {
        if (!required) return true;
        error = std::string("缺少字段 ") + key;
        return false;
    }
    if (readValue(member->value, out)) return true;
    error = std::string("字段类型错误 ") + key;
    return false;
}

template <typename Enum, std::size_t Size>
bool readEnum(const Value& object, const char* key, Enum& out,
              const EnumName<Enum> (&options)[Size], std::string& error, bool required = false)
{
    if (!required && !object.HasMember(key)) return true;

    std::string name;
    if (!readField(object, key, name, error, true)) return false;
    for (const auto& option : options) {
        if (name == option.first) {
            out = option.second;
            return true;
        }
    }
    error = std::string("未知枚举 ") + key + " = " + name;
    return false;
}

bool parseEffect(const Value& object, RelicTrigger trigger, RelicEffect& effect, std::string& error)
{
    if (!object.IsObject()) {
        error = "effects 元素必须是对象";
        return false;
    }
    if (!readEnum(object, "type", effect.type, effectNames, error, true) ||
        !readEnum(object, "scope", effect.scope, scopeNames, error, true) ||
        !readField(object, "value", effect.value, error, true) ||
        !readEnum(object, "status", effect.status, statusNames, error,
                  effect.type == RelicEffectType::APPLY_STATUS)) {
        return false;
    }
    const bool targetsEnemy = effect.scope == RelicTargetScope::ATTACKER_ENEMY ||
                              effect.scope == RelicTargetScope::ALL_ENEMIES ||
                              effect.scope == RelicTargetScope::RANDOM_ENEMY;
    if (trigger == RelicTrigger::ON_PICKUP &&
        (effect.scope != RelicTargetScope::SELF ||
         (effect.type != RelicEffectType::GAIN_GOLD && effect.type != RelicEffectType::MODIFY_MAX_HP))) {
        error = "拾取效果只支持自身金币或最大生命值变化";
        return false;
    }
    if (effect.type == RelicEffectType::APPLY_STATUS) {
        if (targetsEnemy && effect.status == StatusType::DEXTERITY) {
            error = "敌人不支持敏捷状态";
            return false;
        }
    } else if (targetsEnemy != (effect.type == RelicEffectType::FIXED_DAMAGE)) {
        error = "固定伤害仅适用于敌人，其他非状态效果仅适用于玩家";
        return false;
    }
    if (effect.scope == RelicTargetScope::ATTACKER_ENEMY && trigger != RelicTrigger::ON_PLAYER_HP_LOSS) {
        error = "ATTACKER_ENEMY 只适用于 ON_PLAYER_HP_LOSS";
        return false;
    }
    return true;
}

bool parseRelic(const Value& object, const std::string& pool, RelicDef& def, std::string& error)
{
    if (!object.IsObject()) {
        error = "遗物必须是对象";
        return false;
    }
    if (!readField(object, "id", def.id, error, true)) return false;
    if (def.id.empty()) {
        error = "id 不能为空";
        return false;
    }

    def.name = def.id;
    def.pool = pool;
    if (!readField(object, "name", def.name, error) ||
        !readField(object, "description", def.description, error) ||
        !readEnum(object, "rarity", def.rarity, rarityNames, error, true) ||
        !readField(object, "pool", def.pool, error) ||
        !readField(object, "starterFor", def.starterFor, error) ||
        !readEnum(object, "trigger", def.trigger, triggerNames, error) ||
        !readEnum(object, "cardFilter", def.cardFilter, cardFilterNames, error) ||
        !readField(object, "threshold", def.threshold, error) ||
        !readField(object, "hpPercentAtMost", def.hpPercentAtMost, error) ||
        !readField(object, "firstTurnOnly", def.firstTurnOnly, error) ||
        !readField(object, "oncePerBattle", def.oncePerBattle, error) ||
        !readField(object, "passiveMaxEnergy", def.passiveMaxEnergy, error) ||
        !readField(object, "passiveDrawPerTurn", def.passiveDrawPerTurn, error)) {
        return false;
    }
    if (def.threshold < 0) {
        error = "threshold 不能为负数";
        return false;
    }

    const bool cardEvent = def.trigger == RelicTrigger::ON_CARD_PLAYED;
    const bool turnEvent = def.trigger == RelicTrigger::ON_TURN_START || def.trigger == RelicTrigger::ON_TURN_END;
    if (def.threshold > 0 && !cardEvent && !turnEvent) {
        error = "threshold 只适用于出牌、回合开始或回合结束";
        return false;
    }
    if (!cardEvent && def.cardFilter != RelicCardFilter::ANY) {
        error = "cardFilter 只适用于出牌事件";
        return false;
    }
    if (def.hpPercentAtMost < 0 || def.hpPercentAtMost > 100) {
        error = "hpPercentAtMost 必须在 0 到 100 之间";
        return false;
    }
    if (def.hpPercentAtMost > 0 && (def.trigger == RelicTrigger::NONE || def.trigger == RelicTrigger::ON_PICKUP)) {
        error = "hpPercentAtMost 只适用于战斗事件";
        return false;
    }

    const auto effects = object.FindMember("effects");
    if (effects == object.MemberEnd()) return true;
    if (!effects->value.IsArray()) {
        error = "effects 必须是数组";
        return false;
    }
    for (const auto& entry : effects->value.GetArray()) {
        RelicEffect effect{};
        if (!parseEffect(entry, def.trigger, effect, error)) return false;
        def.effects.push_back(effect);
    }
    return true;
}

bool readDocument(const std::string& path, rapidjson::Document& doc)
{
    const auto text = cocos2d::FileUtils::getInstance()->getStringFromFile(path);
    if (text.empty()) {
        CCLOG("[RelicDatabase] 读不到文件: %s", path.c_str());
        return false;
    }
    doc.Parse<rapidjson::kParseValidateEncodingFlag>(text.c_str());
    if (doc.HasParseError()) {
        CCLOG("[RelicDatabase] %s JSON 错误 @%zu: %s", path.c_str(), doc.GetErrorOffset(),
              rapidjson::GetParseError_En(doc.GetParseError()));
        return false;
    }
    return true;
}

bool loadRelicFile(const std::string& path, const std::string& pool, RelicDefinitions& defs,
                   std::vector<RelicId>& order)
{
    rapidjson::Document doc;
    if (!readDocument(path, doc)) return false;
    if (!doc.IsArray()) {
        CCLOG("[RelicDatabase] %s 顶层必须是数组", path.c_str());
        return false;
    }

    for (rapidjson::SizeType index = 0; index < doc.Size(); ++index) {
        RelicDef def;
        std::string error;
        if (!parseRelic(doc[index], pool, def, error)) {
            CCLOG("[RelicDatabase] %s 第 %u 件遗物无效: %s", path.c_str(), index + 1, error.c_str());
            return false;
        }
        const auto id = def.id;
        if (!defs.emplace(id, std::move(def)).second) {
            CCLOG("[RelicDatabase] %s 中出现重复遗物 ID: %s", path.c_str(), id.c_str());
            return false;
        }
        order.push_back(id);
    }
    return true;
}

} // namespace

RelicDatabase& RelicDatabase::instance()
{
    static RelicDatabase database;
    return database;
}

bool RelicDatabase::load(const std::string& indexPath)
{
    rapidjson::Document index;
    if (!readDocument(indexPath, index)) return false;
    if (!index.IsObject() || !index.HasMember("files") || !index["files"].IsArray()) {
        CCLOG("[RelicDatabase] %s 缺少 files 数组", indexPath.c_str());
        return false;
    }

    const auto separator = indexPath.find_last_of("/\\");
    const auto directory = separator == std::string::npos ? std::string() : indexPath.substr(0, separator + 1);
    RelicDefinitions loaded;
    std::vector<RelicId> order;
    for (const auto& entry : index["files"].GetArray()) {
        std::string file;
        std::string pool = "shared";
        std::string error;
        if (entry.IsString()) {
            readValue(entry, file);
        } else if (!entry.IsObject() || !readField(entry, "path", file, error, true) ||
                   !readField(entry, "pool", pool, error)) {
            CCLOG("[RelicDatabase] %s 中的 files 条目无效: %s", indexPath.c_str(), error.c_str());
            return false;
        }
        if (file.empty()) {
            CCLOG("[RelicDatabase] %s 中的遗物文件路径为空", indexPath.c_str());
            return false;
        }
        if (!loadRelicFile(directory + file, pool, loaded, order)) return false;
    }

    _defs.swap(loaded);
    _order.swap(order);
    CCLOG("[RelicDatabase] 载入 %zu 个遗物", _defs.size());
    return true;
}

const RelicDef* RelicDatabase::find(const RelicId& defId) const
{
    const auto found = _defs.find(defId);
    if (found != _defs.end()) return &found->second;

    // 启程徽章是第一轮发放验证使用的原型遗物。
    if (defId != "journey_badge") return nullptr;
    static const RelicDef journeyBadge = [] {
        RelicDef definition;
        definition.id = "journey_badge";
        definition.name = "启程徽章";
        definition.description = "战斗开始时，获得 2 点格挡。";
        definition.pool = "shared";
        definition.trigger = RelicTrigger::ON_BATTLE_START;
        RelicEffect effect;
        effect.value = 2;
        definition.effects.push_back(effect);
        return definition;
    }();
    return &journeyBadge;
}

const RelicDef* findRelicDef(const RelicId& id)
{
    return RelicDatabase::instance().find(id);
}

RelicInstance RelicDatabase::makeInstance(const RelicId& defId) const
{
    RelicInstance instance;
    instance.defId = defId;
    return instance;
}

RelicId RelicDatabase::starterForCharacter(const std::string& characterId) const
{
    if (characterId.empty()) return {};

    for (const auto& id : _order) {
        if (_defs.at(id).starterFor == characterId) return id;
    }
    return {};
}

RelicId RelicDatabase::rollRelic(Rng& rng, const std::vector<RelicId>& excludedIds,
                                RelicRarity rarity, const std::string& characterPool) const
{
    std::vector<RelicId> candidates;
    for (const auto& id : _order) {
        const auto& def = _defs.at(id);
        if (def.rarity != rarity) continue;
        if (def.pool != "shared" && (characterPool.empty() || def.pool != characterPool)) continue;
        if (std::find(excludedIds.begin(), excludedIds.end(), id) != excludedIds.end()) continue;
        candidates.push_back(id);
    }
    if (candidates.empty()) return {};
    return candidates[rng.range(0, static_cast<int>(candidates.size()) - 1)];
}
