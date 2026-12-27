#include "Network/NetworkBattleBridge.h"

#include "Character/CharacterDatabase.h"
#include "Network/LanSession.h"

#include "json/stringbuffer.h"
#include "json/writer.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace network {
namespace {

using Writer = rapidjson::Writer<rapidjson::StringBuffer>;

// 房主写 BATTLE_STATE / PLAY_CARD_RESULT 时调用：把 Phase 枚举写成 JSON 字符串。
// 客户端解析快照时使用下面的 parsePhase 做反向转换，两者字符串必须保持一致。
const char* phaseName(Phase phase)
{
    switch (phase)
    {
    case Phase::PLAYER: return "PLAYER";
    case Phase::ENEMY: return "ENEMY";
    case Phase::VICTORY: return "VICTORY";
    case Phase::DEFEAT: return "DEFEAT";
    }
    return "PLAYER";
}

// applyBattleSnapshot() 解析房主快照时调用：把 JSON 中的 phase 还原成 Phase。
Phase parsePhase(const std::string& name)
{
    if (name == "VICTORY") return Phase::VICTORY;
    if (name == "DEFEAT") return Phase::DEFEAT;
    if (name == "ENEMY") return Phase::ENEMY;
    return Phase::PLAYER;
}

// 房主广播 RUN_STATE 时由 writeOutcome() 调用，把地图节点类型写入 JSON。
const char* nodeTypeName(MapNodeType type)
{
    switch (type)
    {
    case MapNodeType::MONSTER: return "MONSTER";
    case MapNodeType::ELITE: return "ELITE";
    case MapNodeType::REST: return "REST";
    case MapNodeType::TREASURE: return "TREASURE";
    case MapNodeType::BOSS: return "BOSS";
    case MapNodeType::SHOP: return "SHOP";
    case MapNodeType::EVENT: return "EVENT";
    }
    return "MONSTER";
}

// 成员收到房主 RUN_STATE 时，由 readOutcome() 调用，把 JSON 字符串还原成节点类型。
MapNodeType parseNodeType(const std::string& name)
{
    if (name == "ELITE") return MapNodeType::ELITE;
    if (name == "REST") return MapNodeType::REST;
    if (name == "TREASURE") return MapNodeType::TREASURE;
    if (name == "BOSS") return MapNodeType::BOSS;
    if (name == "SHOP") return MapNodeType::SHOP;
    if (name == "EVENT") return MapNodeType::EVENT;
    return MapNodeType::MONSTER;
}

// ---------------------------------------------------------------------------
// 场景状态的双向转换
//
// gameStateName()：房主序列化 MapNodeOutcome 时，C++ 枚举 -> 网络字符串。
// parseGameState()：成员反序列化收到 JSON 时，网络字符串 -> C++ 枚举。
//
// 使用可读字符串而不是枚举数字，是为了让协议不依赖枚举在内存中的排列顺序；
// 以后即使调整 GameState 定义，只要字符串不变，旧协议数据仍然能识别。
// ---------------------------------------------------------------------------

// 调用位置：writeOutcome() 写 outcome.nextState 字段。只有会通过网络传递的
// MAP/BATTLE/REWARD/GAME_OVER 需要序列化，因此其他状态按 MAP 处理。
const char* gameStateName(GameState state)
{
    switch (state)
    {
    case GameState::BATTLE: return "BATTLE";
    case GameState::REWARD: return "REWARD";
    case GameState::GAME_OVER: return "GAME_OVER";
    case GameState::MAP:
    default:
        return "MAP";
    }
}

// 调用位置：readOutcome() 在成员解析房主 MAP_NODE 结果时。当前未知字符串会
// 回退成 MAP；如果以后要求严格拒绝坏包，可改成返回 bool/optional。
GameState parseGameState(const std::string& name)
{
    if (name == "BATTLE") return GameState::BATTLE;
    if (name == "REWARD") return GameState::REWARD;
    if (name == "GAME_OVER") return GameState::GAME_OVER;
    return GameState::MAP;
}

// 房主广播 BattleEvent 时，由 writeBattleEvent() 调用，把事件类型写成字符串。
const char* eventTypeName(BattleEvent::Type type)
{
    switch (type)
    {
    case BattleEvent::Type::ENEMY_HIT: return "ENEMY_HIT";
    case BattleEvent::Type::PLAYER_HIT: return "PLAYER_HIT";
    case BattleEvent::Type::PLAYER_HP_LOSS: return "PLAYER_HP_LOSS";
    case BattleEvent::Type::BLOCK_GAINED: return "BLOCK_GAINED";
    case BattleEvent::Type::HEALED: return "HEALED";
    case BattleEvent::Type::STATUS_APPLIED: return "STATUS_APPLIED";
    case BattleEvent::Type::CARDS_DRAWN: return "CARDS_DRAWN";
    case BattleEvent::Type::RELIC_TRIGGERED: return "RELIC_TRIGGERED";
    }
    return "PLAYER_HIT";
}

// 成员解析 PLAY_CARD_RESULT / END_TURN_RESULT 的 events 数组时，由
// readBattleEvent() 调用；事件字符串与 eventTypeName() 必须成对维护。
BattleEvent::Type parseEventType(const std::string& name)
{
    if (name == "ENEMY_HIT") return BattleEvent::Type::ENEMY_HIT;
    if (name == "PLAYER_HIT") return BattleEvent::Type::PLAYER_HIT;
    if (name == "PLAYER_HP_LOSS") return BattleEvent::Type::PLAYER_HP_LOSS;
    if (name == "BLOCK_GAINED") return BattleEvent::Type::BLOCK_GAINED;
    if (name == "HEALED") return BattleEvent::Type::HEALED;
    if (name == "STATUS_APPLIED") return BattleEvent::Type::STATUS_APPLIED;
    if (name == "CARDS_DRAWN") return BattleEvent::Type::CARDS_DRAWN;
    if (name == "RELIC_TRIGGERED") return BattleEvent::Type::RELIC_TRIGGERED;
    return BattleEvent::Type::PLAYER_HIT;
}

// 以下四个 readXxxMember() 是客户端解析房主 JSON 时共用的小工具。
// 字段缺失或类型不对时返回 fallback，避免坏消息导致越界或未初始化数据。
std::string stringMember(const rapidjson::Value& object,
                         const char* key,
                         const std::string& fallback = "")
{
    if (!object.IsObject()) return fallback;
    const auto it = object.FindMember(key);
    if (it == object.MemberEnd() || !it->value.IsString()) 
        return fallback;
    return std::string(it->value.GetString(), it->value.GetStringLength());
}

int intMember(const rapidjson::Value& object, const char* key, int fallback = 0)
{
    if (!object.IsObject()) return fallback;
    const auto it = object.FindMember(key);
    if (it == object.MemberEnd() || !it->value.IsInt()) return fallback;
    return it->value.GetInt();
}

std::uint32_t uintMember(const rapidjson::Value& object,
                         const char* key,
                         std::uint32_t fallback = 0)
{
    if (!object.IsObject()) return fallback;
    const auto it = object.FindMember(key);
    if (it == object.MemberEnd() || !it->value.IsUint()) return fallback;
    return it->value.GetUint();
}

bool boolMember(const rapidjson::Value& object, const char* key, bool fallback = false)
{
    if (!object.IsObject()) return fallback;
    const auto it = object.FindMember(key);
    if (it == object.MemberEnd() || !it->value.IsBool()) return fallback;
    return it->value.GetBool();
}

// 写出一张战斗中的卡牌实例；房主在快照的 hand/draw/discard/exhaust 中调用，
// 客户端由 readCard() 解析。uid 用于在不同牌堆之间区分同一张牌。
void writeCard(Writer& writer, const CardInstance& card)
{
    writer.StartObject();
    writer.Key("cardId");
    writer.String(card.defId.c_str(), card.defId.size());
    writer.Key("upgraded");
    writer.Bool(card.upgraded);
    writer.Key("constModifier");
    writer.Int(card.constModifier);
    writer.Key("turnModifier");
    writer.Int(card.turnModifier);
    writer.Key("freeUntilPlayed");
    writer.Bool(card.freeUntilPlayed);
    writer.Key("battleDamageModifier");
    writer.Int(card.battleDamageModifier);
    writer.Key("cardUid");
    writer.Uint(card.uid);
    writer.EndObject();
}

// 与 writeCard() 配对：applyBattleSnapshot() 读取客户端镜像的牌堆时调用。
CardInstance readCard(const rapidjson::Value& value)
{
    CardInstance card;
    card.defId = stringMember(value, "cardId");
    card.upgraded = boolMember(value, "upgraded");
    card.constModifier = intMember(value, "constModifier");
    card.turnModifier = intMember(value, "turnModifier");
    card.freeUntilPlayed = boolMember(value, "freeUntilPlayed");
    card.battleDamageModifier = intMember(value, "battleDamageModifier");
    card.uid = uintMember(value, "cardUid");
    return card;
}

// 写出一组卡牌（手牌/抽牌堆/弃牌堆/消耗堆）；对应解析函数是 readCards()。
void writeCards(Writer& writer,
                const char* key,
                const std::vector<CardInstance>& cards)
{
    writer.Key(key);
    writer.StartArray();
    for (const auto& card : cards)
    {
        writeCard(writer, card);
    }
    writer.EndArray();
}

// 读取对象中指定 key 的卡牌数组；单张牌仍交给 readCard() 解析。
std::vector<CardInstance> readCards(const rapidjson::Value& object, const char* key)
{
    std::vector<CardInstance> cards;
    if (!object.IsObject()) return cards;
    const auto it = object.FindMember(key);
    if (it == object.MemberEnd() || !it->value.IsArray()) return cards;
    for (const auto& value : it->value.GetArray())
    {
        if (value.IsObject()) cards.push_back(readCard(value));
    }
    return cards;
}

// 写出遗物实例；房主在 RUN_STATE 与战斗快照中调用，由 readRelic() 还原。
void writeRelic(Writer& writer, const RelicInstance& relic)
{
    writer.StartObject();
    writer.Key("relicId");
    writer.String(relic.defId.c_str(), relic.defId.size());
    writer.Key("counter");
    writer.Int(relic.counter);
    writer.Key("used");
    writer.Bool(relic.used);
    writer.EndObject();
}

// 解析房主下发的遗物实例，保留计数与“本场是否已触发”标记。
RelicInstance readRelic(const rapidjson::Value& value)
{
    RelicInstance relic;
    relic.defId = stringMember(value, "relicId");
    relic.counter = intMember(value, "counter");
    relic.used = boolMember(value, "used");
    return relic;
}

// 写出遗物数组，供 writeRunState() / writeBattleSnapshot() 复用。
void writeRelics(Writer& writer,
                 const char* key,
                 const std::vector<RelicInstance>& relics)
{
    writer.Key(key);
    writer.StartArray();
    for (const auto& relic : relics) writeRelic(writer, relic);
    writer.EndArray();
}

// 读取遗物数组；用于客户端整体替换 RunState 和战斗镜像中的遗物。
std::vector<RelicInstance> readRelics(const rapidjson::Value& object, const char* key)
{
    std::vector<RelicInstance> relics;
    if (!object.IsObject()) return relics;
    const auto it = object.FindMember(key);
    if (it == object.MemberEnd() || !it->value.IsArray()) return relics;
    for (const auto& value : it->value.GetArray())
    {
        if (value.IsObject()) relics.push_back(readRelic(value));
    }
    return relics;
}

// 写出一名角色在战斗中的完整临时状态：生命、护甲、能量、力量、虚弱、
// 持续能力等。房主每次广播快照都会调用，客户端由 readCharacter() 还原。
void writeCharacter(Writer& writer, const Character& character)
{
    writer.StartObject();
    writer.Key("uid"); writer.Uint(character.uid);
    writer.Key("id"); writer.String(character.id.c_str(), character.id.size());
    writer.Key("name"); writer.String(character.name.c_str(), character.name.size());
    writer.Key("maxHp"); writer.Int(character.maxHp);
    writer.Key("hp"); writer.Int(character.hp);
    writer.Key("block"); writer.Int(character.block);
    writer.Key("energy"); writer.Int(character.energy);
    writer.Key("maxEnergy"); writer.Int(character.maxEnergy);
    writer.Key("strength"); writer.Int(character.strength);
    writer.Key("tmpStrength"); writer.Int(character.tmpStrength);
    writer.Key("tmpStrengthTime"); writer.Int(character.tmpStrengthTime);
    writer.Key("dexterity"); writer.Int(character.dexterity);
    writer.Key("tmpDexterity"); writer.Int(character.tmpDexterity);
    writer.Key("tmpDexterityTime"); writer.Int(character.tmpDexterityTime);
    writer.Key("vulnerable"); writer.Int(character.vulnerable);
    writer.Key("weak"); writer.Int(character.weak);
    writer.Key("poison"); writer.Int(character.poison);
    writer.Key("noDrawThisTurn"); writer.Bool(character.noDrawThisTurn);
    writer.Key("noPlayThisTurn"); writer.Bool(character.noPlayThisTurn);
    writer.Key("noAttackThisTurn"); writer.Bool(character.noAttackThisTurn);
    writer.Key("powers");
    writer.StartObject();
    for (const auto& power : character.powers)
    {
        writer.Key(power.first.c_str(), power.first.size());
        writer.Int(power.second);
    }
    writer.EndObject();
    writer.Key("nightmareCardId"); writer.String(character.nightmareCardId.c_str(), character.nightmareCardId.size());
    writer.Key("nightmareUpgraded"); writer.Bool(character.nightmareUpgraded);
    writer.Key("nightmareCount"); writer.Int(character.nightmareCount);
    writer.EndObject();
}

// 解析房主快照中的 Character；applyBattleSnapshot() 在替换每名玩家状态时调用。
Character readCharacter(const rapidjson::Value& value)
{
    Character character;
    character.uid = uintMember(value, "uid");
    character.id = stringMember(value, "id", "ironclad");
    character.name = stringMember(value, "name", character.id);
    character.maxHp = intMember(value, "maxHp", 80);
    character.hp = intMember(value, "hp", character.maxHp);
    character.block = intMember(value, "block");
    character.energy = intMember(value, "energy", 3);
    character.maxEnergy = intMember(value, "maxEnergy", 3);
    character.strength = intMember(value, "strength");
    character.tmpStrength = intMember(value, "tmpStrength");
    character.tmpStrengthTime = intMember(value, "tmpStrengthTime");
    character.dexterity = intMember(value, "dexterity");
    character.tmpDexterity = intMember(value, "tmpDexterity");
    character.tmpDexterityTime = intMember(value, "tmpDexterityTime");
    character.vulnerable = intMember(value, "vulnerable");
    character.weak = intMember(value, "weak");
    character.poison = intMember(value, "poison");
    character.noDrawThisTurn = boolMember(value, "noDrawThisTurn");
    character.noPlayThisTurn = boolMember(value, "noPlayThisTurn");
    character.noAttackThisTurn = boolMember(value, "noAttackThisTurn");
    const auto powers = value.IsObject() ? value.FindMember("powers") : value.MemberEnd();
    if (value.IsObject() && powers != value.MemberEnd() && powers->value.IsObject())
    {
        for (auto it = powers->value.MemberBegin(); it != powers->value.MemberEnd(); ++it)
        {
            if (it->value.IsInt())
            {
                character.powers[std::string(it->name.GetString(), it->name.GetStringLength())]
                    = it->value.GetInt();
            }
        }
    }
    character.nightmareCardId = stringMember(value, "nightmareCardId");
    character.nightmareUpgraded = boolMember(value, "nightmareUpgraded");
    character.nightmareCount = intMember(value, "nightmareCount");
    return character;
}

// 把整局进度写进 RUN_STATE / 战斗快照的 run 字段。
// 调用位置：房主 broadcastRunState()、broadcastBattleState()。
// 内容包括每名玩家的牌组/遗物/金币、卡牌成长表以及地图进度；成员收到后
// 用 readRunState() 整体覆盖本地 RunState，保证下一场战斗输入一致。
void writeRunState(Writer& writer, const RunState& run)
{
    writer.StartObject();
    writer.Key("seed"); writer.Uint(run.seed);
    writer.Key("chapter"); writer.Int(run.currentChapter());
    writer.Key("floor"); writer.Int(run.floor);

    writer.Key("players");
    writer.StartArray();
    for (const auto& player : run.players)
    {
        writer.StartObject();
        writer.Key("uid"); writer.Uint(player.uid);
        writer.Key("characterId");
        writer.String(player.characterId.c_str(), player.characterId.size());
        writer.Key("maxHp"); writer.Int(player.maxHp);
        writer.Key("hp"); writer.Int(player.hp);
        writer.Key("restPending"); writer.Bool(player.restPending);
        writer.Key("money"); writer.Int(player.money);
        writeCards(writer, "deck", player.deck);
        writeRelics(writer, "relics", player.relics);
        writer.EndObject();
    }
    writer.EndArray();

    writer.Key("cardBonus");
    writer.StartArray();
    for (const auto& bonus : run.cardBonus)
    {
        writer.StartObject();
        writer.Key("uid"); writer.Uint(bonus.first);
        writer.Key("value"); writer.Int(bonus.second);
        writer.EndObject();
    }
    writer.EndArray();

    const auto& progress = run.map.progress();
    writer.Key("map");
    writer.StartObject();
    writer.Key("currentNodeId"); writer.Int(progress.currentNodeId);
    writer.Key("currentNodeResolved"); writer.Bool(progress.currentNodeResolved);
    writer.Key("bossDefeated"); writer.Bool(progress.bossDefeated);
    writer.Key("visitedNodeIds");
    writer.StartArray();
    for (int id : progress.visitedNodeIds) writer.Int(id);
    writer.EndArray();
    writer.EndObject();

    writer.EndObject();
}

// writeRunState() 的反向操作：成员收到房主 RUN_STATE 或战斗快照时调用。
// 地图图结构由 seed 确定，所以这里重新生成同一种子地图，再恢复访问进度。
// 返回值 false 表示消息字段不完整，调用方会丢弃这次更新。
bool readRunState(const rapidjson::Value& value, RunState& output)
{
    if (!value.IsObject()) return false;
    const auto seedIt = value.FindMember("seed");
    if (seedIt == value.MemberEnd() || !seedIt->value.IsUint()) return false;

    RunState loaded;
    loaded.seed = seedIt->value.GetUint();
    loaded.floor = intMember(value, "floor", 1);
    // 旧快照只有第一章；新快照的章节号必须有效，不能静默降回第一章。
    const int chapter = value.HasMember("chapter") ? intMember(value, "chapter") : 1;

    const auto playersIt = value.FindMember("players");
    if (playersIt == value.MemberEnd() || !playersIt->value.IsArray()) return false;
    for (const auto& playerValue : playersIt->value.GetArray())
    {
        if (!playerValue.IsObject()) return false;
        PlayerRunState player;
        player.uid = uintMember(playerValue, "uid");
        player.characterId = stringMember(playerValue, "characterId", "ironclad");
        player.maxHp = intMember(playerValue, "maxHp", 80);
        player.hp = intMember(playerValue, "hp", player.maxHp);
        player.restPending = boolMember(playerValue, "restPending");
        player.money = intMember(playerValue, "money");
        player.deck = readCards(playerValue, "deck");
        player.relics = readRelics(playerValue, "relics");
        loaded.players.push_back(std::move(player));
    }

    if (!loaded.map.generateChapter(loaded.seed, chapter, loaded.players.size() > 1)) return false;

    const auto bonusIt = value.FindMember("cardBonus");
    if (bonusIt != value.MemberEnd() && bonusIt->value.IsArray())
    {
        for (const auto& bonus : bonusIt->value.GetArray())
        {
            if (!bonus.IsObject()) continue;
            loaded.cardBonus[uintMember(bonus, "uid")] = intMember(bonus, "value");
        }
    }

    const auto mapIt = value.FindMember("map");
    if (mapIt == value.MemberEnd() || !mapIt->value.IsObject()) return false;
    const auto& map = mapIt->value;
    std::vector<int> visited;
    const auto visitedIt = map.FindMember("visitedNodeIds");
    if (visitedIt != map.MemberEnd() && visitedIt->value.IsArray())
    {
        for (const auto& id : visitedIt->value.GetArray())
        {
            if (id.IsInt()) visited.push_back(id.GetInt());
        }
    }
    if (!loaded.map.restoreProgress(
            intMember(map, "currentNodeId", -1),
            boolMember(map, "currentNodeResolved", true),
            boolMember(map, "bossDefeated", false),
            visited))
    {
        return false;
    }

    if (loaded.floor != loaded.map.currentFloor()) return false;
    output = std::move(loaded);
    return true;
}

// 写出 CPU 的完整战斗状态。房主在 writeBattleSnapshot() 中调用；客户端由
// readEnemy() 还原，damageMultiplier 用于保留联机 CPU 的输出倍率。
void writeEnemy(Writer& writer, const Enemy& enemy)
{
    writer.StartObject();
    writer.Key("defId"); writer.String(enemy.defId.c_str(), enemy.defId.size());
    writer.Key("name"); writer.String(enemy.name.c_str(), enemy.name.size());
    writer.Key("maxHp"); writer.Int(enemy.maxHp);
    writer.Key("hp"); writer.Int(enemy.hp);
    writer.Key("block"); writer.Int(enemy.block);
    writer.Key("strength"); writer.Int(enemy.strength);
    writer.Key("vulnerable"); writer.Int(enemy.vulnerable);
    writer.Key("weak"); writer.Int(enemy.weak);
    writer.Key("poison"); writer.Int(enemy.poison);
    writer.Key("tmpStrength"); writer.Int(enemy.tmpStrength);
    writer.Key("tmpStrengthTime"); writer.Int(enemy.tmpStrengthTime);
    writer.Key("choke"); writer.Int(enemy.choke);
    writer.Key("corpseExplosion"); writer.Bool(enemy.corpseExplosion);
    writer.Key("damageMultiplier"); writer.Int(enemy.damageMultiplier);
    writer.EndObject();
}

// 解析房主快照中的敌人；applyBattleSnapshot() 用它替换客户端敌人镜像。
Enemy readEnemy(const rapidjson::Value& value)
{
    Enemy enemy;
    enemy.defId = stringMember(value, "defId");
    enemy.name = stringMember(value, "name");
    enemy.maxHp = intMember(value, "maxHp");
    enemy.hp = intMember(value, "hp", enemy.maxHp);
    enemy.block = intMember(value, "block");
    enemy.strength = intMember(value, "strength");
    enemy.vulnerable = intMember(value, "vulnerable");
    enemy.weak = intMember(value, "weak");
    enemy.poison = intMember(value, "poison");
    enemy.tmpStrength = intMember(value, "tmpStrength");
    enemy.tmpStrengthTime = intMember(value, "tmpStrengthTime");
    enemy.choke = intMember(value, "choke");
    enemy.corpseExplosion = boolMember(value, "corpseExplosion");
    enemy.damageMultiplier = std::max(1, intMember(value, "damageMultiplier", 1));
    return enemy;
}

// 写出一次操作产生的单个视觉/规则事件。房主 broadcastBattleState() 调用。
// 事件数组用于 UI 播放受击等反馈，真正状态仍以同一消息里的 snapshot 为准。
void writeBattleEvent(Writer& writer, const BattleEvent& event)
{
    writer.StartObject();
    writer.Key("type"); writer.String(eventTypeName(event.type));
    writer.Key("enemyIndex"); writer.Int(event.enemyIndex);
    writer.Key("playerIndex"); writer.Int(event.playerIndex);
    writer.Key("amount"); writer.Int(event.amount);
    writer.Key("blocked"); writer.Int(event.blocked);
    writer.Key("statusName");
    writer.String(event.statusName.c_str(), event.statusName.size());
    writer.Key("relicId"); writer.String(event.relicId.c_str(), event.relicId.size());
    writer.EndObject();
}

// 成员在 handleBattleMessage() 中解析 events；随后由 BattleScene::update()
// 通过 takeVisualEvents() 取出并播放对应反馈。
BattleEvent readBattleEvent(const rapidjson::Value& value)
{
    BattleEvent event;
    event.type = parseEventType(stringMember(value, "type"));
    event.enemyIndex = intMember(value, "enemyIndex", -1);
    event.playerIndex = intMember(value, "playerIndex", -1);
    event.amount = intMember(value, "amount");
    event.blocked = intMember(value, "blocked");
    event.statusName = stringMember(value, "statusName");
    event.relicId = stringMember(value, "relicId");
    return event;
}

// 生成客户端战斗镜像的唯一数据来源。
// 调用位置：房主 broadcastBattleState() 处理 BATTLE_STATE、PLAY_CARD_RESULT、
// END_TURN_RESULT 时。这里包含公开手牌、全部牌堆数量/内容、角色状态、敌人、
// 当前行动者和 RunState；所有玩家手牌在合作模式中本来就可公开查看。
void writeBattleSnapshot(Writer& writer,
                         const Battle& battle,
                         const RunState& run,
                         int activePlayerId)
{
    writer.StartObject();
    writer.Key("phase"); writer.String(phaseName(battle.getPhase()));
    writer.Key("turn"); writer.Int(battle.getTurn());
    writer.Key("activeSlot"); writer.Uint(static_cast<unsigned>(battle.activeIndex()));
    writer.Key("activePlayerId"); writer.Int(activePlayerId);

    writer.Key("players");
    writer.StartArray();
    for (std::size_t i = 0; i < battle.characterCount(); ++i)
    {
        writer.StartObject();
        writer.Key("character");
        writeCharacter(writer, battle.characterAt(i));
        writeCards(writer, "hand", battle.handOf(i));
        writeCards(writer, "draw", battle.drawPileOf(i));
        writeCards(writer, "discard", battle.discardPileOf(i));
        writeCards(writer, "exhaust", battle.exhaustPileOf(i));
        writeRelics(writer, "relics", battle.relicsOf(i));
        writer.EndObject();
    }
    writer.EndArray();

    writer.Key("enemies");
    writer.StartArray();
    for (const auto& enemy : battle.enemies()) writeEnemy(writer, enemy);
    writer.EndArray();

    writer.Key("run");
    writeRunState(writer, run);
    writer.EndObject();
}

// 成员收到房主战斗消息时调用：解析 snapshot 并整体覆盖本地 Battle 镜像。
// 注意这里只复制数据，不调用 playCard()/endTurn()，所以客户端不会二次结算。
// 调用链：LanSession -> pollBattle() -> handleBattleMessage() -> 本函数。
bool applyBattleSnapshot(const rapidjson::Value& snapshot,
                         Battle& battle,
                         RunState& run)
{
    if (!snapshot.IsObject()) return false;
    const auto runIt = snapshot.FindMember("run");
    if (runIt == snapshot.MemberEnd() || !readRunState(runIt->value, run)) return false;

    const auto playersIt = snapshot.FindMember("players");
    const auto enemiesIt = snapshot.FindMember("enemies");
    if (playersIt == snapshot.MemberEnd() || !playersIt->value.IsArray()
        || enemiesIt == snapshot.MemberEnd() || !enemiesIt->value.IsArray())
    {
        return false;
    }

    std::vector<::PlayerSlot> players;
    for (const auto& value : playersIt->value.GetArray())
    {
        if (!value.IsObject()) return false;
        const auto characterIt = value.FindMember("character");
        if (characterIt == value.MemberEnd() || !characterIt->value.IsObject()) return false;
        ::PlayerSlot slot;
        slot.character = readCharacter(characterIt->value);
        slot.hand = readCards(value, "hand");
        slot.draw = readCards(value, "draw");
        slot.discard = readCards(value, "discard");
        slot.exhaust = readCards(value, "exhaust");
        slot.relics = readRelics(value, "relics");
        players.push_back(std::move(slot));
    }

    std::vector<Enemy> enemies;
    for (const auto& value : enemiesIt->value.GetArray())
    {
        if (value.IsObject()) enemies.push_back(readEnemy(value));
    }

    battle.applyNetworkMirror(
        std::move(players),
        std::move(enemies),
        parsePhase(stringMember(snapshot, "phase")),
        static_cast<std::size_t>(std::max(0, intMember(snapshot, "activeSlot"))),
        intMember(snapshot, "turn"),
        intMember(snapshot, "playersEnded"),
        battle.localIndex());
    return true;
}

// 写出房主推进地图后的结果。房主 broadcastRunState() 传入 outcome 时调用；
// 客户端在 MapScene 中据此刷新地图，BATTLE 结果会触发场景切换到战斗。
void writeOutcome(Writer& writer, const MapNodeOutcome& outcome)
{
    writer.StartObject();
    writer.Key("accepted"); writer.Bool(outcome.accepted);
    writer.Key("nodeId"); writer.Int(outcome.nodeId);
    writer.Key("nodeType"); writer.String(nodeTypeName(outcome.nodeType));
    writer.Key("nextState"); writer.String(gameStateName(outcome.nextState));
    writer.Key("bossDefeated"); writer.Bool(outcome.bossDefeated);
    writer.Key("goldGranted"); writer.Int(outcome.goldGranted);
    writer.Key("healedPerPlayer");
    writer.StartArray();
    for (int value : outcome.healedPerPlayer) writer.Int(value);
    writer.EndArray();
    writer.Key("grantedRelics");
    writer.StartArray();
    for (const auto& reward : outcome.grantedRelics)
    {
        writer.StartObject();
        writer.Key("playerUid"); writer.Uint(reward.playerUid);
        writer.Key("relicId");
        writer.String(reward.relicId.c_str(), reward.relicId.size());
        writer.EndObject();
    }
    writer.EndArray();
    writer.EndObject();
}

// 解析房主 RUN_STATE.outcome 字段；由 handleMapMessage() 在成员侧调用。
MapNodeOutcome readOutcome(const rapidjson::Value& value)
{
    MapNodeOutcome outcome;
    outcome.accepted = boolMember(value, "accepted");
    outcome.nodeId = intMember(value, "nodeId", -1);
    outcome.nodeType = parseNodeType(stringMember(value, "nodeType"));
    outcome.nextState = parseGameState(stringMember(value, "nextState", "MAP"));
    outcome.bossDefeated = boolMember(value, "bossDefeated");
    outcome.goldGranted = intMember(value, "goldGranted");

    const auto healed = value.IsObject() ? value.FindMember("healedPerPlayer") : value.MemberEnd();
    if (value.IsObject() && healed != value.MemberEnd() && healed->value.IsArray())
    {
        for (const auto& amount : healed->value.GetArray())
        {
            if (amount.IsInt()) outcome.healedPerPlayer.push_back(amount.GetInt());
        }
    }
    const auto relics = value.IsObject() ? value.FindMember("grantedRelics") : value.MemberEnd();
    if (value.IsObject() && relics != value.MemberEnd() && relics->value.IsArray())
    {
        for (const auto& reward : relics->value.GetArray())
        {
            if (!reward.IsObject()) continue;
            RelicReward entry;
            entry.playerUid = uintMember(reward, "playerUid");
            entry.relicId = stringMember(reward, "relicId");
            outcome.grantedRelics.push_back(std::move(entry));
        }
    }
    return outcome;
}

// 调试辅助：把 rapidjson::Value 转成紧凑字符串。
// 当前网络发送主要直接使用 Writer；保留它便于后续日志或单元测试复用。
std::string compact(const rapidjson::Value& value)
{
    rapidjson::StringBuffer buffer;
    Writer writer(buffer);
    value.Accept(writer);
    return std::string(buffer.GetString(), buffer.GetSize());
}

} // namespace

