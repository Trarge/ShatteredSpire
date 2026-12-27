#include "Map/Map.h"

#include "Core/Rng.h"
#include "Card/CardDatabase.h"
#include "Core/RunState.h"
#include "Enemy/EnemyDatabase.h"
#include "Map/MapGenerator.h"
#include "Relic/RelicDatabase.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace {

bool isBattleNode(MapNodeType type)
{
    return type == MapNodeType::MONSTER || type == MapNodeType::ELITE || type == MapNodeType::BOSS;
}

MapNodeOutcome outcomeFor(const MapNode& node, const RunState& run)
{
    MapNodeOutcome outcome;
    outcome.accepted = true;
    outcome.nodeId = node.id;
    outcome.nodeType = node.type;
    outcome.healedPerPlayer.resize(run.players.size());
    return outcome;
}

RelicRarity chooseRewardRarity(Rng& rng, MapNodeType type, int chapter)
{
    // 每过一章，精英与宝箱的稀有遗物概率提高 10 个百分点。
    const int roll = rng.range(1, 100) + 10 * (chapter - 1);
    if (type == MapNodeType::ELITE) return roll <= 60 ? RelicRarity::UNCOMMON : RelicRarity::RARE;
    if (roll <= 60) return RelicRarity::COMMON;
    return roll <= 90 ? RelicRarity::UNCOMMON : RelicRarity::RARE;
}

std::vector<RelicReward> grantNodeRelics(RunState& run, Rng& rng, MapNodeType type)
{
    const auto& database = RelicDatabase::instance();
    auto excluded = run.allOwnedRelicIds();
    std::vector<RelicReward> rewards;
    rewards.reserve(run.players.size());
    const RelicRarity fallback[] = {RelicRarity::COMMON, RelicRarity::UNCOMMON,
                                   RelicRarity::RARE, RelicRarity::BOSS};

    for (const auto& player : run.players) {
        const auto rarity = chooseRewardRarity(rng, type, run.currentChapter());
        auto id = database.rollRelic(rng, excluded, rarity, player.characterId);
        for (const auto next : fallback) {
            if (!id.empty()) break;
            if (next != rarity) id = database.rollRelic(rng, excluded, next, player.characterId);
        }
        if (!id.empty()) {
            excluded.push_back(id);
            rewards.push_back({player.uid, std::move(id)});
        }
    }

    if (!rewards.empty() && run.grantRelicRewards(rewards) != RelicRewardResult::GRANTED) return {};
    return rewards;
}

} // namespace

const MapNode* MapGraph::findNode(int nodeId) const
{
    if (nodeId < 0 || static_cast<std::size_t>(nodeId) >= nodes.size()) return nullptr;
    const auto& node = nodes[nodeId];
    return node.id == nodeId ? &node : nullptr;
}

std::vector<int> MapGraph::nodesInRow(int row) const
{
    std::vector<int> ids;
    for (const auto& node : nodes) {
        if (node.row == row) ids.push_back(node.id);
    }
    return ids;
}

void DungeonMap::generate(std::uint32_t seed, const MapConfig& config)
{
    _graph = MapGenerator::generate(seed, config);
    _progress = {};
}

bool DungeonMap::generateChapter(std::uint32_t runSeed, int chapter, bool multiplayer)
{
    if (chapter < 1 || chapter > kChapterCount) return false;
    static constexpr MapConfig chapters[kChapterCount] = {
        {8, 5, 3, 1}, {9, 6, 4, 2}, {10, 7, 5, 3}
    };
    const auto chapterSeed = runSeed ^ (0x9E3779B9u * static_cast<std::uint32_t>(chapter - 1));
    auto config = chapters[chapter - 1];
    config.multiplayer = multiplayer;
    generate(chapterSeed, config);
    return true;
}

void DungeonMap::reset()
{
    _graph = {};
    _progress = {};
}

const MapNode* DungeonMap::currentNode() const
{
    return _graph.findNode(_progress.currentNodeId);
}

int DungeonMap::currentFloor() const
{
    const auto* node = currentNode();
    return node ? node->row + 1 : 1;
}

