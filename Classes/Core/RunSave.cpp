#include "Core/RunSave.h"

#include "Card/CardDatabase.h"
#include "Character/CharacterDatabase.h"
#include "Core/RunState.h"
#include "Relic/RelicDatabase.h"
#include "json/document.h"
#include "json/error/en.h"
#include "json/prettywriter.h"
#include "json/stringbuffer.h"
#include "platform/CCFileUtils.h"

#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
#include "platform/win32/CCUtils-win32.h"
#include <windows.h>
#endif

#include <algorithm>
#include <cstdint>
#include <map>
#include <unordered_set>
#include <utility>

namespace RunSave {
namespace {

using cocos2d::FileUtils;
using rapidjson::Value;
using Writer = rapidjson::PrettyWriter<rapidjson::StringBuffer>;

void writeId(Writer& writer, const std::string& id)
{
    writer.String(id.data(), static_cast<rapidjson::SizeType>(id.size()));
}

void writePlayer(Writer& writer, const PlayerRunState& player)
{
    writer.StartObject();
    writer.Key("uid");         writer.Uint(player.uid);
    writer.Key("characterId"); writeId(writer, player.characterId);
    writer.Key("maxHp");       writer.Int(player.maxHp);
    writer.Key("hp");          writer.Int(player.hp);
    if (player.restPending) { writer.Key("restPending"); writer.Bool(true); }
    writer.Key("money");       writer.Int(player.money);

    writer.Key("deck");
    writer.StartArray();
    for (const auto& card : player.deck) {
        writer.StartObject();
        writer.Key("defId");    writeId(writer, card.defId);
        writer.Key("upgraded"); writer.Bool(card.upgraded);
        writer.Key("uid");      writer.Uint(card.uid);
        writer.EndObject();
    }
    writer.EndArray();

    writer.Key("relics");
    writer.StartArray();
    for (const auto& relic : player.relics) {
        writer.StartObject();
        writer.Key("defId");   writeId(writer, relic.defId);
        writer.Key("counter"); writer.Int(relic.counter);
        writer.Key("used");    writer.Bool(relic.used);
        writer.EndObject();
    }
    writer.EndArray();
    writer.EndObject();
}

bool fail(std::string* error, const std::string& reason)
{
    if (error) *error = reason;
    return false;
}

std::string resolvePath(const std::string& path)
{
    if (!path.empty()) return path;

    std::string dir = FileUtils::getInstance()->getWritablePath();
    if (dir.empty()) return {};
    if (dir.back() != '/' && dir.back() != '\\') dir += '/';
    return dir + "run_save.json";
}

bool replaceSaveFile(const std::string& temp, const std::string& target)
{
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
    // 引擎的 Win32 renameFile 会先删除旧档。改为同目录直接替换，移动失败时保留旧档。
    const auto from = cocos2d::StringUtf8ToWideChar(temp);
    const auto to = cocos2d::StringUtf8ToWideChar(target);
    return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    return FileUtils::getInstance()->renameFile(temp, target);
#endif
}

bool removeIfExists(const std::string& path)
{
    auto* files = FileUtils::getInstance();
    return !files->isFileExist(path) || files->removeFile(path);
}

// 缺少字段或上层不是对象时返回 JSON null，让类型检查安全地失败。
const Value& field(const Value& object, const char* key)
{
    static const Value missing;
    if (!object.IsObject()) return missing;
    const auto it = object.FindMember(key);
    return it == object.MemberEnd() ? missing : it->value;
}

bool readUint(const Value& value, std::uint32_t& out)
{
    if (!value.IsUint()) return false;
    out = value.GetUint();
    return true;
}

bool readInt(const Value& value, int& out)
{
    if (!value.IsInt()) return false;
    out = value.GetInt();
    return true;
}

bool readBool(const Value& value, bool& out)
{
    if (!value.IsBool()) return false;
    out = value.GetBool();
    return true;
}

bool readId(const Value& value, std::string& out)
{
    if (!value.IsString() || value.GetStringLength() == 0) return false;
    out.assign(value.GetString(), value.GetStringLength());
    return true;
}

bool readMap(const Value& map, int chapter, bool legacyLayout, RunState& parsed, std::string* error)
{
    int totalRows, totalCols, currentNodeId;
    bool hasMap, currentNodeResolved, bossDefeated;
    if (!readBool(field(map, "hasMap"), hasMap) ||
        !readInt(field(map, "totalRows"), totalRows) ||
        !readInt(field(map, "totalCols"), totalCols))
        return fail(error, "map 缺少有效的 hasMap、totalRows 或 totalCols");
    if (!readInt(field(map, "currentNodeId"), currentNodeId) ||
        !readBool(field(map, "currentNodeResolved"), currentNodeResolved) ||
        !readBool(field(map, "bossDefeated"), bossDefeated))
        return fail(error, "map 的当前位置或结算标志无效");

    const auto& visited = field(map, "visitedNodeIds");
    if (!visited.IsArray()) return fail(error, "map.visitedNodeIds 必须是数组");
    std::vector<int> visitedNodeIds;
    for (const auto& id : visited.GetArray()) {
        if (!id.IsInt()) return fail(error, "map.visitedNodeIds 中的房间编号必须是整数");
        visitedNodeIds.push_back(id.GetInt());
    }

    if (!hasMap) {
        if (chapter != 1 || currentNodeId != -1 || !currentNodeResolved || bossDefeated || !visitedNodeIds.empty())
            return fail(error, "没有地图时不能带有探索进度");
        return true;
    }

    // 旧地图允许自定义尺寸，固定三条路线。先限制尺寸，避免坏档触发巨量分配。
    bool multiplayer = false;
    if (map.HasMember("multiplayer") && !readBool(field(map, "multiplayer"), multiplayer))
        return fail(error, "Invalid map generation mode");
    if (legacyLayout) {
        if (chapter != 1 || totalRows < 4 || totalRows > 256 || totalCols < 3 || totalCols > 256)
            return fail(error, "旧版地图的章节或尺寸无效");
        parsed.map.generate(parsed.seed, MapConfig{totalRows, totalCols, 3, 1, multiplayer});
    } else if (!parsed.map.generateChapter(parsed.seed, chapter, multiplayer))
        return fail(error, "无效的地图章节");
    const auto& graph = parsed.map.graph();
    if (graph.totalRows != totalRows || graph.totalCols != totalCols)
        return fail(error, "map 的行列数与重建后的地图不一致");
    if (!parsed.map.restoreProgress(currentNodeId, currentNodeResolved, bossDefeated, visitedNodeIds))
        return fail(error, "map 的访问路径、当前位置或通关标志不合法");
    if (parsed.floor != parsed.map.currentFloor())
        return fail(error, "floor 与本章地图进度不一致");
    return true;
}

bool readPlayers(const Value& players, RunState& parsed, std::string* error)
{
    if (!players.IsArray()) return fail(error, "players 必须是数组");
    const auto& characters = CharacterDatabase::instance();
    const auto& cards = CardDatabase::instance();
    std::unordered_set<std::uint32_t> playerUids;
    std::unordered_set<RelicId> teamRelics;

    for (const auto& item : players.GetArray()) {
        PlayerRunState player;
        const std::string path = "players[" + std::to_string(parsed.players.size()) + "]";
        if (!readUint(field(item, "uid"), player.uid) || player.uid == 0 || !playerUids.insert(player.uid).second)
            return fail(error, path + ".uid 必须是非零且唯一的无符号整数");
        if (!readId(field(item, "characterId"), player.characterId) ||
            (characters.isLoaded() && !characters.find(player.characterId)))
            return fail(error, path + ".characterId 为空或角色不存在");
        if (!readInt(field(item, "maxHp"), player.maxHp) || player.maxHp < 1 ||
            !readInt(field(item, "hp"), player.hp) || player.hp < 0 || player.hp > player.maxHp)
            return fail(error, path + " 的 hp 或 maxHp 无效");
        if (item.HasMember("restPending") && !readBool(item["restPending"], player.restPending))
            return fail(error, path + " 的休息状态无效");
        if (!readInt(field(item, "money"), player.money) || player.money < 0)
            return fail(error, path + ".money 必须是非负整数");

        const auto& deck = field(item, "deck");
        if (!deck.IsArray()) return fail(error, path + ".deck 必须是数组");
        for (const auto& entry : deck.GetArray()) {
            CardInstance card;
            if (!readId(field(entry, "defId"), card.defId) || (cards.isLoaded() && !cards.find(card.defId)))
                return fail(error, path + ".deck 中的 defId 为空或卡牌不存在");
            if (!readBool(field(entry, "upgraded"), card.upgraded) || !readUint(field(entry, "uid"), card.uid))
                return fail(error, path + ".deck 中的 upgraded 或 uid 无效");
            card.constModifier = 0; // 本回合的临时减费不跨存档保留。
            player.deck.push_back(std::move(card));
        }

        const auto& relics = field(item, "relics");
        if (!relics.IsArray()) return fail(error, path + ".relics 必须是数组");
        std::unordered_set<RelicId> owned;
        for (const auto& entry : relics.GetArray()) {
            RelicInstance relic;
            if (!readId(field(entry, "defId"), relic.defId) || !owned.insert(relic.defId).second)
                return fail(error, path + ".relics 中的 defId 为空或重复");
            if (!readInt(field(entry, "counter"), relic.counter) || relic.counter < 0 ||
                !readBool(field(entry, "used"), relic.used))
                return fail(error, path + ".relics 中的 counter 或 used 无效");
            const auto* def = findRelicDef(relic.defId);
            if (def && def->rarity != RelicRarity::STARTER && !teamRelics.insert(relic.defId).second)
                return fail(error, path + " 与队友重复持有非初始遗物 " + relic.defId);
            player.relics.push_back(std::move(relic));
        }
        parsed.players.push_back(std::move(player));
    }
    return true;
}

} // namespace

std::string serialize(const RunState& run)
{
    rapidjson::StringBuffer buffer;
    Writer writer(buffer);
    writer.StartObject();
    writer.Key("version"); writer.Int(kFormatVersion);
    writer.Key("seed");    writer.Uint(run.seed);
    writer.Key("chapter"); writer.Int(run.currentChapter());
    writer.Key("floor");   writer.Int(run.floor);

    const auto& graph = run.map.graph();
    const auto& progress = run.map.progress();
    const MapConfig firstChapter;
    if (run.currentChapter() == 1 && !run.map.empty() &&
        (graph.totalRows != firstChapter.totalRows || graph.totalCols != firstChapter.totalCols)) {
        writer.Key("legacyLayout"); writer.Bool(true);
    }
    writer.Key("map");
    writer.StartObject();
    writer.Key("multiplayer"); writer.Bool(graph.multiplayer);
    writer.Key("hasMap");              writer.Bool(!run.map.empty());
    writer.Key("totalRows");           writer.Int(graph.totalRows);
    writer.Key("totalCols");           writer.Int(graph.totalCols);
    writer.Key("currentNodeId");       writer.Int(progress.currentNodeId);
    writer.Key("currentNodeResolved"); writer.Bool(progress.currentNodeResolved);
    writer.Key("bossDefeated");        writer.Bool(progress.bossDefeated);
    writer.Key("visitedNodeIds");
    writer.StartArray();
    for (int id : progress.visitedNodeIds) writer.Int(id);
    writer.EndArray();
    writer.EndObject();

    // cardBonus 是无序表，按卡牌 uid 排序让相同存档的文本一致。
    const std::map<std::uint32_t, int> sortedBonus(run.cardBonus.begin(), run.cardBonus.end());
    writer.Key("cardBonus");
    writer.StartArray();
    for (const auto& bonus : sortedBonus) {
        writer.StartObject();
        writer.Key("uid");   writer.Uint(bonus.first);
        writer.Key("bonus"); writer.Int(bonus.second);
        writer.EndObject();
    }
    writer.EndArray();

    writer.Key("players");
    writer.StartArray();
    for (const auto& player : run.players) writePlayer(writer, player);
    writer.EndArray();
    writer.EndObject();
    return std::string(buffer.GetString(), buffer.GetSize());
}

static bool deserializeChecked(const std::string& jsonText, RunState& outRun,
                               std::string* outError, SaveValidator validate)
{
    if (jsonText.find('\0') != std::string::npos) return fail(outError, "JSON 含有非法的空字符");
    rapidjson::Document doc;
    doc.Parse<rapidjson::kParseValidateEncodingFlag | rapidjson::kParseIterativeFlag>(jsonText.c_str());
    if (doc.HasParseError())
        return fail(outError, "JSON 解析失败，偏移 " + std::to_string(doc.GetErrorOffset()) +
                    "：" + rapidjson::GetParseError_En(doc.GetParseError()));

    RunState parsed;
    int version;
    if (!doc.IsObject()) return fail(outError, "存档根节点必须是对象");
    if (!readInt(field(doc, "version"), version) || (version != 1 && version != kFormatVersion))
        return fail(outError, "存档 version 缺失或不受支持");
    int chapter = 1;
    if (version == 1 && doc.HasMember("chapter")) return fail(outError, "旧档不能指定章节");
    if (version == kFormatVersion && (!readInt(field(doc, "chapter"), chapter) ||
        chapter < 1 || chapter > kChapterCount)) return fail(outError, "chapter 缺失或越界");
    if (!readUint(field(doc, "seed"), parsed.seed)) return fail(outError, "seed 必须是 32 位无符号整数");
    if (!readInt(field(doc, "floor"), parsed.floor) || parsed.floor < 0)
        return fail(outError, "floor 必须是非负整数");

    const auto& bonuses = field(doc, "cardBonus");
    if (!bonuses.IsArray()) return fail(outError, "cardBonus 必须是数组");
    for (const auto& entry : bonuses.GetArray()) {
        std::uint32_t uid;
        int bonus;
        if (!readUint(field(entry, "uid"), uid) || !readInt(field(entry, "bonus"), bonus))
            return fail(outError, "cardBonus 中的 uid 或 bonus 无效");
        parsed.cardBonus[uid] = bonus;
    }
    if (!readPlayers(field(doc, "players"), parsed, outError)) return false;
    bool legacyLayout = version == 1;
    if (doc.HasMember("legacyLayout") && (version == 1 ||
        !readBool(field(doc, "legacyLayout"), legacyLayout) || !legacyLayout || chapter != 1))
        return fail(outError, "旧版地图标记无效");
    if (!readMap(field(doc, "map"), chapter, legacyLayout, parsed, outError)) return false;
    const auto* current = parsed.map.currentNode();
    const bool atCamp = current && current->type == MapNodeType::REST && !parsed.map.progress().currentNodeResolved;
    const bool pending = std::any_of(parsed.players.begin(), parsed.players.end(),
        [](const PlayerRunState& player) { return player.restPending; });
    if (atCamp != pending) return fail(outError, "休息处选择状态与地图不符");
    if (validate && !validate(parsed, outError)) return false;

    // 检查全部通过后，才更新全局发牌编号和调用方的整局数据。
    std::uint32_t maxCardUid = 0;
    for (const auto& player : parsed.players) {
        for (const auto& card : player.deck) maxCardUid = std::max(maxCardUid, card.uid);
    }
    for (const auto& bonus : parsed.cardBonus) maxCardUid = std::max(maxCardUid, bonus.first);
    CardDatabase::instance().syncNextUidAbove(maxCardUid);
    outRun = std::move(parsed);
    if (outError) outError->clear();
    return true;
}

bool deserialize(const std::string& jsonText, RunState& outRun, std::string* outError)
{
    return deserializeChecked(jsonText, outRun, outError, nullptr);
}

std::string defaultSavePath()
{
    return resolvePath("");
}

bool hasSaveFile(const std::string& path)
{
    const std::string target = resolvePath(path);
    return !target.empty() && FileUtils::getInstance()->isFileExist(target);
}

bool saveToFile(const RunState& run, const std::string& path, std::string* outError)
{
    const std::string target = resolvePath(path);
    if (target.empty()) return fail(outError, "无法确定存档路径");

    auto* files = FileUtils::getInstance();
    const auto separator = target.find_last_of("/\\");
    if (separator != std::string::npos) {
        const std::string dir = target.substr(0, separator + 1);
        if (!files->isDirectoryExist(dir) && !files->createDirectory(dir))
            return fail(outError, "无法创建存档目录");
    }

    const std::string json = serialize(run);
    const std::string temp = target + ".tmp";
    // 此版本的 FileUtils 未检查 fwrite 的返回值，替换旧档前先读回核对。
    if (!files->writeStringToFile(json, temp) || files->getStringFromFile(temp) != json) {
        removeIfExists(temp);
        return fail(outError, "临时存档写入失败或内容不完整");
    }
    if (!replaceSaveFile(temp, target)) {
        removeIfExists(temp);
        return fail(outError, "无法替换正式存档");
    }

    if (outError) outError->clear();
    return true;
}

bool loadFromFile(RunState& outRun, const std::string& path, std::string* outError, SaveValidator validate)
{
    const std::string target = resolvePath(path);
    if (target.empty()) return fail(outError, "无法确定存档路径");

    auto* files = FileUtils::getInstance();
    if (!files->isFileExist(target)) return fail(outError, "存档文件不存在");

    const std::string text = files->getStringFromFile(target);
    if (text.empty()) return fail(outError, "存档文件为空或读取失败");
    return deserializeChecked(text, outRun, outError, validate);
}

bool deleteSaveFile(const std::string& path)
{
    const std::string target = resolvePath(path);
    if (target.empty()) return false;

    removeIfExists(target + ".tmp");
    return removeIfExists(target);
}

} // namespace RunSave