// 恢复到“尚未进入联机流程”的初始状态。
// 调用位置：GameManager::returnToMenu()、beginCharacterSelection() 重开流程时，
// 以及连接断开后重新开始一局之前。它会同时清空待处理消息和战斗视觉事件。
void NetworkBattleBridge::reset()
{
    *this = NetworkBattleBridge();
}

// 保存一条需要交给场景显示的状态提示，例如“正在进入地图”或“不是你的回合”。
// 场景每帧通过 takeNotice() 取走；这里不直接操作任何 Cocos UI。
void NetworkBattleBridge::setNotice(const std::string& message)
{
    _notice = message;
}

// 网络玩家编号 -> Battle/RunState 槽位。
// 房间中玩家可能中途退出导致 playerId 不连续，所以不能假设 id 等于下标。
// 角色选择、地图命令和战斗命令的房主校验都通过它换算。
int NetworkBattleBridge::slotOfPlayer(std::uint8_t playerId) const
{
    for (std::size_t i = 0; i < _characterSlots.size(); ++i)
    {
        if (_characterSlots[i].playerId == playerId) return static_cast<int>(i);
    }
    return -1;
}

// slotOfPlayer() 的反向映射：快照里的 activePlayerId 由它生成。
std::uint8_t NetworkBattleBridge::playerOfSlot(int slot) const
{
    if (slot < 0 || slot >= static_cast<int>(_characterSlots.size())) return kInvalidPlayerId;
    return _characterSlots[static_cast<std::size_t>(slot)].playerId;
}