bool DungeonMap::isVisited(int nodeId) const
{
    const auto& visited = _progress.visitedNodeIds;
    return std::find(visited.begin(), visited.end(), nodeId) != visited.end();
}

std::vector<int> DungeonMap::availableNextNodeIds() const
{
    if (empty() || _progress.bossDefeated || !_progress.currentNodeResolved) return {};
    if (_progress.currentNodeId == -1) return _graph.nodesInRow(0);
    const auto* node = currentNode();
    return node ? node->nextIds : std::vector<int>{};
}

bool DungeonMap::canSelectNode(int nodeId) const
{
    const auto next = availableNextNodeIds();
    return std::binary_search(next.begin(), next.end(), nodeId);
}

MapNodeOutcome DungeonMap::enterNode(RunState& run, int nodeId)
{
    if (!canSelectNode(nodeId)) return {};
    const auto& node = *_graph.findNode(nodeId);
    auto outcome = outcomeFor(node, run);
    _progress.visitedNodeIds.reserve(_progress.visitedNodeIds.size() + 1);

    if (node.type == MapNodeType::REST) {
        for (auto& player : run.players) player.restPending = player.hp > 0;
    } else if (node.type == MapNodeType::TREASURE) {
        Rng nodeRng(node.encounterSeed ^ 0x54525352u);
        outcome.grantedRelics = grantNodeRelics(run, nodeRng, node.type);
    } else if (isBattleNode(node.type)) {
        outcome.nextState = GameState::BATTLE;
    }

    _progress.currentNodeId = nodeId;
    _progress.visitedNodeIds.push_back(nodeId);
    _progress.currentNodeResolved = outcome.nextState == GameState::MAP &&
        std::none_of(run.players.begin(), run.players.end(), [](const PlayerRunState& p) { return p.restPending; });
    run.floor = currentFloor();
    return outcome;
}

bool DungeonMap::chooseRest(RunState& run, std::size_t slot, int nodeId, std::uint32_t cardUid)
{
    const auto* node = currentNode();
    if (!node || node->type != MapNodeType::REST || node->id != nodeId ||
        _progress.currentNodeResolved || slot >= run.players.size()) return false;

    auto& player = run.players[slot];
    if (!player.restPending) return false;
    if (cardUid == 0) {
        player.hp += player.restHealAmount();
    } else {
        auto card = std::find_if(player.deck.begin(), player.deck.end(),
            [cardUid](const CardInstance& c) { return c.uid == cardUid; });
        if (card == player.deck.end() || card->upgraded) return false;
        const auto* def = CardDatabase::instance().find(card->defId);
        if (!def || !def->canUpgrade) return false;
        card->upgraded = true;
    }
    player.restPending = false;
    _progress.currentNodeResolved = std::none_of(run.players.begin(), run.players.end(),
        [](const PlayerRunState& p) { return p.restPending; });
    return true;
}

MapEncounterSpec DungeonMap::buildCurrentEncounter() const
{
    MapEncounterSpec encounter;
    const auto* node = currentNode();
    if (!node) return encounter;

    encounter.nodeId = node->id;
    encounter.type = node->type;
    encounter.encounterSeed = node->encounterSeed;
    if (!isBattleNode(node->type)) return encounter;

    const auto& database = EnemyDatabase::instance();
    static const std::vector<std::string> fallback = {"cultist", "jaw_worm", "louse", "spitter"};
    Rng rng(node->encounterSeed);

    const int extraChapters = _graph.chapter - 1;
    int count = 1;
    EnemyRole role = EnemyRole::NORMAL;
    switch (node->type) {
    case MapNodeType::MONSTER:
        count = rng.range(1, 2);
        role = EnemyRole::NORMAL;
        encounter.hpMultiplier = 1.0f + 0.1f * extraChapters;
        break;
    case MapNodeType::ELITE:
        count = 2;
        role = EnemyRole::ELITE;
        encounter.hpMultiplier = 1.35f + 0.15f * extraChapters;
        break;
    case MapNodeType::BOSS:
        role = EnemyRole::BOSS;
        encounter.hpMultiplier = 2.5f + 0.5f * extraChapters;
        break;
    default:
        break;
    }

    // 优先使用 data/enemies/encounters.json 里策划好的组合：小怪、精英、首领各有独立池。
    if (database.isLoaded()) {
        const auto& groups = database.encounters(role);
        if (!groups.empty()) {
            const int pick = rng.range(0, static_cast<int>(groups.size()) - 1);
            encounter.enemyIds = groups[static_cast<std::size_t>(pick)];
            return encounter;
        }
    }

    // 兜底：数据库加载后按等级筛选可用怪物；未加载时保留原 4 只测试怪，保证旧测试和早期开局可运行。
    std::vector<std::string> roleIds;
    if (database.isLoaded()) {
        for (const auto& id : database.allIds()) {
            const EnemyDef* def = database.find(id);
            if (def != nullptr && def->role == role) roleIds.push_back(id);
        }
    }
    const std::vector<std::string>& pool = !roleIds.empty() ? roleIds : fallback;
    for (int i = 0; i < count; ++i) {
        encounter.enemyIds.push_back(pool[rng.range(0, static_cast<int>(pool.size()) - 1)]);
    }
    return encounter;
}

