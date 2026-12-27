#include "Battle/Battle.h"
#include "Card/CardDatabase.h"
#include "Character/CharacterDatabase.h"
#include "Core/GameManager.h"
#include "Core/RunSave.h"
#include "Core/RunState.h"
#include "Relic/RelicDatabase.h"
#include "json/document.h"
#include "json/stringbuffer.h"
#include "json/writer.h"
#include "platform/CCFileUtils.h"

#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
#include "platform/win32/CCUtils-win32.h"
#include <windows.h>
#endif

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace {

constexpr std::uint32_t kSeed = 3000000123u;
constexpr std::uint32_t kDeckUid = 3000000200u;
constexpr std::uint32_t kBonusUid = 3000000300u;

void expect(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void advanceToTreasure(RunState& run);

RunState makeRun()
{
    RunState run;
    run.resetPlayersWithHp({"ironclad", "silent"}, {80, 70}, kSeed);
    auto& first = run.players[0];
    auto& second = run.players[1];
    second.uid = 3000000150u;
    first.hp = 31;
    first.money = 17;
    second.hp = 23;
    second.money = 41;
    first.deck.push_back({"strike", true, 0, kDeckUid});
    second.deck.push_back({"defend", false, 0, 42u});
    run.cardBonus[kBonusUid] = 6; // 已离开牌组的卡也占用编号。
    run.cardBonus[42u] = 3;
    expect(run.grantRelicRewards({{first.uid, "ember_amulet"}, {second.uid, "shadow_watch"}})
           == RelicRewardResult::GRANTED, "Could not grant starter relics");
    first.relics.front().counter = 3;
    first.relics.front().used = true;

    advanceToTreasure(run);
    return run;
}

// 逐层走到固定宝箱行，保留后续可选路线供还原后比较。
void advanceToTreasure(RunState& run)
{
    bool settledBattle = false;
    const int treasureRow = run.map.graph().totalRows / 2 - 1;
    for (int row = 0; row <= treasureRow; ++row) {
        const auto next = run.map.availableNextNodeIds();
        expect(!next.empty(), "Missing route to treasure");
        const auto entered = run.enterMapNode(next.front());
        expect(entered.accepted, "Could not enter room");
        if (entered.nextState == GameState::BATTLE) {
            expect(run.completeCurrentMapNode().accepted, "Could not settle battle");
            settledBattle = true;
        }
        if (entered.nodeType == MapNodeType::REST) {
            for (std::size_t i = 0; i < run.players.size(); ++i)
                if (run.players[i].restPending)
                    expect(run.map.chooseRest(run, i, entered.nodeId, 0), "Could not finish camp");
        }
        if (row == treasureRow) {
            expect(entered.nodeType == MapNodeType::TREASURE && entered.grantedRelics.size() == run.playerCount(),
                   "Treasure should grant each player a relic");
        }
    }
    expect(settledBattle && !run.map.availableNextNodeIds().empty(), "Incomplete route fixture");
}

void expectSameMap(const DungeonMap& expected, const DungeonMap& actual)
{
    const auto& a = expected.graph();
    const auto& b = actual.graph();
    expect(a.chapter == b.chapter && a.seed == b.seed && a.totalRows == b.totalRows && a.totalCols == b.totalCols &&
           a.bossNodeId == b.bossNodeId && a.nodes.size() == b.nodes.size(), "Map dimensions or seed changed");
    for (std::size_t i = 0; i < a.nodes.size(); ++i) {
        const auto& x = a.nodes[i];
        const auto& y = b.nodes[i];
        expect(x.id == y.id && x.row == y.row && x.col == y.col && x.type == y.type &&
               x.encounterSeed == y.encounterSeed && x.nextIds == y.nextIds, "Map node or edge changed");
    }
    const auto& p = expected.progress();
    const auto& q = actual.progress();
    expect(p.currentNodeId == q.currentNodeId && p.currentNodeResolved == q.currentNodeResolved &&
           p.bossDefeated == q.bossDefeated && p.visitedNodeIds == q.visitedNodeIds, "Map progress changed");
    expect(expected.availableNextNodeIds() == actual.availableNextNodeIds(), "Next rooms changed");
}

void expectSameRun(const RunState& expected, const RunState& actual)
{
    expect(expected.seed == actual.seed && expected.floor == actual.floor &&
           expected.cardBonus == actual.cardBonus, "Run fields changed");
    expectSameMap(expected.map, actual.map);
    expect(expected.players.size() == actual.players.size(), "Player count changed");
    for (std::size_t i = 0; i < expected.players.size(); ++i) {
        const auto& a = expected.players[i];
        const auto& b = actual.players[i];
        expect(a.uid == b.uid && a.characterId == b.characterId && a.hp == b.hp &&
               a.maxHp == b.maxHp && a.money == b.money, "Player fields changed");
        expect(a.deck.size() == b.deck.size(), "Deck size changed");
        for (std::size_t j = 0; j < a.deck.size(); ++j) {
            const auto& x = a.deck[j];
            const auto& y = b.deck[j];
            expect(x.defId == y.defId && x.uid == y.uid && x.upgraded == y.upgraded &&
                   x.constModifier == y.constModifier, "Card fields changed");
        }
        expect(a.relics.size() == b.relics.size(), "Relic count changed");
        for (std::size_t j = 0; j < a.relics.size(); ++j) {
            const auto& x = a.relics[j];
            const auto& y = b.relics[j];
            expect(x.defId == y.defId && x.counter == y.counter && x.used == y.used, "Relic fields changed");
        }
    }
}

void testMemory(const RunState& run)
{
    const std::string json = RunSave::serialize(run);
    rapidjson::Document legacy;
    legacy.Parse(json.c_str());
    expect(legacy["version"].GetInt() == 2 && legacy.HasMember("chapter"), "Missing V2 chapter");
    legacy["version"].SetInt(1);
    legacy.RemoveMember("chapter");
    rapidjson::StringBuffer buffer;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
    legacy.Accept(writer);
    RunState migrated;
    expect(RunSave::deserialize(buffer.GetString(), migrated), "Cannot migrate V1 checkpoint");
    expectSameRun(run, migrated);

    // V1 也可以使用非默认行列数，迁移后再写 V2 仍须保留同一路线。
    RunState custom;
    custom.reset("ironclad", 80, kSeed);
    custom.map.generate(kSeed, MapConfig{7, 6, 3});
    advanceToTreasure(custom);
    legacy.Parse(RunSave::serialize(custom).c_str());
    legacy["version"].SetInt(1);
    legacy.RemoveMember("chapter");
    legacy.RemoveMember("legacyLayout");
    buffer.Clear();
    writer.Reset(buffer);
    legacy.Accept(writer);
    expect(RunSave::deserialize(buffer.GetString(), migrated), "Lost V1 custom map");
    expectSameRun(custom, migrated);
    expect(RunSave::deserialize(RunSave::serialize(migrated), migrated), "Lost migrated layout");
    expectSameRun(custom, migrated);
    expect(json == RunSave::serialize(run), "Serialization must be deterministic");
    RunState restored;
    std::string error = "old error";
    expect(RunSave::deserialize(json, restored, &error) && error.empty(), "Valid save rejected");
    expectSameRun(run, restored);
    expect(RunSave::serialize(restored) == json, "Round trip changed the JSON");
    auto& cards = CardDatabase::instance();
    expect(cards.makeInstance("strike").uid > kBonusUid, "UID must exceed the largest bonus key");

    // 第二次把最大编号放在牌组里，单独验证发号器也扫描牌组。
    RunState newer = run;
    auto& card = newer.players[1].deck.front();
    card.uid = kBonusUid + 100;
    card.constModifier = 2;
    expect(RunSave::deserialize(RunSave::serialize(newer), restored), "Second save rejected");
    expect(cards.makeInstance("strike").uid > card.uid, "UID must exceed the largest deck UID");
    expect(restored.players[1].deck.front().constModifier == 0, "Turn discounts must expire");
}

void testRelicProgress()
{
    RunState run;
    run.reset("ironclad", 80, kSeed);
    const auto uid = run.local().uid;
    expect(run.grantRelicRewards({{uid, "pulse_gear"}, {uid, "blood_pendant"}}) == RelicRewardResult::GRANTED,
           "Cannot grant V2 relics");
    run.local().relics[0].counter = 2;
    run.local().relics[1].used = true;

    RunState restored;
    expect(RunSave::deserialize(RunSave::serialize(run), restored), "Cannot restore V2 relics");
    expectSameRun(run, restored);

    // 跨战斗保留进度，但新战斗开始时应恢复每场一次的使用次数。
    Battle next(restored, restored.seed);
    next.addPlayersFromRun();
    next.start();
    expect(next.getEnergy() == 4 && restored.local().relics[0].counter == 0 &&
           !restored.local().relics[1].used, "Relic progress lost or incorrectly reused after loading");
}

void testBadSaves(const RunState& run)
{
    RunState original;
    original.reset("silent", 70, 17);
    original.players[0].money = 88;
    original.players[0].deck.push_back({"strike", false, 2, 9u});
    RunState out = original;
    auto reject = [&](const std::string& text, const char* message) {
        std::string error;
        expect(!RunSave::deserialize(text, out, &error) && !error.empty(), message);
        expectSameRun(original, out);
    };
    reject("{", "Invalid JSON accepted");

    // 每次都从同一份有效 JSON 开始，只篡改一个字段。
    const auto json = RunSave::serialize(run);
    auto tamper = [&](const char* message, void (*change)(rapidjson::Document&)) {
        rapidjson::Document doc;
        doc.Parse(json.c_str());
        expect(!doc.HasParseError(), "Cannot parse test fixture");
        change(doc);
        rapidjson::StringBuffer buffer;
        rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
        doc.Accept(writer);
        reject(buffer.GetString(), message);
    };
    tamper("Wrong version accepted", [](rapidjson::Document& doc) {
        doc["version"].SetInt(RunSave::kFormatVersion + 1);
    });
    tamper("Missing chapter accepted", [](rapidjson::Document& doc) { doc.RemoveMember("chapter"); });
    tamper("Unknown chapter accepted", [](rapidjson::Document& doc) { doc["chapter"].SetInt(4); });
    tamper("Mismatched chapter accepted", [](rapidjson::Document& doc) { doc["chapter"].SetInt(2); });
    tamper("Wrong chapter floor accepted", [](rapidjson::Document& doc) { doc["floor"].SetInt(99); });
    tamper("Excess HP accepted", [](rapidjson::Document& doc) {
        auto& player = doc["players"][0];
        player["hp"].SetInt(player["maxHp"].GetInt() + 1);
    });
    tamper("Negative money accepted", [](rapidjson::Document& doc) {
        doc["players"][1]["money"].SetInt(-1);
    });
    tamper("Duplicate team relic accepted", [](rapidjson::Document& doc) {
        const auto& relics = doc["players"][0]["relics"];
        const auto& reward = relics[relics.Size() - 1]["defId"];
        doc["players"][1]["relics"][0]["defId"].CopyFrom(reward, doc.GetAllocator());
    });
    tamper("Skipped map row accepted", [](rapidjson::Document& doc) {
        auto& visited = doc["map"]["visitedNodeIds"];
        visited.Erase(visited.Begin() + 1);
    });
}

void testFiles(const RunState& run, const std::string& path)
{
    auto* files = cocos2d::FileUtils::getInstance();
    const auto temp = path + ".tmp";
    RunState out = run;
    std::string error;
    expect(!RunSave::hasSaveFile(path), "Test must start without a save");
    expect(!RunSave::loadFromFile(out, path, &error) && error == "存档文件不存在", "Missing file not reported");
    expectSameRun(run, out);

    expect(RunSave::saveToFile(run, path, &error) && error.empty(), "First save failed");
    expect(RunSave::hasSaveFile(path) && !files->isFileExist(temp), "First save not finalized");
    expect(files->getStringFromFile(path) == RunSave::serialize(run), "Wrong JSON on disk");

    RunState latest = run;
    latest.players[1].money += 123;
    // 占用临时文件名，模拟写入失败。原文件必须仍可读取。
    expect(files->createDirectory(temp), "Could not block the temp path");
    expect(!RunSave::saveToFile(latest, path, &error) && !error.empty(), "Blocked save should fail");
    expect(files->removeDirectory(temp), "Could not unblock the temp path");
    expect(RunSave::loadFromFile(out, path, &error) && error.empty(), "Old save lost after failed write");
    expectSameRun(run, out);

#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
    // 允许写入和回读，但禁止移动临时文件，复现“先删旧档再重命名”导致的丢档。
    const auto tempName = cocos2d::StringUtf8ToWideChar(temp);
    HANDLE lock = CreateFileW(tempName.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    expect(lock != INVALID_HANDLE_VALUE, "Cannot lock temporary file");
    const bool saved = RunSave::saveToFile(latest, path, &error);
    CloseHandle(lock);
    expect(!saved, "Replaced a locked temporary file");
    expect(error == "无法替换正式存档", "Expected failure during replacement");
    expect(files->getStringFromFile(path) == RunSave::serialize(run), "Failed replace destroyed old save");
    expect(RunSave::loadFromFile(out, path, &error), "Old save unreadable after failed replacement");
    expectSameRun(run, out);
#endif

    expect(RunSave::saveToFile(latest, path, &error) && error.empty(), "Overwrite failed");
    expect(!files->isFileExist(temp), "Overwrite left a temp file");
    expect(RunSave::loadFromFile(out, path, &error) && error.empty(), "Cannot reload latest save");
    expectSameRun(latest, out);

    expect(files->writeStringToFile("{broken", path), "Cannot write corrupt fixture");
    expect(!RunSave::loadFromFile(out, path, &error) && !error.empty(), "Corrupt save accepted");
    expectSameRun(latest, out);

    expect(files->writeStringToFile("partial", temp), "Cannot write stale temp file");
    expect(RunSave::deleteSaveFile(path) && !RunSave::hasSaveFile(path) && !files->isFileExist(temp),
           "Delete must remove both files");
    expect(RunSave::deleteSaveFile(path), "Deleting twice should succeed");
    expect(files->writeStringToFile("orphan", temp), "Cannot write orphan temp file");
    expect(RunSave::deleteSaveFile(path) && !files->isFileExist(temp), "Orphan temp file left behind");

    // 正式路径被目录占用，临时文件可写，但重命名必须失败并清理临时文件。
    expect(files->createDirectory(path), "Could not block the final path");
    error.clear();
    expect(!RunSave::saveToFile(run, path, &error) && !error.empty(), "Rename failure not reported");
    expect(files->isDirectoryExist(path) && !files->isFileExist(temp), "Failed rename left a temp file");
    expect(files->removeDirectory(path), "Could not unblock the final path");
}

std::string uniqueTestDirectory()
{
    auto* files = cocos2d::FileUtils::getInstance();
    std::string root = files->getWritablePath();
    expect(!root.empty() && files->isAbsolutePath(root), "Missing writable directory");
    if (root.back() != '/' && root.back() != '\\') root += '/';
    expect(RunSave::defaultSavePath() == root + "run_save.json", "Unexpected default path");

    // 仅检查默认路径的字符串。所有读写都在本次测试独占的目录中进行。
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto dir = root + "RunSaveTest_" + std::to_string(stamp);
    expect(!files->isDirectoryExist(dir) && !files->isFileExist(dir), "Test path already in use");
    return dir;
}

void testDisk(const RunState& run)
{
    auto* files = cocos2d::FileUtils::getInstance();
    const auto dir = uniqueTestDirectory();
    try {
        testFiles(run, dir + "/双人存档.json");
    } catch (...) {
        if (files->isDirectoryExist(dir)) files->removeDirectory(dir);
        throw;
    }
    expect(files->removeDirectory(dir) && !files->isDirectoryExist(dir), "Test directory left behind");
}

// 模拟从菜单反复续玩失败，保存原始文件内容供玩家修复后重试。
void testContinueFailureProtection(const std::string& path, const std::string& original)
{
    auto& game = GameManager::getInstance();
    auto* files = cocos2d::FileUtils::getInstance();
    const RunState before = game.getRunState();
    const auto session = game.lanSession().state();
    auto reject = [&](const std::string& text, const char* message) {
        expect(files->writeStringToFile(text, path), "Cannot write unreadable save");
        for (int attempt = 0; attempt < 2; ++attempt) {
            std::string error;
            expect(!game.continueSavedRun(path, &error) && !error.empty(), message);
            expect(game.hasSavedRun(path) && files->getStringFromFile(path) == text,
                   "Failed continue removed or changed the save");
            expect(game.getState() == GameState::MENU && game.lanSession().state() == session,
                   "Failed continue changed the menu or LAN session");
            expectSameRun(before, game.getRunState());
        }
    };

    reject("{broken", "Corrupt JSON accepted on continue");
    rapidjson::Document doc;
    doc.Parse(original.c_str());
    expect(!doc.HasParseError(), "Cannot parse the original checkpoint");
    doc["version"].SetInt(RunSave::kFormatVersion + 1);
    rapidjson::StringBuffer buffer;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
    doc.Accept(writer);
    reject(buffer.GetString(), "Unsupported save version accepted on continue");

    // 在同一路径恢复有效内容，后续正常续玩断言验证重试成功。
    expect(files->writeStringToFile(original, path), "Cannot restore the valid checkpoint");
}

void testContinueCardUid(const std::string& path, const RunState& checkpoint)
{
    auto& game = GameManager::getInstance();
    auto& cards = CardDatabase::instance();
    const auto before = cards.makeInstance("strike").uid;
    RunState newer = checkpoint;
    newer.cardBonus[before + 1000] = 4;
    newer.local().hp = 0;
    // 不先用普通 loadFromFile 预读，因为预读本身会同步全局发牌编号。
    expect(RunSave::saveToFile(newer, path), "Cannot write high UID save");
    std::string error;
    expect(!game.continueSavedRun(path, &error) && !error.empty(), "Dead player resumed");
    expectSameRun(checkpoint, game.getRunState());
    expect(cards.makeInstance("strike").uid == before + 1, "Rejected resume advanced card UID");

    newer.local().hp = checkpoint.local().hp;
    expect(RunSave::saveToFile(newer, path) && game.continueSavedRun(path, &error) && error.empty(),
           "Valid high UID save rejected");
    expect(cards.makeInstance("strike").uid > before + 1000, "Successful resume did not sync card UID");
}

void testRunEndProtection(const std::string& path, const RunState& bossVictory)
{
    auto& game = GameManager::getInstance();
    auto& run = game.getRunState();
    auto* files = cocos2d::FileUtils::getInstance();
    const auto original = files->getStringFromFile(path);
    expect(!original.empty(), "Missing solo checkpoint");
    game.returnToMenu();
    expect(!game.clearSavedRunOnRunEnd(path), "Empty session deleted checkpoint");

    expect(game.startRunWithCharacterIds(kSeed, {"ironclad", "silent"}), "Cannot start team run");
    for (auto& player : run.players) player.hp = 0;
    expect(!game.clearSavedRunOnRunEnd(path), "Team defeat deleted solo checkpoint");

    // 模拟断线后仅余一人，人数和网络状态都不再足以判断开局模式。
    game.lanSession().disconnect();
    run.players.resize(1);
    expect(!game.clearSavedRunOnRunEnd(path), "Disconnected defeat deleted solo checkpoint");
    run.local().hp = 1;
    expect(!game.canSaveCurrentRun() && !game.saveCurrentRun(path), "Disconnected run overwrote solo save");
    run.map = bossVictory.map;
    expect(!game.clearSavedRunOnRunEnd(path), "Disconnected victory deleted solo checkpoint");
    expect(files->getStringFromFile(path) == original, "Team run changed solo save");

    expect(game.continueSavedRun(path) && game.canSaveCurrentRun(), "Cannot resume solo after team run");
    expect(!game.clearSavedRunOnRunEnd(path) && game.hasSavedRun(path), "Live solo run deleted save");
    run.local().hp = 0;
    expect(game.clearSavedRunOnRunEnd(path) && !game.hasSavedRun(path), "Solo defeat left save");
    game.startNewRunMulti(kSeed, {"ironclad", "silent"});
    run.players.resize(1);
    expect(!game.canSaveCurrentRun(), "Legacy team start lost its origin");
    game.startNewRun(kSeed, "ironclad");
    expect(game.saveCurrentRun(path), "Fresh solo run still treated as team run");
    run = bossVictory;
    expect(game.clearSavedRunOnRunEnd(path) && !game.hasSavedRun(path), "Solo victory left save");
}

void testGameManagerSaveRestore()
{
    auto& game = GameManager::getInstance();
    auto* files = cocos2d::FileUtils::getInstance();
    const auto dir = uniqueTestDirectory();
    const auto path = dir + "/单机存档.json";
    const auto invalidPath = dir + "/不可续玩.json";
    std::string error;

    try {
        expect(game.startRunWithCharacterIds(kSeed, {"ironclad"}), "Cannot start single player run");
        auto& run = game.getRunState();
        advanceToTreasure(run);
        expect(!run.local().deck.empty(), "Missing starting deck");
        run.cardBonus[run.local().deck.front().uid] = 2;
        const RunState checkpoint = run;
        const auto session = game.lanSession().state();
        expect(!game.continueSavedRun(path, &error) && error == "存档文件不存在", "Missing save accepted");
        expectSameRun(checkpoint, run);
        expect(game.getState() == GameState::MAP && game.lanSession().state() == session,
               "Missing save changed the session");
        expect(game.saveCurrentRun(path, &error) && error.empty(), "Cannot save checkpoint");
        const auto original = files->getStringFromFile(path);
        expect(original == RunSave::serialize(checkpoint), "Wrong checkpoint on disk");

        game.returnToMenu();
        expect(run.players.empty() && run.map.empty() && game.getState() == GameState::MENU,
               "Returning to menu did not clear the run");
        expect(game.hasSavedRun(path), "Returning to menu lost the save");
        testContinueFailureProtection(path, original);
        game.getRng().reseed(17); // 刻意换种子，避免未重设随机源也能通过测试。
        error = "old error";
        expect(game.continueSavedRun(path, &error) && error.empty(), "Cannot resume checkpoint");
        expectSameRun(checkpoint, run);
        expect(game.getState() == GameState::MAP, "Resume did not return to map");
        Rng expected(kSeed);
        for (int i = 0; i < 8; ++i) {
            expect(game.getRng().nextUInt() == expected.nextUInt(), "Wrong RNG sequence after resume");
        }

        // 回到菜单后联机会话已关闭，仍允许正常保存。
        expect(game.lanSession().state() == network::SessionState::CLOSED && game.saveCurrentRun(path),
               "Closed LAN session blocked a valid save");

        // 每种状态都测试两个方向：禁止覆盖旧档，也禁止从另一个文件载入。
        auto reject = [&](const RunState& invalid, const char* message) {
            run = invalid;
            error.clear();
            expect(!game.saveCurrentRun(path, &error) && !error.empty(), message);
            expect(files->getStringFromFile(path) == original, "Rejected save changed the checkpoint");

            expect(RunSave::saveToFile(invalid, invalidPath, &error), "Cannot write invalid checkpoint");
            RunState decoded;
            expect(RunSave::loadFromFile(decoded, invalidPath, &error), "Fixture must be valid JSON");
            expectSameRun(invalid, decoded);

            run = checkpoint;
            game.setState(GameState::BATTLE);
            expect(!game.continueSavedRun(invalidPath, &error) && !error.empty(), message);
            expectSameRun(checkpoint, run);
            expect(game.getState() == GameState::BATTLE, "Rejected resume changed game state");
            expect(game.getRng().nextUInt() == expected.nextUInt(), "Rejected resume reset RNG");
            game.setState(GameState::MAP);
        };
        reject(makeRun(), "Multiplayer checkpoint accepted");
        reject(RunState{}, "Empty run accepted");
        RunState invalid = checkpoint;
        invalid.map.reset();
        reject(invalid, "Missing map accepted");
        invalid = checkpoint;
        invalid.local().hp = 0;
        reject(invalid, "Dead player accepted");

        // 从第一场战斗走到 Boss，使用实际节点结算产生两种不可续玩的状态。
        RunState route;
        route.reset("ironclad", 80, kSeed);
        for (int row = 0; row < route.map.graph().totalRows; ++row) {
            const auto next = route.map.availableNextNodeIds();
            expect(!next.empty(), "Missing route to boss");
            const auto entered = route.enterMapNode(next.front());
            expect(entered.accepted, "Could not enter room on boss route");
            if (entered.nodeType == MapNodeType::REST) {
                expect(route.map.chooseRest(route, 0, entered.nodeId, 0), "Could not finish camp on boss route");
            }
            if (row == 0) {
                expect(entered.nextState == GameState::BATTLE && !route.map.progress().currentNodeResolved,
                       "Expected an unresolved first battle");
                reject(route, "Unresolved battle accepted");
            }
            if (entered.nextState == GameState::BATTLE) {
                expect(route.completeCurrentMapNode().accepted, "Could not finish battle on boss route");
            }
        }
        expect(route.map.progress().bossDefeated, "Boss was not defeated");
        reject(route, "Chapter reward screen accepted as checkpoint");
        for (int chapter = 2; chapter <= 3; ++chapter) {
            run = route;
            expect(!game.clearSavedRunOnRunEnd(path) && game.hasSavedRun(path), "Intermediate boss deleted save");
            expect(run.advanceChapter() && game.saveCurrentRun(path), "Cannot save next chapter");
            const RunState start = run;
            game.returnToMenu();
            expect(game.continueSavedRun(path), "Cannot resume chapter start");
            expectSameRun(start, run);
            advanceToTreasure(run);
            const RunState mid = run;
            expect(game.saveCurrentRun(path), "Cannot save chapter progress");
            game.returnToMenu();
            expect(game.continueSavedRun(path), "Cannot continue chapter progress");
            expectSameRun(mid, run);
            while (!run.map.progress().bossDefeated) {
                const auto next = run.map.availableNextNodeIds();
                expect(!next.empty(), "Missing route after resume");
                const auto entered = run.enterMapNode(next.front());
                expect(entered.accepted, "Invalid node after resume");
                if (entered.nodeType == MapNodeType::REST) {
                    expect(run.map.availableNextNodeIds().empty(), "Unresolved camp unlocked the next floor");
                    expect(run.map.chooseRest(run, 0, entered.nodeId, 0), "Camp choice failed after resume");
                }
                if (entered.nextState == GameState::BATTLE)
                    expect(run.completeCurrentMapNode().accepted, "Cannot settle after resume");
            }
            route = run;
        }
        expect(route.isVictory(), "Last chapter was not completed");
        expect(!game.saveCurrentRun(path), "Completed run saved");
        expect(RunSave::saveToFile(checkpoint, path), "Cannot restore checkpoint fixture");
        game.returnToMenu();
        expect(game.continueSavedRun(path), "Cannot restore initial solo checkpoint");
        expected.reseed(kSeed);
        reject(route, "Completed run accepted");
        std::cout << "[PASS] V1 migration, all chapter checkpoints and final victory\n";

        testContinueCardUid(invalidPath, checkpoint);
        testRunEndProtection(path, route);
        game.returnToMenu();
        expect(RunSave::saveToFile(checkpoint, path), "Cannot prepare manual discard");
        expect(game.clearSavedRun(path) && !game.hasSavedRun(path), "Cannot clear checkpoint from menu");
        expect(game.clearSavedRun(invalidPath) && !game.hasSavedRun(invalidPath), "Cannot clear test fixture");
        game.returnToMenu();
    } catch (...) {
        if (files->isDirectoryExist(dir)) files->removeDirectory(dir);
        throw;
    }
    expect(files->removeDirectory(dir) && !files->isDirectoryExist(dir), "Session test directory left behind");
}

} // namespace

int main(int argc, char** argv)
{
    try {
        if (argc > 2) cocos2d::FileUtils::getInstance()->setWritablePath(argv[2]);
        if (argc > 1) cocos2d::FileUtils::getInstance()->addSearchPath(argv[1], true);
        expect(RelicDatabase::instance().load("data/relics/index.json"), "Could not load relic definitions");
        expect(CardDatabase::instance().load("data/cards/index.json"), "Could not load card definitions");
        expect(CharacterDatabase::instance().load("data/characters/index.json"), "Could not load characters");
        const RunState run = makeRun();
        testMemory(run);
        testRelicProgress();
        std::cout << "[PASS] Memory round trip, deterministic JSON, map and card UIDs\n";
        testBadSaves(run);
        std::cout << "[PASS] 10 invalid saves rejected without changing the original run\n";
        testDisk(run);
        std::cout << "[PASS] Disk round trip, overwrite, corrupt save, write/rename failures and cleanup\n";
        testGameManagerSaveRestore();
        std::cout << "[PASS] Rejected resume preserves card UID, valid resume synchronizes it\n";
        std::cout << "[PASS] Multiplayer and disconnect isolation, solo defeat/victory and menu discard\n";
        std::cout << "[PASS] GameManager checkpoint, failed continue preserves files, retry, map and RNG restore, 7 save/resume rejections and cleanup\n";
    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