// 取得本地玩家在选角槽位表中的状态；供 CharacterSelectScene 刷新按钮文字。
NetworkBattleBridge::CharacterSlot* NetworkBattleBridge::localSlotState()
{
    if (_localSlot < 0 || _localSlot >= static_cast<int>(_characterSlots.size())) return nullptr;
    return &_characterSlots[static_cast<std::size_t>(_localSlot)];
}

const NetworkBattleBridge::CharacterSlot* NetworkBattleBridge::localSlotState() const
{
    if (_localSlot < 0 || _localSlot >= static_cast<int>(_characterSlots.size())) return nullptr;
    return &_characterSlots[static_cast<std::size_t>(_localSlot)];
}

// 本地玩家当前是否已准备；CharacterSelectScene::onReady() 用它切换准备/取消。
bool NetworkBattleBridge::localReady() const
{
    const auto* slot = localSlotState();
    return slot != nullptr && slot->ready;
}

// 本地玩家当前选择的角色 id；仅用于读取状态和调试，不参与房主权威判断。
std::string NetworkBattleBridge::localCharacterId() const
{
    const auto* slot = localSlotState();
    return slot != nullptr ? slot->characterId : "";
}

// 把已经序列化好的 JSON 作为 GAME_MESSAGE 发给 Node。
// 成员发送时 Node 会补真实 senderPlayerId 并交给房主；房主发送时 Node 会广播。
// 调用位置：选角、地图、奖励和战斗的所有 request/send 路径最终都走这里。
bool NetworkBattleBridge::sendPayload(LanSession& session, const std::string& payload)
{
    NetworkMessage message;
    message.type = MessageType::GAME_MESSAGE;
    message.payloadJson = payload;
    std::string error;
    if (!session.sendGameMessage(message, error))
    {
        _lastError = error;
        setNotice(error);
        return false;
    }
    return true;
}

