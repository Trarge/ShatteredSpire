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

Phase parsePhase(const std::string& name)
{
    if (name == "VICTORY") return Phase::VICTORY;
    if (name == "DEFEAT") return Phase::DEFEAT;
    if (name == "ENEMY") return Phase::ENEMY;
    return Phase::PLAYER;
}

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

GameState parseGameState(const std::string& name)
{
    if (name == "BATTLE") return GameState::BATTLE;
    if (name == "REWARD") return GameState::REWARD;
    if (name == "GAME_OVER") return GameState::GAME_OVER;
    return GameState::MAP;
}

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

std::string stringMember(const rapidjson::Value& object,
                         const char* key,
                         const std::string& fallback = "")
{
    if (!object.IsObject()) return fallback;
    const auto it = object.FindMember(key);
    if (it == object.MemberEnd() || !it->value.IsString()) return fallback;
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

void writeCard(Writer& writer, const CardInstance& card)
{
    writer.StartObject();
    writer.Key("cardId");
    writer.String(card.defId.c_str(), card.defId.size());
    writer.Key("upgraded");
    writer.Bool(card.upgraded);
    writer.Key("constModifier");
    writer.Int(card.constModifier);
    writer.Key("cardUid");
    writer.Uint(card.uid);
    writer.EndObject();
}

CardInstance readCard(const rapidjson::Value& value)
{
    CardInstance card;
    card.defId = stringMember(value, "cardId");
    card.upgraded = boolMember(value, "upgraded");
    card.constModifier = intMember(value, "constModifier");
    card.uid = uintMember(value, "cardUid");
    return card;
}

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

RelicInstance readRelic(const rapidjson::Value& value)
{
    RelicInstance relic;
    relic.defId = stringMember(value, "relicId");
    relic.counter = intMember(value, "counter");
    relic.used = boolMember(value, "used");
    return relic;
}

void writeRelics(Writer& writer,
                 const char* key,
                 const std::vector<RelicInstance>& relics)
{
    writer.Key(key);
    writer.StartArray();
    for (const auto& relic : relics) writeRelic(writer, relic);
    writer.EndArray();
}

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
    writer.EndObject();
}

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
    return character;
}

void writeRunState(Writer& writer, const RunState& run)
{
    writer.StartObject();
    writer.Key("seed"); writer.Uint(run.seed);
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

bool readRunState(const rapidjson::Value& value, RunState& output)
{
    if (!value.IsObject()) return false;
    const auto seedIt = value.FindMember("seed");
    if (seedIt == value.MemberEnd() || !seedIt->value.IsUint()) return false;

    RunState loaded;
    loaded.seed = seedIt->value.GetUint();
    loaded.floor = intMember(value, "floor", 1);
    loaded.map.generate(loaded.seed);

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
        player.money = intMember(playerValue, "money");
        player.deck = readCards(playerValue, "deck");
        player.relics = readRelics(playerValue, "relics");
        loaded.players.push_back(std::move(player));
    }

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

    output = std::move(loaded);
    return true;
}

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
    writer.Key("damageMultiplier"); writer.Int(enemy.damageMultiplier);
    writer.EndObject();
}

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
    enemy.damageMultiplier = std::max(1, intMember(value, "damageMultiplier", 1));
    return enemy;
}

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

std::string compact(const rapidjson::Value& value)
{
    rapidjson::StringBuffer buffer;
    Writer writer(buffer);
    value.Accept(writer);
    return std::string(buffer.GetString(), buffer.GetSize());
}

} // namespace

void NetworkBattleBridge::reset()
{
    *this = NetworkBattleBridge();
}

void NetworkBattleBridge::setNotice(const std::string& message)
{
    _notice = message;
}

int NetworkBattleBridge::slotOfPlayer(std::uint8_t playerId) const
{
    for (std::size_t i = 0; i < _characterSlots.size(); ++i)
    {
        if (_characterSlots[i].playerId == playerId) return static_cast<int>(i);
    }
    return -1;
}

std::uint8_t NetworkBattleBridge::playerOfSlot(int slot) const
{
    if (slot < 0 || slot >= static_cast<int>(_characterSlots.size())) return kInvalidPlayerId;
    return _characterSlots[static_cast<std::size_t>(slot)].playerId;
}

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

bool NetworkBattleBridge::localReady() const
{
    const auto* slot = localSlotState();
    return slot != nullptr && slot->ready;
}