MapNodeOutcome DungeonMap::completeCurrentNode(RunState& run)
{
    const auto* node = currentNode();
    if (!node || _progress.currentNodeResolved || !isBattleNode(node->type)) return {};

    auto outcome = outcomeFor(*node, run);
    const int extraChapters = _graph.chapter - 1;
    Rng rewardRng(node->encounterSeed ^ 0x52575244u);
    switch (node->type) {
    case MapNodeType::MONSTER:
        outcome.goldGranted = rewardRng.range(15, 25) + 5 * extraChapters;
        break;
    case MapNodeType::ELITE:
        outcome.goldGranted = rewardRng.range(30, 40) + 10 * extraChapters;
        outcome.grantedRelics = grantNodeRelics(run, rewardRng, node->type);
        break;
    case MapNodeType::BOSS:
        outcome.goldGranted = rewardRng.range(80, 100) + 20 * extraChapters;
        if (_graph.chapter == kChapterCount) outcome.nextState = GameState::GAME_OVER;
        outcome.bossDefeated = true;
        break;
    default:
        break;
    }

    for (auto& player : run.players) {
        const int cap = (std::numeric_limits<int>::max)() - outcome.goldGranted;
        player.money = std::min(player.money, cap) + outcome.goldGranted;
    }
    _progress.currentNodeResolved = true;
    _progress.bossDefeated = outcome.bossDefeated;
    return outcome;
}

bool DungeonMap::restoreProgress(int currentNodeId, bool currentNodeResolved, bool bossDefeated,
                                 const std::vector<int>& visitedNodeIds)
{
    if (visitedNodeIds.empty()) {
        if (currentNodeId != -1 || !currentNodeResolved || bossDefeated) return false;
    } else {
        const auto* previous = _graph.findNode(visitedNodeIds.front());
        if (!previous || previous->row != 0 || visitedNodeIds.back() != currentNodeId) return false;

        for (std::size_t i = 1; i < visitedNodeIds.size(); ++i) {
            const auto* node = _graph.findNode(visitedNodeIds[i]);
            if (!node || !std::binary_search(previous->nextIds.begin(), previous->nextIds.end(), node->id)) {
                return false;
            }
            previous = node;
        }

        // 只有已结算的 Boss 节点代表本章完成，两个方向都要校验。
        const bool isBossNode = currentNodeId == _graph.bossNodeId;
        const bool expectedBossDefeated = isBossNode && currentNodeResolved;
        if (bossDefeated != expectedBossDefeated) return false;

        // 路径末尾就是当前节点。休息处需要等待玩家选择。
        if (!currentNodeResolved && previous->type != MapNodeType::REST && !isBattleNode(previous->type)) return false;
    }

    MapProgress progress;
    progress.currentNodeId = currentNodeId;
    progress.currentNodeResolved = currentNodeResolved;
    progress.bossDefeated = bossDefeated;
    progress.visitedNodeIds = visitedNodeIds;
    _progress = std::move(progress);
    return true;
}