// 房主向指定玩家发送 GAME_MESSAGE_TO（目前用于 ACTION_REJECTED 定向拒绝）。
// Node 会检查发送者确实是房主，然后只转发给 targetPlayerId 对应的连接。
bool NetworkBattleBridge::sendToPlayer(LanSession& session,
                                       std::uint8_t playerId,
                                       const std::string& payload)
{
    NetworkMessage message;
    message.type = MessageType::GAME_MESSAGE_TO;
    message.targetPlayerId = playerId;
    message.payloadJson = payload;
    std::string error;
    if (!session.sendGameMessage(message, error))
    {
        _lastError = error;
        return false;
    }
    return true;
}

// 比较 room.players 与本地槽位表，找出刚刚掉线或刚重连的玩家。
// 房主和成员都会调用：房主据此跳过掉线者回合并补发恢复状态，成员据此提示 UI。
void NetworkBattleBridge::syncConnectionState(
    LanSession& session,
    std::vector<std::uint8_t>& newlyConnected,
    std::vector<std::uint8_t>& newlyDisconnected)
{
    newlyConnected.clear();
    newlyDisconnected.clear();
    const auto& room = session.room();

    for (auto& slot : _characterSlots)
    {
        const PlayerSlot* current = room.findPlayer(slot.playerId);
        const bool connected = current != nullptr && current->connected;
        if (connected == slot.connected)
        {
            continue;
        }

        slot.connected = connected;
        if (connected)
        {
            newlyConnected.push_back(slot.playerId);
            setNotice(slot.name + " 已重新连接");
        }
        else
        {
            newlyDisconnected.push_back(slot.playerId);
            setNotice(slot.name + " 已断开，将跳过其回合");
        }
    }
}

// Battle 下标来自槽位表；没有对应连接或 ROOM_STATE 标记 connected=false 时返回 false。
bool NetworkBattleBridge::isSlotConnected(std::size_t slot) const
{
    return slot < _characterSlots.size()
        && _characterSlots[slot].connected;
}

// 房主在每次切换行动者后调用：如果当前轮到断线玩家，连续调用 endTurn()
// 自动跳过，直到轮到在线玩家、进入敌人阶段或战斗结束。
// 返回 true 表示至少跳过了一个回合，调用方需要广播新的战斗快照。
bool NetworkBattleBridge::autoSkipDisconnectedTurns(Battle& battle)
{
    bool skipped = false;
    while (!battle.finished()
           && battle.getPhase() == Phase::PLAYER
           && battle.activeIndex() < battle.characterCount()
           && !isSlotConnected(battle.activeIndex()))
    {
        battle.clearEvents();
        battle.endTurn();
        skipped = true;
    }
    return skipped;
}

// 房主向刚重连的成员补发当前阶段的最新权威状态。
// 调用位置：各场景 pollXxx() 检测到 ROOM_STATE connected=false -> true。
void NetworkBattleBridge::sendResumeState(LanSession& session,
                                          std::uint8_t targetPlayerId,
                                          RunState* run,
                                          Battle* battle)
{
    rapidjson::StringBuffer buffer;
    Writer writer(buffer);
    writer.StartObject();
    writer.Key("action"); writer.String("RESUME_STATE");

    if (_stage == Stage::CHARACTER_SELECT)
    {
        writer.Key("stage"); writer.String("CHARACTER");
        writer.Key("players");
        writer.StartArray();
        for (const auto& slot : _characterSlots)
        {
            writer.StartObject();
            writer.Key("playerId"); writer.Uint(slot.playerId);
            writer.Key("name"); writer.String(slot.name.c_str(), slot.name.size());
            writer.Key("characterId");
            writer.String(slot.characterId.c_str(), slot.characterId.size());
            writer.Key("ready"); writer.Bool(slot.ready);
            writer.Key("connected"); writer.Bool(slot.connected);
            writer.EndObject();
        }
        writer.EndArray();
    }
    else if (_stage == Stage::BATTLE && battle != nullptr && run != nullptr)
    {
        writer.Key("stage"); writer.String("BATTLE");
        writer.Key("run"); writeRunState(writer, *run);
        writer.Key("snapshot");
        writeBattleSnapshot(
            writer,
            *battle,
            *run,
            playerOfSlot(static_cast<int>(battle->activeIndex())));
    }
    else if (run != nullptr)
    {
        // REWARD 阶段没有独立可恢复的交互状态，先回到地图；
        // 房主下一次 RUN_STATE 会继续校准奖励结果。
        writer.Key("stage"); writer.String("MAP");
        writer.Key("run"); writeRunState(writer, *run);
    }
    else
    {
        return;
    }

    writer.EndObject();
    sendToPlayer(session, targetPlayerId,
                 std::string(buffer.GetString(), buffer.GetSize()));
}

// 重连客户端在大厅处理 RESUME_STATE：
// - MAP：直接还原 RunState，随后进入 MapScene；
// - BATTLE：暂存 snapshot，下一次 pollBattle() 时写入新创建的 Battle 镜像；
// - CHARACTER：回到角色选择，等待房主广播 CHARACTER_SELECTION_STATE。
bool NetworkBattleBridge::restoreResumedState(LanSession& session,
                                              RunState& run,
                                              const std::string& payloadJson,
                                              std::string& outStage)
{
    (void)session;
    rapidjson::Document root;
    root.Parse(payloadJson.c_str(), payloadJson.size());
    if (root.HasParseError() || !root.IsObject()
        || stringMember(root, "action") != "RESUME_STATE")
    {
        return false;
    }

    const std::string stage = stringMember(root, "stage");
    if (stage == "CHARACTER")
    {
        const auto players = root.FindMember("players");
        if (players != root.MemberEnd() && players->value.IsArray())
        {
            for (const auto& value : players->value.GetArray())
            {
                const int slot = slotOfPlayer(static_cast<std::uint8_t>(
                    uintMember(value, "playerId", kInvalidPlayerId)));
                if (slot < 0) continue;
                auto& target = _characterSlots[static_cast<std::size_t>(slot)];
                target.name = stringMember(value, "name", target.name);
                target.characterId = stringMember(value, "characterId");
                target.ready = boolMember(value, "ready");
                target.connected = boolMember(value, "connected", true);
            }
        }
        _stage = Stage::CHARACTER_SELECT;
        _hostCharacterStateSent = true;
        outStage = "CHARACTER";
        return true;
    }

    const auto runIt = root.FindMember("run");
    if (runIt == root.MemberEnd() || !readRunState(runIt->value, run))
    {
        return false;
    }

    _hostCharacterStateSent = true;
    _hostMapStateSent = true;
    _battleAnnounced = true;
    _waitingForResult = false;

    if (stage == "BATTLE")
    {
        const auto snapshotIt = root.FindMember("snapshot");
        if (snapshotIt == root.MemberEnd() || !snapshotIt->value.IsObject())
        {
            return false;
        }
        _resumeBattleSnapshotJson = compact(snapshotIt->value);
        _stage = Stage::BATTLE;
        _battleReady = false;
        outStage = "BATTLE";
    }
    else
    {
        _stage = Stage::MAP;
        _battleReady = false;
        outStage = "MAP";
    }
    return true;
}

// 建立角色选择状态机。
// 调用位置：GameManager::beginCharacterSelection() 收到 START 后。
// 按 room.players 的稳定顺序建立槽位，并记录本地玩家对应哪个槽位；后续成员
// 只提交自己的角色，槽位身份由 Node 写入的 playerId 决定。
void NetworkBattleBridge::beginCharacterSelection(LanSession& session, int playerCount)
{
    const Stage keep = Stage::CHARACTER_SELECT;
    reset();
    _stage = keep;
    _localPlayerId = session.localPlayerId();

    const auto& roomPlayers = session.room().players;
    const int count = std::min(
        std::max(1, playerCount),
        static_cast<int>(roomPlayers.size() > 0 ? roomPlayers.size() : 1));
    for (int i = 0; i < count; ++i)
    {
        CharacterSlot slot;
        if (i < static_cast<int>(roomPlayers.size()))
        {
            slot.playerId = roomPlayers[static_cast<std::size_t>(i)].playerId;
            slot.name = roomPlayers[static_cast<std::size_t>(i)].name;
            slot.connected = roomPlayers[static_cast<std::size_t>(i)].connected;
        }
        else if (i == 0)
        {
            slot.playerId = _localPlayerId;
            slot.connected = true;
        }
        _characterSlots.push_back(std::move(slot));
    }

    _localSlot = slotOfPlayer(_localPlayerId);
    if (_localSlot < 0) _localSlot = 0;
}

