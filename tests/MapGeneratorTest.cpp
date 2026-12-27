#include "Battle/Battle.h"
#include "Core/GameManager.h"
#include "Core/RunSave.h"
#include "Enemy/EnemyDatabase.h"
#include "Map/MapGenerator.h"
#include "Relic/RelicDatabase.h"
#include "platform/CCFileUtils.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <set>
#include <utility>

namespace {

void expect(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool sameGraph(const MapGraph& a, const MapGraph& b)
{
    if (a.seed != b.seed || a.totalRows != b.totalRows || a.totalCols != b.totalCols ||
        a.bossNodeId != b.bossNodeId || a.nodes.size() != b.nodes.size()) return false;
    for (std::size_t i = 0; i < a.nodes.size(); ++i) {
        const auto& x = a.nodes[i];
        const auto& y = b.nodes[i];
        if (x.id != y.id || x.row != y.row || x.col != y.col || x.type != y.type ||
            x.encounterSeed != y.encounterSeed || x.nextIds != y.nextIds) return false;
    }
    return true;
}

void checkGraph(const MapGraph& graph)
{
    const auto starts = graph.nodesInRow(0);
    const auto bosses = graph.nodesInRow(graph.totalRows - 1);
    expect(starts.size() >= 2, "A map needs two distinct starting nodes");
    expect(bosses == std::vector<int>{graph.bossNodeId}, "A map needs one final boss");
    expect(graph.findNode(graph.bossNodeId)->col == graph.totalCols / 2, "Boss must be centered");

    std::vector<int> inDegree(graph.nodes.size());
    std::vector<std::vector<std::pair<int, int>>> edgesByRow(graph.totalRows - 1);
    int lastRow = -1;
    int lastCol = -1;
    for (std::size_t i = 0; i < graph.nodes.size(); ++i) {
        const auto& node = graph.nodes[i];
        expect(node.id == static_cast<int>(i) && graph.findNode(node.id) == &node, "Node IDs must be contiguous");
        expect(node.row >= 0 && node.row < graph.totalRows && node.col >= 0 && node.col < graph.totalCols,
               "Node must be inside the configured grid");
        expect(node.row > lastRow || (node.row == lastRow && node.col > lastCol), "Nodes must be row-major");
        lastRow = node.row;
        lastCol = node.col;
        expect(node.encounterSeed != 0, "Every encounter seed must be nonzero");
        expect((node.id == graph.bossNodeId) == (node.type == MapNodeType::BOSS), "Boss type must be unique");
        expect((node.id == graph.bossNodeId) == node.nextIds.empty(), "Every non-boss needs an outgoing edge");
        expect(std::is_sorted(node.nextIds.begin(), node.nextIds.end()) &&
               std::adjacent_find(node.nextIds.begin(), node.nextIds.end()) == node.nextIds.end(),
               "Edges must be sorted and unique");

        if (node.row == 0) expect(node.type == MapNodeType::MONSTER, "Starting rooms must be monsters");
        if (node.row == graph.totalRows / 2 - 1) {
            expect(node.type == MapNodeType::TREASURE, "The fixed treasure room has priority");
        } else if (node.row == 1) {
            expect(node.type == MapNodeType::MONSTER || node.type == MapNodeType::REST,
                   "Early rooms must not contain elites");
        }
        if (node.row == graph.totalRows - 2) expect(node.type == MapNodeType::REST, "The pre-boss row needs rest rooms");
        expect(node.type != MapNodeType::SHOP && node.type != MapNodeType::EVENT,
               "Map v1 must only generate supported rooms");

        for (int id : node.nextIds) {
            const auto* next = graph.findNode(id);
            expect(next && next->row == node.row + 1, "Edges must advance exactly one row");
            expect(id == graph.bossNodeId || std::abs(next->col - node.col) <= 1, "Non-boss edges must be local");
            const auto& others = edgesByRow[node.row];
            for (const auto& edge : others) {
                expect(!(edge.first < node.col && edge.second > next->col), "Routes must not cross");
            }
            edgesByRow[node.row].emplace_back(node.col, next->col);
            ++inDegree[id];
        }
    }

    std::vector<bool> reachesBoss(graph.nodes.size(), false);
    for (auto it = graph.nodes.rbegin(); it != graph.nodes.rend(); ++it) {
        if (it->row != 0) expect(inDegree[it->id] > 0, "Every non-start needs an incoming edge");
        reachesBoss[it->id] = it->id == graph.bossNodeId ||
            std::all_of(it->nextIds.begin(), it->nextIds.end(), [&](int id) { return reachesBoss[id]; });
        expect(reachesBoss[it->id], "Every route must end at the boss");
    }
}

void testGeneration()
{
    for (std::uint32_t seed = 0; seed < 256; ++seed) {
        const auto map = MapGenerator::generate(seed);
        checkGraph(map);
        expect(map.seed == seed && sameGraph(map, MapGenerator::generate(seed)), "Same seed must reproduce the full graph");
    }
    MapConfig invalid;
    invalid.totalRows = 1;
    invalid.totalCols = -2;
    invalid.pathCount = 0;
    const auto clamped = MapGenerator::generate(52, invalid);
    expect(clamped.totalRows == 4 && clamped.totalCols == 3 && clamped.nodesInRow(0).size() == 2,
           "Invalid configuration should clamp to the documented limits");
    checkGraph(clamped);

    MapConfig wide;
    wide.totalRows = 6;
    wide.totalCols = 9;
    wide.pathCount = 20;
    checkGraph(MapGenerator::generate(93, wide));
}

void testEncounterFallback()
{
    RunState run;
    run.reset("ironclad", 80, 123);
    expect(run.map.buildCurrentEncounter().enemyIds.empty(), "An untouched map should have no encounter");
    expect(run.enterMapNode(run.map.availableNextNodeIds().front()).accepted, "Can enter an opening room");
    const auto spec = run.map.buildCurrentEncounter();
    const std::set<std::string> fallback = {"cultist", "jaw_worm", "louse", "spitter"};
    expect(!spec.enemyIds.empty() && spec.enemyIds.size() <= 2 && spec.hpMultiplier == 1.0f,
           "An opening room needs one or two normal enemies");
    for (const auto& id : spec.enemyIds) expect(fallback.count(id) == 1, "Use fallback enemies before database load");
}

MapGraph multiplayerOpening(std::uint32_t seed)
{
    MapConfig config;
    config.multiplayer = true;
    return MapGenerator::generate(seed, config);
}

void testOpeningEntryPoints()
{
    // Fixed reference shared by MSVC, libstdc++ and libc++.
    const auto reference = multiplayerOpening(1);
    expect(reference.nodes.size() == 15 && reference.bossNodeId == 14 &&
           reference.nodes[0].col == 1 && reference.nodes[0].encounterSeed == 2908689929u &&
           reference.nodes[3].nextIds == std::vector<int>({5, 6}) &&
           reference.nodes[10].type == MapNodeType::ELITE &&
           reference.nodes[14].encounterSeed == 3257886774u, "Multiplayer map sequence changed");
    auto& game = GameManager::getInstance();
    game.startNewRunMulti(731, {"ironclad", "silent"});
    auto& run = game.getRunState();
    const auto opening = multiplayerOpening(731);
    expect(sameGraph(run.map.graph(), opening) && run.map.currentNode() == nullptr,
           "Multiplayer setup should create a fresh map");
    Rng expected(731);
    expect(game.getRng().nextUInt() == expected.nextUInt(), "Map generation must not advance the gameplay RNG");
    game.getRng().shuffle(run.players[0].deck);
    Battle battle(run, run.seed);
    battle.addPlayersFromRun();
    battle.addEnemy(EnemyDatabase::instance().spawn("cultist"));
    battle.start();
    expect(sameGraph(run.map.graph(), opening) && sameGraph(multiplayerOpening(731), opening),
           "Deck shuffling must not affect the map");
    expect(game.startRunWithCharacterIds(234, {"ironclad", "silent"}) &&
           sameGraph(run.map.graph(), multiplayerOpening(234)), "Character selection should also generate the map");
    game.returnToMenu();
    expect(run.map.empty() && run.map.availableNextNodeIds().empty(), "Ending the run should clear its map");
}

std::vector<int> routeThrough(const MapGraph& graph, int target)
{
    std::vector<int> parent(graph.nodes.size(), -1);
    for (const auto& node : graph.nodes) {
        for (const int next : node.nextIds) {
            if (parent[next] == -1) parent[next] = node.id;
        }
    }
    std::vector<int> route;
    for (int id = target; id != -1; id = parent[id]) route.push_back(id);
    std::reverse(route.begin(), route.end());
    while (route.back() != graph.bossNodeId) {
        route.push_back(graph.findNode(route.back())->nextIds.front());
    }
    return route;
}

void checkRelicRewards(const RunState& run, const MapNodeOutcome& outcome, const std::vector<RelicId>& before,
                       bool expectBothPlayers)
{
    if (expectBothPlayers) expect(outcome.grantedRelics.size() == 2, "Each teammate should receive a relic");
    std::set<RelicId> seen(before.begin(), before.end());
    std::set<std::uint32_t> recipients;
    for (const auto& reward : outcome.grantedRelics) {
        expect(seen.insert(reward.relicId).second, "Party rewards must exclude all already-awarded relics");
        expect(recipients.insert(reward.playerUid).second, "A room awards at most one relic to each player");
        const auto owner = std::find_if(run.players.begin(), run.players.end(), [&](const PlayerRunState& player) {
            return player.uid == reward.playerUid;
        });
        expect(owner != run.players.end() && owner->hasRelic(reward.relicId), "Outcome must report grants actually applied");
    }
}

void testFullRun()
{
    RunState run;
    std::vector<int> route;
    for (std::uint32_t seed = 1; seed < 128 && route.empty(); ++seed) {
        run.resetPlayersWithHp({"ironclad", "silent"}, {80, 70}, seed);
        for (const auto& node : run.map.graph().nodes) {
            if (node.type != MapNodeType::ELITE) continue;
            route = routeThrough(run.map.graph(), node.id);
            break;
        }
    }
    expect(!route.empty(), "A seeded route must be available with an elite room");
    expect(!run.enterMapNode(run.map.graph().bossNodeId).accepted && !run.completeCurrentMapNode().accepted,
           "A run cannot skip to its boss or complete an unentered room");

    bool sawTreasure = false;
    bool sawElite = false;
    bool sawRest = false;
    for (const int id : route) {
        const auto& node = *run.map.graph().findNode(id);
        const auto beforeRelics = run.allOwnedRelicIds();
        std::vector<int> moneyBefore;
        for (const auto& player : run.players) moneyBefore.push_back(player.money);
        if (node.type == MapNodeType::REST) {
            run.players[0].hp = 1;
            run.players[1].hp = run.players[1].maxHp - 2;
        }

        const auto outcome = run.enterMapNode(id);
        expect(outcome.accepted && outcome.nodeId == id && outcome.nodeType == node.type &&
               run.floor == node.row + 1 && run.map.isVisited(id) && run.map.currentNode()->id == id,
               "A selected room should update the route and run floor");

        if (node.type == MapNodeType::REST) {
            expect(!run.map.progress().currentNodeResolved && run.map.availableNextNodeIds().empty() &&
                   run.players[0].hp == 1, "Camp must wait for explicit choices");
            expect(!run.map.chooseRest(run, 0, id + 1, 0) && !run.map.chooseRest(run, 0, id, 999999),
                   "Reject unrelated nodes and cards");
            expect(run.map.chooseRest(run, 0, id, 0) && !run.map.chooseRest(run, 0, id, 0) &&
                   run.players[0].hp == 1 + run.players[0].maxHp * 30 / 100 &&
                   run.map.availableNextNodeIds().empty(), "Heal once and wait for teammates");
            expect(run.map.chooseRest(run, 1, id, 0) && run.players[1].hp == run.players[1].maxHp &&
                   run.map.progress().currentNodeResolved, "Cap healing and unlock the route");
            sawRest = true;
            continue;
        }
        if (node.type == MapNodeType::TREASURE) {
            expect(outcome.nextState == GameState::MAP && run.map.progress().currentNodeResolved,
                   "Treasure should settle immediately");
            checkRelicRewards(run, outcome, beforeRelics, true);
            sawTreasure = true;
            continue;
        }

        expect(outcome.nextState == GameState::BATTLE && !run.map.progress().currentNodeResolved &&
               run.map.availableNextNodeIds().empty() && !run.map.canSelectNode(id),
               "A battle must block map selections until settlement");
        if (!node.nextIds.empty()) {
            expect(!run.enterMapNode(node.nextIds.front()).accepted && !run.map.canSelectNode(node.nextIds.front()),
                   "A battle must prevent entering the next row");
        }

        const auto spec = run.map.buildCurrentEncounter();
        const bool elite = node.type == MapNodeType::ELITE;
        const bool boss = node.type == MapNodeType::BOSS;
        expect(spec.nodeId == id && spec.encounterSeed == node.encounterSeed &&
               spec.enemyIds == run.map.buildCurrentEncounter().enemyIds &&
               spec.hpMultiplier == (boss ? 2.5f : elite ? 1.35f : 1.0f) &&
               spec.enemyIds.size() >= (elite ? 2u : 1u) && spec.enemyIds.size() <= (boss ? 1u : 2u),
               "Encounter counts, scaling and picks should match the room");
        for (const auto& enemy : spec.enemyIds) expect(EnemyDatabase::instance().find(enemy), "Use loaded enemy IDs");

        const auto completed = run.completeCurrentMapNode();
        expect(completed.accepted && completed.nextState == GameState::MAP && completed.bossDefeated == boss &&
               run.map.progress().currentNodeResolved && completed.goldGranted >= (boss ? 80 : elite ? 30 : 15) &&
               completed.goldGranted <= (boss ? 100 : elite ? 40 : 25), "Every battle type needs the specified gold range");
        if (elite) {
            checkRelicRewards(run, completed, beforeRelics, !sawElite);
            sawElite = true;
        }
        const auto relicsAfter = run.allOwnedRelicIds();
        expect(!run.completeCurrentMapNode().accepted && run.allOwnedRelicIds() == relicsAfter,
               "Completing the same room twice must not duplicate goods");
        for (std::size_t i = 0; i < run.players.size(); ++i) {
            expect(run.players[i].money == moneyBefore[i] + completed.goldGranted, "Both players receive gold only once");
        }
    }

    expect(sawTreasure && sawElite && sawRest && run.map.progress().bossDefeated &&
           run.map.progress().visitedNodeIds == route && run.map.availableNextNodeIds().empty(),
           "The full route must settle through treasure, elite and rest to the boss");

    DungeonMap restored;
    restored.generateChapter(run.seed, 1, true);
    expect(restored.restoreProgress(route.front(), false, false, {route.front()}) &&
           restored.availableNextNodeIds().empty(), "An unresolved battle should restore as locked");
    expect(restored.restoreProgress(route.back(), true, true, route), "A legal boss route should restore");
    auto broken = route;
    broken.erase(broken.begin() + 1);
    expect(!restored.restoreProgress(route.back(), true, true, broken) &&
           !restored.restoreProgress(route.front(), true, true, {route.front()}) &&
           !restored.restoreProgress(route.back(), false, true, route) &&
           !restored.restoreProgress(route.front(), true, false, route) &&
           !restored.restoreProgress(-1, false, false, {}), "Invalid paths and flags should be rejected");
    expect(restored.progress().bossDefeated && restored.progress().visitedNodeIds == route &&
           restored.availableNextNodeIds().empty(), "Rejected restores must preserve state");
    expect(restored.restoreProgress(-1, true, false, {}) && restored.currentNode() == nullptr &&
           restored.availableNextNodeIds() == restored.graph().nodesInRow(0), "A legal untouched save can restore");
    restored.reset();
    expect(restored.empty() && restored.progress().visitedNodeIds.empty(), "Reset clears both map and route");
}

void testChapterProgression()
{
    RunState run;
    run.resetPlayers({"ironclad", "silent"}, 80, 3000000123u);
    run.local().deck.push_back({"strike", true, 0, 17u});
    run.cardBonus[17u] = 6;
    expect(sameGraph(run.map.graph(), multiplayerOpening(run.seed)), "Chapter one changed");
    for (int chapter = 1; chapter <= 3; ++chapter) {
        const auto& graph = run.map.graph();
        expect(run.currentChapter() == chapter && graph.totalRows == 7 + chapter &&
               run.floor == 1 && run.map.progress().visitedNodeIds.empty(), "Wrong chapter start");
        checkGraph(graph);
        expect(!run.advanceChapter() && !run.isVictory(), "Cannot skip a chapter");
        for (int id : routeThrough(graph, graph.bossNodeId)) {
            const auto entered = run.enterMapNode(id);
            expect(entered.accepted, "Broken chapter path");
            if (entered.nodeType == MapNodeType::REST) {
                for (std::size_t i = 0; i < run.players.size(); ++i) {
                    if (run.players[i].restPending)
                        expect(run.map.chooseRest(run, i, id, 0), "Camp choice rejected");
                }
                expect(run.map.progress().currentNodeResolved, "Camp did not finish");
            }
            if (entered.nextState != GameState::BATTLE) continue;
            const auto spec = run.map.buildCurrentEncounter();
            if (entered.nodeType == MapNodeType::BOSS) {
                expect(spec.hpMultiplier == 2.5f + 0.5f * (chapter - 1), "Boss difficulty did not scale");
            }
            expect(!run.advanceChapter(), "Unfinished battle allowed chapter change");
            const auto result = run.completeCurrentMapNode();
            expect(result.accepted && !run.completeCurrentMapNode().accepted, "Duplicate settlement");
            if (result.bossDefeated) {
                expect(result.goldGranted >= 80 + 20 * (chapter - 1) &&
                       result.goldGranted <= 100 + 20 * (chapter - 1), "Wrong chapter boss gold");
                expect(result.nextState == (chapter == 3 ? GameState::GAME_OVER : GameState::MAP),
                       "Wrong post-boss destination");
            }
        }
        expect(run.map.progress().bossDefeated && run.isVictory() == (chapter == 3),
               "Only the third boss ends the run");
        const auto before = run;
        if (chapter == 3) {
            expect(!run.advanceChapter() && run.isVictory(), "Advanced past final chapter");
            break;
        }
        for (auto& player : run.players) player.hp = 0;
        expect(!run.advanceChapter(), "Defeated party advanced");
        run = before;
        run.local().hp = 19;
        run.players[1].hp = 0;
        expect(run.advanceChapter() && !run.advanceChapter(), "Chapter must advance exactly once");
        expect(run.seed == before.seed && run.map.graph().seed != before.map.graph().seed &&
               run.players.size() == 2 && run.local().hp == 19 && run.players[1].hp == 0 &&
               run.local().money == before.local().money && run.local().deck.front().upgraded &&
               run.local().relics.size() == before.local().relics.size() && run.cardBonus.at(17u) == 6,
               "Changing maps must preserve both players and permanent growth");
        auto replay = before;
        expect(replay.advanceChapter() && sameGraph(replay.map.graph(), run.map.graph()),
               "Chapter generation depends on mutable player state");
    }
    run.reset("ironclad", 80, 17u);
    expect(run.currentChapter() == 1 && !run.isVictory(), "New run retained the last chapter");
}

void testNetworkChapterResume()
{
    network::LanSession session;
    network::NetworkBattleBridge bridge;
    RunState member;
    member.reset("ironclad", 80, 7);
    std::string stage;
    // 对应房主的 RESUME_STATE 消息，恢复到第二章第一个战斗节点。
    auto resume = [&](int chapter) {
        const std::string payload =
            R"({"action":"RESUME_STATE","stage":"MAP","run":{"seed":3000000123,"floor":1,"chapter":)"
            + std::to_string(chapter) +
            R"(,"players":[{"uid":1,"hp":37},{"uid":2,"hp":42}],"map":{"currentNodeId":0,"currentNodeResolved":true,)"
            R"("bossDefeated":false,"visitedNodeIds":[0]}}})";
        return bridge.restoreResumedState(session, member, payload, stage);
    };

    DungeonMap expected;
    expect(expected.generateChapter(3000000123u, 2, true) && resume(2) && stage == "MAP" &&
           sameGraph(member.map.graph(), expected.graph()) && member.local().hp == 37 &&
           member.map.availableNextNodeIds() == expected.graph().findNode(0)->nextIds,
           "Reconnection restored the wrong chapter or route");
    expect(!resume(4) && member.currentChapter() == 2 && member.local().hp == 37,
           "Invalid network chapter replaced current map");
}

void testRestoreNodeFlags()
{
    DungeonMap map;
    map.generate(17);
    const auto route = routeThrough(map.graph(), map.graph().bossNodeId);
    expect(map.restoreProgress(route.back(), false, false, route) &&
           !map.progress().currentNodeResolved && !map.progress().bossDefeated,
           "An unfinished boss battle is a valid map state");

    // 先恢复到可继续选路的起点，检查失败后仍可沿原路线前进。
    expect(map.restoreProgress(route.front(), true, false, {route.front()}), "Restore the first victory");

    auto expectRejected = [&](const std::vector<int>& path, bool resolved, const char* message) {
        const auto before = map.progress();
        const auto next = map.availableNextNodeIds();
        expect(!next.empty(), "The previous checkpoint should have an exit");
        expect(!map.restoreProgress(path.back(), resolved, false, path), message);
        const auto& after = map.progress();
        expect(after.currentNodeId == before.currentNodeId &&
               after.currentNodeResolved == before.currentNodeResolved &&
               after.bossDefeated == before.bossDefeated &&
               after.visitedNodeIds == before.visitedNodeIds && map.availableNextNodeIds() == next,
               "Rejected flags changed the previous checkpoint or its exits");
    };
    expectRejected(route, true, "A settled boss must be marked defeated");

    // 使用同一条真实路线的前缀，只改变即时结算节点的结算标志。
    std::vector<int> path;
    for (int id : route) {
        path.push_back(id);
        const auto type = map.graph().findNode(id)->type;
        if (type != MapNodeType::TREASURE && type != MapNodeType::REST) continue;
        if (type == MapNodeType::TREASURE) expectRejected(path, false, "Treasure cannot be left unresolved");
        else expect(map.restoreProgress(id, false, false, path) && map.availableNextNodeIds().empty(),
                    "Unfinished camp should restore locked");
        expect(map.restoreProgress(id, true, false, path), "Settled treasure and rest rooms should restore");
    }
}

void testTreasureFallbackAndRestMinimum()
{
    RunState run;
    run.resetPlayers({"ironclad", "silent"}, 80, 17);
    const auto& graph = run.map.graph();
    const int treasure = graph.nodesInRow(graph.totalRows / 2 - 1).front();
    const auto route = routeThrough(graph, treasure);
    const auto uid = run.players[0].uid;
    // 逐档抽空普通奖励池，扩充遗物时无需手动维护一份 ID 列表。
    Rng rng(17);
    for (auto rarity : {RelicRarity::COMMON, RelicRarity::UNCOMMON, RelicRarity::RARE}) {
        while (true) {
            const auto id = RelicDatabase::instance().rollRelic(rng, run.allOwnedRelicIds(), rarity);
            if (id.empty()) break;
            expect(run.grantRelicRewards({{uid, id}}) == RelicRewardResult::GRANTED,
                   "Each non-boss reward must be unique");
        }
    }
    const auto treasurePos = std::find(route.begin(), route.end(), treasure);
    const std::vector<int> beforeTreasure(route.begin(), treasurePos);
    expect(run.map.restoreProgress(beforeTreasure.back(), true, false, beforeTreasure), "Can load before treasure");
    const auto outcome = run.enterMapNode(treasure);
    expect(outcome.accepted && outcome.grantedRelics.size() == 1 &&
           outcome.grantedRelics.front().relicId == "shattered_core" && run.players[0].maxHp == 74 &&
           run.players[1].relics.empty(), "Treasure should fall back to boss rarity and handle pool exhaustion");

    const std::vector<int> beforeRest(route.begin(), route.end() - 2);
    expect(run.map.restoreProgress(beforeRest.back(), true, false, beforeRest), "Can load before rest");
    run.players[0].maxHp = 2;
    run.players[0].hp = 1;
    run.players[1].hp = 0;
    auto upgradeRun = run;
    auto& player = upgradeRun.players[0];
    player.deck.push_back(CardDatabase::instance().makeInstance("strike", true));
    player.deck.push_back(CardDatabase::instance().makeInstance("strike"));
    const auto camp = upgradeRun.enterMapNode(route[route.size() - 2]);
    RunState restoredCamp;
    expect(RunSave::deserialize(RunSave::serialize(upgradeRun), restoredCamp) &&
           restoredCamp.players[0].restPending && !restoredCamp.players[1].restPending &&
           restoredCamp.map.availableNextNodeIds().empty(), "Pending choices must survive serialization");
    expect(!upgradeRun.map.chooseRest(upgradeRun, 0, camp.nodeId, player.deck.front().uid) &&
           upgradeRun.map.chooseRest(upgradeRun, 0, camp.nodeId, player.deck.back().uid) &&
           player.deck.back().upgraded && player.hp == 1 &&
           !upgradeRun.map.chooseRest(upgradeRun, 0, camp.nodeId, 0),
           "Upgrade only the chosen copy, without healing or a second choice");
    expect(RunSave::deserialize(RunSave::serialize(upgradeRun), restoredCamp) &&
           restoredCamp.players[0].deck.back().upgraded && !restoredCamp.players[0].restPending,
           "A saved upgrade must persist without a second choice");
    const auto rest = run.enterMapNode(route[route.size() - 2]);
    expect(rest.accepted && run.map.chooseRest(run, 0, rest.nodeId, 0) &&
           run.players[0].hp == 2 && run.players[1].hp == 0 && run.map.progress().currentNodeResolved,
           "Rest should heal at least one HP and should not revive a fallen player");
}

} // namespace

int main(int argc, char** argv)
{
    testGeneration();
    testEncounterFallback();

    if (argc > 1) cocos2d::FileUtils::getInstance()->addSearchPath(argv[1], true);
    expect(RelicDatabase::instance().load("data/relics/index.json"), "Could not load relic definitions");
    expect(CardDatabase::instance().load("data/cards/index.json"), "Could not load card definitions");
    expect(CharacterDatabase::instance().load("data/characters/index.json"), "Could not load character definitions");
    expect(EnemyDatabase::instance().load("data/enemies/index.json"), "Could not load enemy definitions");
    testOpeningEntryPoints();
    testFullRun();
    testChapterProgression();
    testNetworkChapterResume();
    testRestoreNodeFlags();
    testTreasureFallbackAndRestMinimum();
    std::cout << "Map generation, progression, and restore tests passed\n";
}