std::string NetworkBattleBridge::localCharacterId() const
{
    const auto* slot = localSlotState();
    return slot != nullptr ? slot->characterId : "";
}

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
        }
        else if (i == 0)
        {
            slot.playerId = _localPlayerId;
        }
        _characterSlots.push_back(std::move(slot));
    }

    _localSlot = slotOfPlayer(_localPlayerId);
    if (_localSlot < 0) _localSlot = 0;
}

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
        writer.EndObject();
    }
    writer.EndArray();
    writer.EndObject();
    sendPayload(session, std::string(buffer.GetString(), buffer.GetSize()));
}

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

bool NetworkBattleBridge::takeRunStart(std::uint32_t& seed,
                                       std::vector<std::string>& characters)
{
    if (!_runStartPending) return false;
    seed = _runSeed;
    characters = _runCharacters;
    _runStartPending = false;
    return !characters.empty();
}

void NetworkBattleBridge::broadcastRunState(LanSession& session,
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
    sendPayload(session, std::string(buffer.GetString(), buffer.GetSize()));
}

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

bool NetworkBattleBridge::takeMapOutcome(MapNodeOutcome& outcome)
{
    if (!_mapOutcomePending) return false;
    outcome = _pendingMapOutcome;
    _mapOutcomePending = false;
    return true;
}

bool NetworkBattleBridge::takeRunStateRefresh()
{
    const bool value = _runStateDirty;
    _runStateDirty = false;
    return value;
}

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
    const std::vector<BattleEvent> events = battle.events();
    broadcastBattleState(session, run, battle, "END_TURN_RESULT", sequence, &events);
    return CommandResult::EXECUTED;
}

bool NetworkBattleBridge::takeBattleRefresh()
{
    const bool value = _battleDirty;
    _battleDirty = false;
    return value;
}

std::vector<BattleEvent> NetworkBattleBridge::takeVisualEvents()
{
    auto result = std::move(_visualEvents);
    _visualEvents.clear();
    return result;
}

bool NetworkBattleBridge::takeNotice(std::string& notice)
{
    if (_notice.empty()) return false;
    notice = _notice;
    _notice.clear();
    return true;
}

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
}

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
}

void NetworkBattleBridge::enterRewardScene(LanSession& session)
{
    (void)session;
    if (!active()) return;
    _stage = Stage::REWARD;
    _hostMapStateSent = false;
    _battleAnnounced = false;
    _battleReady = false;
    _waitingForResult = false;
}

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
}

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

void NetworkBattleBridge::pollBattle(LanSession& session, RunState& run, Battle& battle)
{
    if (_stage != Stage::BATTLE) return;
    battle.setLocalPlayer(static_cast<std::size_t>(std::max(0, _localSlot)));

    if (isHost() && !_battleAnnounced)
    {
        _battleAnnounced = true;
        _battleReady = true;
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
}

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
    if (action == "MAP_SELECT_NODE" || action == "RUN_STATE"
        || action == "REWARD_PICK_CARD")
    {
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
        || action == "ACTION_REJECTED")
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

    if (action == "REWARD_PICK_CARD")
    {
        const int slot = slotOfPlayer(message.senderPlayerId);
        if (slot < 0 || message.senderPlayerId >= kMaxPlayers) return;
        if (_rewardPicked[message.senderPlayerId])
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
            || action == "END_TURN_RESULT")
        {
            const auto snapshotIt = root.FindMember("snapshot");
            if (snapshotIt == root.MemberEnd()
                || !applyBattleSnapshot(snapshotIt->value, *battle, run))
            {
                setNotice("收到无法识别的战斗快照");
                return;
            }

            _visualEvents.clear();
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
        const int handIndex = intMember(root, "handIndex", -1);
        const int targetIndex = intMember(root, "targetIndex", -1);
        if (handIndex < 0 || !battle->playCard(
                static_cast<std::size_t>(handIndex), targetIndex))
        {
            rejectCommand(session, message.senderPlayerId, "PLAY_CARD", sequence, "CARD_CANNOT_BE_PLAYED");
            return;
        }
        const std::vector<BattleEvent> events = battle->events();
        _visualEvents = events;
        _battleDirty = true;
        broadcastBattleState(session, run, *battle, "PLAY_CARD_RESULT", sequence, &events);
    }
    else
    {
        battle->clearEvents();
        battle->endTurn();
        const std::vector<BattleEvent> events = battle->events();
        _visualEvents = events;
        _battleDirty = true;
        broadcastBattleState(session, run, *battle, "END_TURN_RESULT", sequence, &events);
    }
}

} // namespace network