// 房主把完整选角/准备状态广播给所有成员。
// 调用位置：房主自己选角或准备、收到成员的 SELECT_CHARACTER/CHARACTER_READY。
// 成员只应用这份状态，不自行推断其他玩家是否已选好或已准备。
void NetworkBattleBridge::broadcastCharacterState(LanSession& session)
{
    rapidjson::StringBuffer buffer;
    Writer writer(buffer);
    writer.StartObject();
    writer.Key("action"); writer.String("CHARACTER_SELECTION_STATE");
    writer.Key("players");
    writer.StartArray();
    for (const auto& slot : _characterSlots)
    {
        writer.StartObject();
        writer.Key("playerId"); writer.Uint(slot.playerId);
        writer.Key("name"); writer.String(slot.name.c_str(), slot.name.size());
        writer.Key("characterId");
        writer.String(slot.characterId.c_str(), slot.characterId.size());
        writer.Key("ready"); writer.Bool(slot.ready);
        writer.Key("connected"); writer.Bool(slot.connected);
        writer.EndObject();
    }
    writer.EndArray();
    writer.EndObject();
    sendPayload(session, std::string(buffer.GetString(), buffer.GetSize()));
}

// 房主的选角完成闸门：只有所有槽位都选了角色且全部 ready 才触发。
// 通过后把 seed 和按槽位排列的角色列表发给所有人，并把阶段切到 MAP。
// 调用位置：房主本地准备、收到远程成员准备、以及收到角色选择后的状态更新路径。
void NetworkBattleBridge::tryCompleteCharacterSelection(LanSession& session)
{
    if (!isHost() || _runStartPending || _characterSlots.empty()) return;
    for (const auto& slot : _characterSlots)
    {
        if (slot.characterId.empty() || !slot.ready) return;
    }

    _runCharacters.clear();
    for (const auto& slot : _characterSlots) _runCharacters.push_back(slot.characterId);
    _runSeed = session.startConfig().seed;
    if (_runSeed == 0) _runSeed = 1;
    _runStartPending = true;
    _stage = Stage::MAP;
    _hostMapStateSent = false;

    rapidjson::StringBuffer buffer;
    Writer writer(buffer);
    writer.StartObject();
    writer.Key("action"); writer.String("CHARACTER_SELECTION_COMPLETE");
    writer.Key("seed"); writer.Uint(_runSeed);
    writer.Key("characters");
    writer.StartArray();
    for (const auto& id : _runCharacters) writer.String(id.c_str(), id.size());
    writer.EndArray();
    writer.EndObject();
    sendPayload(session, std::string(buffer.GetString(), buffer.GetSize()));
    setNotice("角色选择完成，正在进入地图");
}

// 处理“选择角色”命令。
// 成员：发送 SELECT_CHARACTER，返回 SUBMITTED，等待房主状态；
// 房主：直接更新自己的槽位、广播状态并返回 EXECUTED。
// 调用位置：CharacterSelectScene::selectCharacter()。
NetworkBattleBridge::CommandResult NetworkBattleBridge::selectCharacter(
    LanSession& session,
    const std::string& characterId)
{
    if (_stage != Stage::CHARACTER_SELECT || characterId.empty())
    {
        return CommandResult::REJECTED;
    }

    if (!isHost())
    {
        rapidjson::StringBuffer buffer;
        Writer writer(buffer);
        writer.StartObject();
        writer.Key("action"); writer.String("SELECT_CHARACTER");
        writer.Key("characterId"); writer.String(characterId.c_str(), characterId.size());
        writer.EndObject();
        return sendPayload(session, std::string(buffer.GetString(), buffer.GetSize()))
            ? CommandResult::SUBMITTED : CommandResult::REJECTED;
    }

    auto* slot = localSlotState();
    if (slot == nullptr) return CommandResult::REJECTED;
    slot->characterId = characterId;
    slot->ready = false;
    broadcastCharacterState(session);
    return CommandResult::EXECUTED;
}

// 处理“准备/取消准备”命令，调用位置：CharacterSelectScene::onReady()。
// 成员只发送 ready，房主验证“已选角色”后更新权威状态并广播；
// 只有所有槽位在房主侧都 ready 时才会调用 tryCompleteCharacterSelection()。
NetworkBattleBridge::CommandResult NetworkBattleBridge::setCharacterReady(
    LanSession& session,
    bool ready)
{
    if (_stage != Stage::CHARACTER_SELECT) return CommandResult::REJECTED;
    if (!isHost())
    {
        rapidjson::StringBuffer buffer;
        Writer writer(buffer);
        writer.StartObject();
        writer.Key("action"); writer.String("CHARACTER_READY");
        writer.Key("ready"); writer.Bool(ready);
        writer.EndObject();
        return sendPayload(session, std::string(buffer.GetString(), buffer.GetSize()))
            ? CommandResult::SUBMITTED : CommandResult::REJECTED;
    }

    auto* slot = localSlotState();
    if (slot == nullptr || (ready && slot->characterId.empty()))
    {
        setNotice("请先选择角色");
        return CommandResult::REJECTED;
    }
    slot->ready = ready;
    broadcastCharacterState(session);
    tryCompleteCharacterSelection(session);
    return CommandResult::EXECUTED;
}

// 场景确认是否收到了 CHARACTER_SELECTION_COMPLETE。
// 调用位置：CharacterSelectScene::processNetworkState() 每帧检查；返回 true 时
// 场景使用同一个 seed/characters 调用 startRunWithCharacterIds() 并进入地图。
bool NetworkBattleBridge::takeRunStart(std::uint32_t& seed,
                                       std::vector<std::string>& characters)
{
    if (!_runStartPending) return false;
    seed = _runSeed;
    characters = _runCharacters;
    _runStartPending = false;
    return !characters.empty();
}

// 房主广播完整 RunState（以及推进节点时的 outcome）。
// 调用位置：requestMapNode()、房主接收成员 MAP_SELECT_NODE、
// chooseRewardCard() 发放奖励卡，以及进入地图时的 MAP_SYNC。
bool NetworkBattleBridge::broadcastRunState(LanSession& session,
                                            const RunState& run,
                                            const MapNodeOutcome* outcome,
                                            const char* reason)
{
    rapidjson::StringBuffer buffer;
    Writer writer(buffer);
    writer.StartObject();
    writer.Key("action"); writer.String("RUN_STATE");
    writer.Key("reason"); writer.String(reason);
    writer.Key("run"); writeRunState(writer, run);
    if (outcome != nullptr)
    {
        writer.Key("outcome"); writeOutcome(writer, *outcome);
    }
    writer.EndObject();
    return sendPayload(session, std::string(buffer.GetString(), buffer.GetSize()));
}

bool NetworkBattleBridge::requestRest(LanSession& session, RunState& run,
                                      int nodeId, std::uint32_t cardUid)
{
    if (_stage != Stage::MAP) return false;
    if (isHost())
    {
        const int slot = slotOfPlayer(_localPlayerId);
        if (slot < 0 || !run.map.chooseRest(run, slot, nodeId, cardUid)) return false;
        broadcastRunState(session, run, nullptr, "REST_CHOICE");
        return true;
    }
    rapidjson::StringBuffer buffer;
    Writer writer(buffer);
    writer.StartObject();
    writer.Key("action"); writer.String("REST_CHOICE");
    writer.Key("chapter"); writer.Int(run.currentChapter());
    writer.Key("nodeId"); writer.Int(nodeId);
    writer.Key("cardUid"); writer.Uint(cardUid);
    writer.EndObject();
    return sendPayload(session, std::string(buffer.GetString(), buffer.GetSize()));
}

// 处理地图节点命令。
// 成员：发送 MAP_SELECT_NODE 并返回 false（节点还没执行）；
// 房主：验证并调用唯一一次 run.enterMapNode()，保存 outcome，广播 RUN_STATE。
// 返回 true 表示房主已执行；调用位置：MapScene::enterNode()。
bool NetworkBattleBridge::requestMapNode(LanSession& session,
                                         RunState& run,
                                         int nodeId)
{
    if (_stage != Stage::MAP) return false;
    if (!isHost())
    {
        rapidjson::StringBuffer buffer;
        Writer writer(buffer);
        writer.StartObject();
        writer.Key("action"); writer.String("MAP_SELECT_NODE");
        writer.Key("chapter"); writer.Int(run.currentChapter());
        writer.Key("nodeId"); writer.Int(nodeId);
        writer.EndObject();
        sendPayload(session, std::string(buffer.GetString(), buffer.GetSize()));
        return false;
    }

    const MapNodeOutcome outcome = run.enterMapNode(nodeId);
    if (!outcome.accepted)
    {
        setNotice("这个节点现在走不了");
        return false;
    }

    _pendingMapOutcome = outcome;
    _mapOutcomePending = true;
    _hostMapStateSent = true;
    broadcastRunState(session, run, &outcome, "MAP_NODE");
    if (outcome.nextState == GameState::BATTLE)
    {
        std::fill(std::begin(_rewardPicked), std::end(_rewardPicked), false);
        _stage = Stage::BATTLE;
        _battleAnnounced = false;
        _battleReady = true;
        _waitingForResult = false;
    }
    return true;
}

// 场景取走房主/收到的地图推进结果。
// MapScene::update() 和 enterNode() 通过它决定留在原地显示提示，还是切到 BATTLE。
bool NetworkBattleBridge::takeMapOutcome(MapNodeOutcome& outcome)
{
    if (!_mapOutcomePending) return false;
    outcome = _pendingMapOutcome;
    _mapOutcomePending = false;
    return true;
}

// 地图/奖励场景读取“RunState 被房主更新了”的脏标记。
// MapScene/RewardScene 每帧调用一次，取走后会刷新自身显示。
bool NetworkBattleBridge::takeRunStateRefresh()
{
    const bool value = _runStateDirty;
    _runStateDirty = false;
    return value;
}

// 生成并发送 ACTION_REJECTED。
// 房主本地失败时只保存 notice；远程成员失败时通过 GAME_MESSAGE_TO 只通知本人，
// 不会把无效操作广播给其他玩家。调用位置：所有房主校验失败分支。
void NetworkBattleBridge::rejectCommand(LanSession& session,
                                        std::uint8_t playerId,
                                        const char* action,
                                        std::uint32_t sequence,
                                        const char* reason)
{
    rapidjson::StringBuffer buffer;
    Writer writer(buffer);
    writer.StartObject();
    writer.Key("action"); writer.String("ACTION_REJECTED");
    writer.Key("command"); writer.String(action);
    writer.Key("sequence"); writer.Uint(sequence);
    writer.Key("reason"); writer.String(reason);
    writer.EndObject();
    const std::string payload(buffer.GetString(), buffer.GetSize());
    if (!isHost() || playerId == _localPlayerId) setNotice(reason);
    else sendToPlayer(session, playerId, payload);
}

// 房主生成一次权威战斗结果消息。
// 调用位置：requestPlayCard()/requestEndTurn() 的房主分支，以及房主进入战斗
// 第一帧的 BATTLE_STATE。events 供客户端 UI 播放反馈，snapshot 是最终依据。
void NetworkBattleBridge::broadcastBattleState(
    LanSession& session,
    const RunState& run,
    Battle& battle,
    const char* action,
    std::uint32_t sequence,
    const std::vector<BattleEvent>* events)
{
    rapidjson::StringBuffer buffer;
    Writer writer(buffer);
    writer.StartObject();
    writer.Key("action"); writer.String(action);
    writer.Key("sequence"); writer.Uint(sequence);
    writer.Key("success"); writer.Bool(true);
    writer.Key("events");
    writer.StartArray();
    if (events != nullptr)
    {
        for (const auto& event : *events) writeBattleEvent(writer, event);
    }
    writer.EndArray();
    writer.Key("snapshot");
    writeBattleSnapshot(writer, battle, run, playerOfSlot(static_cast<int>(battle.activeIndex())));
    writer.EndObject();
    sendPayload(session, std::string(buffer.GetString(), buffer.GetSize()));
}

// 处理出牌命令。
// 成员：本地不执行规则，只发送 sequence/handIndex/targetIndex，返回 SUBMITTED；
// 房主：验证真实玩家、是否当前回合和 Battle 规则，成功后广播 PLAY_CARD_RESULT。
// 调用位置：BattleScene::playSelected()。
NetworkBattleBridge::CommandResult NetworkBattleBridge::requestPlayCard(
    LanSession& session,
    RunState& run,
    Battle& battle,
    int handIndex,
    int targetIndex)
{
    if (_stage != Stage::BATTLE || battle.finished()) return CommandResult::REJECTED;

    if (!isHost())
    {
        if (_waitingForResult || handIndex < 0) return CommandResult::REJECTED;
        const std::uint32_t sequence = _nextSequence++;
        rapidjson::StringBuffer buffer;
        Writer writer(buffer);
        writer.StartObject();
        writer.Key("action"); writer.String("PLAY_CARD");
        writer.Key("sequence"); writer.Uint(sequence);
        writer.Key("handIndex"); writer.Int(handIndex);
        writer.Key("targetIndex"); writer.Int(targetIndex);
        writer.EndObject();
        if (!sendPayload(session, std::string(buffer.GetString(), buffer.GetSize())))
        {
            return CommandResult::REJECTED;
        }
        _waitingForResult = true;
        _lastSubmittedSequence = sequence;
        return CommandResult::SUBMITTED;
    }

    const std::uint32_t sequence = _nextSequence++;
    const std::uint8_t sender = _localPlayerId;
    const int senderSlot = slotOfPlayer(sender);
    if (senderSlot < 0 || static_cast<std::size_t>(senderSlot) != battle.activeIndex())
    {
        setNotice("现在不是你的回合");
        return CommandResult::REJECTED;
    }
    battle.clearEvents();
    if (!battle.playCard(static_cast<std::size_t>(handIndex), targetIndex))
    {
        setNotice("这张牌现在打不出去");
        return CommandResult::REJECTED;
    }
    const std::vector<BattleEvent> events = battle.events();
    broadcastBattleState(session, run, battle, "PLAY_CARD_RESULT", sequence, &events);
    return CommandResult::EXECUTED;
}

// 处理结束回合命令。
// 成员只提交请求；房主检查当前行动玩家后调用唯一一次 battle.endTurn()，再广播
// END_TURN_RESULT。调用位置：BattleScene::onEndTurn()。
NetworkBattleBridge::CommandResult NetworkBattleBridge::requestEndTurn(
    LanSession& session,
    RunState& run,
    Battle& battle)
{
    if (_stage != Stage::BATTLE || battle.finished()) return CommandResult::REJECTED;
    if (!isHost())
    {
        if (_waitingForResult) return CommandResult::REJECTED;
        const std::uint32_t sequence = _nextSequence++;
        rapidjson::StringBuffer buffer;
        Writer writer(buffer);
        writer.StartObject();
        writer.Key("action"); writer.String("END_TURN");
        writer.Key("sequence"); writer.Uint(sequence);
        writer.EndObject();
        if (!sendPayload(session, std::string(buffer.GetString(), buffer.GetSize())))
        {
            return CommandResult::REJECTED;
        }
        _waitingForResult = true;
        _lastSubmittedSequence = sequence;
        return CommandResult::SUBMITTED;
    }

    const std::uint32_t sequence = _nextSequence++;
    if (static_cast<int>(battle.activeIndex()) != _localSlot)
    {
        setNotice("现在不是你的回合");
        return CommandResult::REJECTED;
    }
    const std::vector<BattleEvent> before = battle.events();
    battle.clearEvents();
    battle.endTurn();
    autoSkipDisconnectedTurns(battle);
    const std::vector<BattleEvent> events = battle.events();
    broadcastBattleState(session, run, battle, "END_TURN_RESULT", sequence, &events);
    return CommandResult::EXECUTED;
}

// 客户端场景消费“刚应用过房主快照”的标记。
// BattleScene::update() 取到 true 后调用 refreshHud() 重建手牌和战斗数值。
bool NetworkBattleBridge::takeBattleRefresh()
{
    const bool value = _battleDirty;
    _battleDirty = false;
    return value;
}

// 取走仅供 UI 播放的战斗事件副本。
// 房主/成员在应用快照后由 BattleScene::update() 调用；不影响权威 Battle.events()。
std::vector<BattleEvent> NetworkBattleBridge::takeVisualEvents()
{
    auto result = std::move(_visualEvents);
    _visualEvents.clear();
    return result;
}

// 取走一条给界面显示的提示（成功/拒绝/连接错误）。
// 调用位置：选角、地图、奖励和战斗场景每帧的 poll 之后。
bool NetworkBattleBridge::takeNotice(std::string& notice)
{
    if (_notice.empty()) return false;
    notice = _notice;
    _notice.clear();
    return true;
}

// 角色选择场景每帧调用的网络泵。
// 调用位置：CharacterSelectScene::processNetworkState()。
// 房主首次调用会广播初始 CHARACTER_SELECTION_STATE；之后把 LanSession 收到的
// GAME_MESSAGE 交给 handleCharacterMessage()，并优先处理上次暂存的下一阶段消息。
void NetworkBattleBridge::pollCharacterSelection(LanSession& session)
{
    if (_stage != Stage::CHARACTER_SELECT) return;
    if (isHost() && !_hostCharacterStateSent)
    {
        _hostCharacterStateSent = true;
        broadcastCharacterState(session);
    }
    auto deferred = std::move(_deferredMessages);
    _deferredMessages.clear();
    for (const auto& message : deferred)
    {
        handleGameMessage(session, message, nullptr, nullptr);
    }
    const auto events = session.takeEvents();
    for (const auto& event : events)
    {
        if (event.type == NetworkEventType::GAME_MESSAGE)
            handleGameMessage(session, event.message, nullptr, nullptr);
        else if (event.type == NetworkEventType::NETWORK_ERROR
                 || event.type == NetworkEventType::CONNECTION_LOST)
        {
            _lastError = event.detail.empty() ? "连接已断开" : event.detail;
            setNotice(_lastError);
        }
    }

    std::vector<std::uint8_t> newlyConnected;
    std::vector<std::uint8_t> newlyDisconnected;
    syncConnectionState(session, newlyConnected, newlyDisconnected);
    if (isHost())
    {
        for (std::uint8_t playerId : newlyConnected)
        {
            sendResumeState(session, playerId, nullptr, nullptr);
            broadcastCharacterState(session);
        }
    }
}

// 地图场景创建时调用，把阶段从奖励/战斗切回 MAP。
// 同时清除战斗公告标记并允许下一次 pollMap() 发送一次完整 MAP_SYNC。
void NetworkBattleBridge::enterMapScene(LanSession& session, RunState& run)
{
    (void)session;
    (void)run;
    if (!active()) return;
    _stage = Stage::MAP;
    _hostMapStateSent = false;
    _battleAnnounced = false;
    _battleReady = false;
    _waitingForResult = false;
}

// 地图场景每帧调用的网络泵。
// 调用位置：MapScene::update()。房主首次进入会广播 MAP_SYNC；成员在这里处理
// RUN_STATE/outcome，handleMapMessage() 会把新 RunState 写回 GameManager。
void NetworkBattleBridge::pollMap(LanSession& session, RunState& run)
{
    if (_stage != Stage::MAP) return;
    if (isHost() && !_hostMapStateSent)
    {
        _hostMapStateSent = true;
        broadcastRunState(session, run, nullptr, "MAP_SYNC");
    }
    auto deferred = std::move(_deferredMessages);
    _deferredMessages.clear();
    for (const auto& message : deferred)
    {
        handleGameMessage(session, message, &run, nullptr);
    }
    const auto events = session.takeEvents();
    for (const auto& event : events)
    {
        if (event.type == NetworkEventType::GAME_MESSAGE)
            handleGameMessage(session, event.message, &run, nullptr);
        else if (event.type == NetworkEventType::NETWORK_ERROR
                 || event.type == NetworkEventType::CONNECTION_LOST)
        {
            _lastError = event.detail.empty() ? "连接已断开" : event.detail;
            setNotice(_lastError);
        }
    }

    std::vector<std::uint8_t> newlyConnected;
    std::vector<std::uint8_t> newlyDisconnected;
    syncConnectionState(session, newlyConnected, newlyDisconnected);
    if (isHost())
    {
        // An absent teammate should not block the entire party at camp.
        bool changed = false;
        for (std::size_t i = 0; i < run.players.size(); ++i)
        {
            if (run.players[i].restPending && !isSlotConnected(i) &&
                run.map.chooseRest(run, i, run.map.progress().currentNodeId, 0))
                changed = true;
        }
        if (changed)
        {
            _runStateDirty = true;
            broadcastRunState(session, run, nullptr, "REST_OFFLINE");
        }
        for (std::uint8_t playerId : newlyConnected)
        {
            sendResumeState(session, playerId, &run, nullptr);
        }
    }
}

// 奖励场景创建时调用，把阶段标记为 REWARD。
// 这样房主/成员都知道接下来收到的是 REWARD_PICK_CARD 和奖励后的 RUN_STATE。
void NetworkBattleBridge::enterRewardScene(LanSession& session)
{
    (void)session;
    if (!active()) return;
    _stage = Stage::REWARD;
    std::fill(std::begin(_chapterReady), std::end(_chapterReady), false);
    _chapterExitPending = false;
    _hostMapStateSent = false;
    _battleAnnounced = false;
    _battleReady = false;
    _waitingForResult = false;
}

// 奖励场景每帧调用的网络泵。
// 调用位置：RewardScene::update()。它接收房主发回的 RUN_STATE（reason=REWARD_CARD）
// 和 ACTION_REJECTED，并设置 _runStateDirty 供场景读取。
void NetworkBattleBridge::pollReward(LanSession& session, RunState& run)
{
    if (_stage != Stage::REWARD) return;
    auto deferred = std::move(_deferredMessages);
    _deferredMessages.clear();
    for (const auto& message : deferred)
    {
        handleGameMessage(session, message, &run, nullptr);
    }
    const auto events = session.takeEvents();
    for (const auto& event : events)
    {
        if (event.type == NetworkEventType::GAME_MESSAGE)
            handleGameMessage(session, event.message, &run, nullptr);
        else if (event.type == NetworkEventType::NETWORK_ERROR
                 || event.type == NetworkEventType::CONNECTION_LOST)
        {
            _lastError = event.detail.empty() ? "连接已断开" : event.detail;
            setNotice(_lastError);
        }
    }

    std::vector<std::uint8_t> newlyConnected;
    std::vector<std::uint8_t> newlyDisconnected;
    syncConnectionState(session, newlyConnected, newlyDisconnected);
    if (isHost())
    {
        for (std::uint8_t playerId : newlyConnected)
        {
            // 奖励期间重连的成员直接回地图，无法再次按下确认。
            if (playerId < kMaxPlayers) _chapterReady[playerId] = true;
            sendResumeState(session, playerId, &run, nullptr);
        }
        if (!run.map.progress().bossDefeated || !_chapterReady[0] || _chapterExitPending) return;
        for (const auto& slot : _characterSlots)
        {
            if (slot.connected && slot.playerId < kMaxPlayers && !_chapterReady[slot.playerId]) return;
        }

        // 只有广播成功才替换房主的地图。队友的选牌命令已先于确认命令处理。
        RunState next = run;
        if (!next.isVictory() && !next.advanceChapter()) return;
        if (!broadcastRunState(session, next, nullptr, "CHAPTER_END")) return;
        run = std::move(next);
        _chapterReady[0] = false;
        _chapterExitPending = true;
    }
}

bool NetworkBattleBridge::finishChapterRewards(LanSession& session, const RunState& run)
{
    if (_stage != Stage::REWARD || !run.map.progress().bossDefeated ||
        _localPlayerId >= kMaxPlayers || _chapterReady[_localPlayerId]) return false;
    if (!isHost())
    {
        rapidjson::StringBuffer buffer;
        Writer writer(buffer);
        writer.StartObject();
        writer.Key("action"); writer.String("CHAPTER_READY");
        writer.Key("chapter"); writer.Int(run.currentChapter());
        writer.EndObject();
        if (!sendPayload(session, std::string(buffer.GetString(), buffer.GetSize()))) return false;
    }
    _chapterReady[_localPlayerId] = true;
    return true;
}

bool NetworkBattleBridge::takeChapterExit()
{
    const bool pending = _chapterExitPending;
    _chapterExitPending = false;
    return pending;
}

// 处理三选一奖励卡牌。
// 成员：发送卡牌 id，返回 SUBMITTED；房主：验证角色奖励池与重复领取，创建
// 带权威 uid 的 CardInstance 加入该玩家牌组并广播 RUN_STATE。
// 调用位置：RewardScene::openCardPicker() 的“确定”按钮回调。
NetworkBattleBridge::CommandResult NetworkBattleBridge::chooseRewardCard(
    LanSession& session,
    RunState& run,
    const std::string& cardId,
    bool upgraded)
{
    if (!active() || cardId.empty()) return CommandResult::REJECTED;
    if (!isHost())
    {
        rapidjson::StringBuffer buffer;
        Writer writer(buffer);
        writer.StartObject();
        writer.Key("action"); writer.String("REWARD_PICK_CARD");
        writer.Key("chapter"); writer.Int(run.currentChapter());
        writer.Key("nodeId"); writer.Int(run.map.progress().currentNodeId);
        writer.Key("cardId"); writer.String(cardId.c_str(), cardId.size());
        writer.Key("upgraded"); writer.Bool(upgraded);
        writer.EndObject();
        return sendPayload(session, std::string(buffer.GetString(), buffer.GetSize()))
            ? CommandResult::SUBMITTED : CommandResult::REJECTED;
    }

    auto& player = run.at(static_cast<std::size_t>(std::max(0, _localSlot)));
    const auto& pool = CardDatabase::instance().idsOfPool(player.characterId);
    if (std::find(pool.begin(), pool.end(), cardId) == pool.end())
    {
        setNotice("这张卡牌不在当前角色的奖励池中");
        return CommandResult::REJECTED;
    }
    if (_localPlayerId < kMaxPlayers && _rewardPicked[_localPlayerId])
    {
        setNotice("本次奖励已经选择过卡牌");
        return CommandResult::REJECTED;
    }
    if (_localPlayerId < kMaxPlayers) _rewardPicked[_localPlayerId] = true;
    player.deck.push_back(CardDatabase::instance().makeInstance(cardId, upgraded));
    broadcastRunState(session, run, nullptr, "REWARD_CARD");
    return CommandResult::EXECUTED;
}

// 战斗场景每帧调用的网络泵。
// 调用位置：BattleScene::update()。
// 房主首帧广播一次 BATTLE_STATE；成员在这里处理房主快照和定向拒绝。
// 暂存的 BATTLE_STATE 也会在本函数中优先处理，避免切场景时丢初始快照。
void NetworkBattleBridge::pollBattle(LanSession& session, RunState& run, Battle& battle)
{
    if (_stage != Stage::BATTLE) return;
    battle.setLocalPlayer(static_cast<std::size_t>(std::max(0, _localSlot)));

    // 重连后的第一帧：把大厅阶段保存的 RESUME_STATE.snapshot 写入新 Battle。
    if (!isHost() && !_battleReady && !_resumeBattleSnapshotJson.empty())
    {
        rapidjson::Document snapshot;
        snapshot.Parse(_resumeBattleSnapshotJson.c_str(), _resumeBattleSnapshotJson.size());
        if (!snapshot.HasParseError() && applyBattleSnapshot(snapshot, battle, run))
        {
            _battleDirty = true;
            _battleReady = true;
        }
        _resumeBattleSnapshotJson.clear();
    }

    if (isHost() && !_battleAnnounced)
    {
        _battleAnnounced = true;
        _battleReady = true;
        // 如果玩家在进入战斗前就已掉线，初始快照直接跳过其回合。
        autoSkipDisconnectedTurns(battle);
        broadcastBattleState(session, run, battle, "BATTLE_STATE");
    }

    auto deferred = std::move(_deferredMessages);
    _deferredMessages.clear();
    for (const auto& message : deferred)
    {
        handleGameMessage(session, message, &run, &battle);
    }
    const auto events = session.takeEvents();
    for (const auto& event : events)
    {
        if (event.type == NetworkEventType::GAME_MESSAGE)
            handleGameMessage(session, event.message, &run, &battle);
        else if (event.type == NetworkEventType::NETWORK_ERROR
                 || event.type == NetworkEventType::CONNECTION_LOST)
        {
            _lastError = event.detail.empty() ? "连接已断开" : event.detail;
            setNotice(_lastError);
            _waitingForResult = false;
        }
    }

    std::vector<std::uint8_t> newlyConnected;
    std::vector<std::uint8_t> newlyDisconnected;
    syncConnectionState(session, newlyConnected, newlyDisconnected);

    if (!isHost()) return;

    for (std::uint8_t playerId : newlyConnected)
    {
        sendResumeState(session, playerId, &run, &battle);
    }

    if (!newlyDisconnected.empty() && autoSkipDisconnectedTurns(battle))
    {
        _battleDirty = true;
        broadcastBattleState(session, run, battle, "PLAYER_DISCONNECTED");
    }
}

// 所有 GAME_MESSAGE 的总分派器。
// 调用位置：上面四个 pollXxx()。先解析 payload.action，再按阶段送到角色、
// 地图/奖励或战斗处理器；不属于当前阶段的下一场景消息会暂存到
// _deferredMessages，而不是直接丢弃。
void NetworkBattleBridge::handleGameMessage(LanSession& session,
                                            const NetworkMessage& message,
                                            RunState* run,
                                            Battle* battle)
{
    rapidjson::Document root;
    root.Parse(message.payloadJson.c_str(), message.payloadJson.size());
    if (root.HasParseError() || !root.IsObject()) return;
    const std::string action = stringMember(root, "action");
    if (action.empty()) return;

    if (action == "SELECT_CHARACTER" || action == "CHARACTER_READY"
        || action == "CHARACTER_SELECTION_STATE"
        || action == "CHARACTER_SELECTION_COMPLETE")
    {
        if (_stage == Stage::CHARACTER_SELECT)
        {
            handleCharacterMessage(session, root, message);
        }
        return;
    }
    if (action == "REST_CHOICE" || action == "MAP_SELECT_NODE" || action == "RUN_STATE"
        || action == "REWARD_PICK_CARD" || action == "CHAPTER_READY")
    {
        // 成员可能比房主更早进入奖励页，等战斗场景切换后再按原顺序处理。
        if (_stage == Stage::BATTLE && (action == "CHAPTER_READY" || action == "REWARD_PICK_CARD" ||
            (action == "RUN_STATE" && stringMember(root, "reason") == "REWARD_CARD")))
        {
            _deferredMessages.push_back(message);
            return;
        }
        if (run != nullptr && (_stage == Stage::MAP || _stage == Stage::REWARD))
        {
            handleMapMessage(session, message, root, *run);
        }
        else if (run == nullptr && (_stage == Stage::MAP || _stage == Stage::REWARD))
        {
            _deferredMessages.push_back(message);
        }
        return;
    }
    if (action == "PLAY_CARD" || action == "END_TURN" || action == "PLAY_CARD_RESULT"
        || action == "END_TURN_RESULT" || action == "BATTLE_STATE"
        || action == "ACTION_REJECTED" || action == "PLAYER_DISCONNECTED")
    {
        if (run == nullptr) return;
        if (action != "ACTION_REJECTED" && battle == nullptr)
        {
            if (!isHost())
            {
                _deferredMessages.push_back(message);
            }
            return;
        }
        if (action != "ACTION_REJECTED" && _stage != Stage::BATTLE) return;
        handleBattleMessage(session, root, *run, battle, message);
    }
}

// 处理角色选择协议。
// 成员侧：只接受 senderPlayerId=0 的房主消息，并应用 STATE/COMPLETE。
// 房主侧：忽略客户端伪造的 slot，只按 Node 写入的 senderPlayerId 找槽位。
// 调用链：CharacterSelectScene::processNetworkState -> pollCharacterSelection -> 本函数。
void NetworkBattleBridge::handleCharacterMessage(LanSession& session,
                                                 const rapidjson::Value& root,
                                                 const NetworkMessage& message)
{
    const std::string action = stringMember(root, "action");
    if (!isHost())
    {
        if (message.senderPlayerId != 0) return;
        if (action == "CHARACTER_SELECTION_STATE")
        {
            const auto players = root.FindMember("players");
            if (players == root.MemberEnd() || !players->value.IsArray()) return;
            for (const auto& value : players->value.GetArray())
            {
                const int slot = slotOfPlayer(static_cast<std::uint8_t>(
                    uintMember(value, "playerId", kInvalidPlayerId)));
                if (slot < 0) continue;
                auto& target = _characterSlots[static_cast<std::size_t>(slot)];
                target.name = stringMember(value, "name", target.name);
                target.characterId = stringMember(value, "characterId");
                target.ready = boolMember(value, "ready");
                target.connected = boolMember(value, "connected", true);
            }
            return;
        }
        if (action == "CHARACTER_SELECTION_COMPLETE")
        {
            const auto seed = root.FindMember("seed");
            const auto characters = root.FindMember("characters");
            if (seed == root.MemberEnd() || !seed->value.IsUint()
                || characters == root.MemberEnd() || !characters->value.IsArray())
            {
                return;
            }
            _runSeed = seed->value.GetUint();
            _runCharacters.clear();
            for (const auto& value : characters->value.GetArray())
            {
                if (value.IsString())
                {
                    _runCharacters.emplace_back(value.GetString(), value.GetStringLength());
                }
            }
            if (_runCharacters.empty() || _runCharacters.size() != _characterSlots.size()) return;
            _runStartPending = true;
            _stage = Stage::MAP;
            _hostMapStateSent = false;
            setNotice("角色选择完成，正在进入地图");
        }
        return;
    }

    // 房主只信任 Node 写入的 senderPlayerId；slot 即使出现在 JSON 里也忽略。
    if (action == "SELECT_CHARACTER")
    {
        const int slot = slotOfPlayer(message.senderPlayerId);
        const std::string characterId = stringMember(root, "characterId");
        if (slot < 0 || characterId.empty()
            || CharacterDatabase::instance().find(characterId) == nullptr)
        {
            return;
        }
        auto& target = _characterSlots[static_cast<std::size_t>(slot)];
        target.characterId = characterId;
        target.ready = false;
        broadcastCharacterState(session);
    }
    else if (action == "CHARACTER_READY")
    {
        const int slot = slotOfPlayer(message.senderPlayerId);
        if (slot < 0) return;
        auto& target = _characterSlots[static_cast<std::size_t>(slot)];
        const bool ready = boolMember(root, "ready");
        if (ready && target.characterId.empty()) return;
        target.ready = ready;
        broadcastCharacterState(session);
        tryCompleteCharacterSelection(session);
    }
}

// 处理地图与奖励的 RunState 协议。
// 房主运行 MAP_SELECT_NODE 和 REWARD_PICK_CARD 的权威逻辑；
// 成员只接受 senderPlayerId=0 的 RUN_STATE，并覆盖本地 run 与待处理 outcome。
// 调用链：pollMap()/pollReward() -> handleGameMessage() -> 本函数。
void NetworkBattleBridge::handleMapMessage(LanSession& session,
                                           const NetworkMessage& message,
                                           const rapidjson::Value& root,
                                           RunState& run)
{
    const std::string action = stringMember(root, "action");
    if (!isHost())
    {
        if (action != "RUN_STATE" || message.senderPlayerId != 0) return;
        const auto runIt = root.FindMember("run");
        if (runIt == root.MemberEnd() || !readRunState(runIt->value, run)) return;

        if (stringMember(root, "reason") == "CHAPTER_END") _chapterExitPending = true;
        const auto outcomeIt = root.FindMember("outcome");
        if (outcomeIt != root.MemberEnd() && outcomeIt->value.IsObject())
        {
            _pendingMapOutcome = readOutcome(outcomeIt->value);
            _mapOutcomePending = _pendingMapOutcome.accepted;
            if (_pendingMapOutcome.nextState == GameState::BATTLE)
            {
                std::fill(std::begin(_rewardPicked), std::end(_rewardPicked), false);
                _stage = Stage::BATTLE;
                _battleAnnounced = false;
                _battleReady = false;
                _waitingForResult = false;
            }
        }
        _runStateDirty = true;
        return;
    }

    // 章节切换后节点编号会从零开始，旧命令不能落在新地图的同号节点上。
    if (intMember(root, "chapter") != run.currentChapter()) return;
    if (action == "CHAPTER_READY")
    {
        if (_stage == Stage::REWARD && run.map.progress().bossDefeated &&
            message.senderPlayerId < kMaxPlayers && slotOfPlayer(message.senderPlayerId) >= 0)
            _chapterReady[message.senderPlayerId] = true;
        return;
    }
    if (action == "REST_CHOICE")
    {
        const int slot = slotOfPlayer(message.senderPlayerId);
        const auto uid = root.FindMember("cardUid");
        if (_stage == Stage::MAP && slot >= 0 && uid != root.MemberEnd() && uid->value.IsUint() &&
            run.map.chooseRest(run, slot, intMember(root, "nodeId", -1), uid->value.GetUint()))
        {
            _runStateDirty = true;
            broadcastRunState(session, run, nullptr, "REST_CHOICE");
        }
        return;
    }


    if (action == "REWARD_PICK_CARD")
    {
        if (intMember(root, "nodeId", -1) != run.map.progress().currentNodeId) return;
        const int slot = slotOfPlayer(message.senderPlayerId);
        if (slot < 0 || message.senderPlayerId >= kMaxPlayers) return;
        if (_rewardPicked[message.senderPlayerId] || (_stage == Stage::REWARD && _chapterReady[message.senderPlayerId]))
        {
            setNotice("该玩家本次奖励已经选过卡牌");
            return;
        }
        auto& player = run.at(static_cast<std::size_t>(slot));
        const std::string cardId = stringMember(root, "cardId");
        const auto& pool = CardDatabase::instance().idsOfPool(player.characterId);
        if (std::find(pool.begin(), pool.end(), cardId) == pool.end())
        {
            rejectCommand(session, message.senderPlayerId, "REWARD_PICK_CARD", 0,
                          "CARD_NOT_IN_REWARD_POOL");
            return;
        }
        _rewardPicked[message.senderPlayerId] = true;
        player.deck.push_back(CardDatabase::instance().makeInstance(
            cardId, boolMember(root, "upgraded")));
        broadcastRunState(session, run, nullptr, "REWARD_CARD");
        return;
    }

    if (action != "MAP_SELECT_NODE") return;
    if (slotOfPlayer(message.senderPlayerId) < 0)
    {
        rejectCommand(session, message.senderPlayerId, "MAP_SELECT_NODE", 0, "PLAYER_NOT_IN_ROOM");
        return;
    }
    const int nodeId = intMember(root, "nodeId", -1);
    const MapNodeOutcome outcome = run.enterMapNode(nodeId);
    if (!outcome.accepted)
    {
        rejectCommand(session, message.senderPlayerId, "MAP_SELECT_NODE", 0, "NODE_NOT_AVAILABLE");
        return;
    }

    _pendingMapOutcome = outcome;
    _mapOutcomePending = true;
    _hostMapStateSent = true;
    broadcastRunState(session, run, &outcome, "MAP_NODE");
    if (outcome.nextState == GameState::BATTLE)
    {
        std::fill(std::begin(_rewardPicked), std::end(_rewardPicked), false);
        _stage = Stage::BATTLE;
        _battleAnnounced = false;
        _battleReady = true;
        _waitingForResult = false;
    }
}

// 处理战斗命令与房主结果。
// 房主：检查发送者、序号防重、当前行动者，再调用 Battle 并广播结果。
// 成员：只接受 sender=0 的 BATTLE_STATE/PLAY_CARD_RESULT/END_TURN_RESULT，
// 用 applyBattleSnapshot() 替换镜像；ACTION_REJECTED 只关闭等待状态并提示原因。
// 调用链：pollBattle() -> handleGameMessage() -> 本函数。
void NetworkBattleBridge::handleBattleMessage(LanSession& session,
                                              const rapidjson::Value& root,
                                              RunState& run,
                                              Battle* battle,
                                              const NetworkMessage& message)
{
    const std::string action = stringMember(root, "action");

    if (!isHost())
    {
        if (action == "ACTION_REJECTED")
        {
            const std::uint32_t sequence = uintMember(root, "sequence");
            if (sequence == _lastSubmittedSequence || sequence == 0)
            {
                _waitingForResult = false;
                setNotice(stringMember(root, "reason", "操作被房主拒绝"));
            }
            return;
        }
        if (message.senderPlayerId != 0 || battle == nullptr) return;

        if (action == "BATTLE_STATE" || action == "PLAY_CARD_RESULT"
            || action == "END_TURN_RESULT" || action == "PLAYER_DISCONNECTED")
        {
            const auto snapshotIt = root.FindMember("snapshot");
            if (snapshotIt == root.MemberEnd()
                || !applyBattleSnapshot(snapshotIt->value, *battle, run))
            {
                setNotice("收到无法识别的战斗快照");
                return;
            }

            // Preserve earlier messages received during this frame.
            const auto eventsIt = root.FindMember("events");
            if (eventsIt != root.MemberEnd() && eventsIt->value.IsArray())
            {
                for (const auto& value : eventsIt->value.GetArray())
                {
                    if (value.IsObject()) _visualEvents.push_back(readBattleEvent(value));
                }
            }
            _battleDirty = true;
            _battleReady = true;
            _waitingForResult = false;
        }
        return;
    }

    // 房间、角色和地图相关消息可能在同一帧到齐；房主战斗阶段只处理战斗命令。
    if (action != "PLAY_CARD" && action != "END_TURN") return;
    if (battle == nullptr || _stage != Stage::BATTLE)
    {
        rejectCommand(session, message.senderPlayerId, action.c_str(), 0, "BATTLE_NOT_READY");
        return;
    }

    const int senderSlot = slotOfPlayer(message.senderPlayerId);
    const std::uint32_t sequence = uintMember(root, "sequence");
    if (senderSlot < 0)
    {
        rejectCommand(session, message.senderPlayerId, action.c_str(), sequence, "PLAYER_NOT_IN_ROOM");
        return;
    }
    if (sequence == 0
        || (message.senderPlayerId < kMaxPlayers
            && sequence <= _lastAcceptedSequence[message.senderPlayerId]))
    {
        rejectCommand(session, message.senderPlayerId, action.c_str(), sequence, "DUPLICATE_OR_STALE_COMMAND");
        return;
    }
    _lastAcceptedSequence[message.senderPlayerId] = sequence;

    if (battle->finished())
    {
        rejectCommand(session, message.senderPlayerId, action.c_str(), sequence, "BATTLE_FINISHED");
        return;
    }
    if (static_cast<std::size_t>(senderSlot) != battle->activeIndex())
    {
        rejectCommand(session, message.senderPlayerId, action.c_str(), sequence, "NOT_YOUR_TURN");
        return;
    }

    if (action == "PLAY_CARD")
    {
        battle->clearEvents();
        const int handIndex = intMember(root, "handIndex", -1);
        const int targetIndex = intMember(root, "targetIndex", -1);
        if (handIndex < 0 || !battle->playCard(
                static_cast<std::size_t>(handIndex), targetIndex))
        {
            rejectCommand(session, message.senderPlayerId, "PLAY_CARD", sequence, "CARD_CANNOT_BE_PLAYED");
            return;
        }
        const std::vector<BattleEvent> events = battle->events();
        _visualEvents.insert(_visualEvents.end(), events.begin(), events.end());
        _battleDirty = true;
        broadcastBattleState(session, run, *battle, "PLAY_CARD_RESULT", sequence, &events);
    }
    else
    {
        battle->clearEvents();
        battle->endTurn();
        autoSkipDisconnectedTurns(*battle);
        const std::vector<BattleEvent> events = battle->events();
        _visualEvents.insert(_visualEvents.end(), events.begin(), events.end());
        _battleDirty = true;
        broadcastBattleState(session, run, *battle, "END_TURN_RESULT", sequence, &events);
    }
}

} // namespace network
