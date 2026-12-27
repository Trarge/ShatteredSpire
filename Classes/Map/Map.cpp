#include "Map/Map.h"

#include "Core/Rng.h"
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

bool DungeonMap::generateChapter(std::uint32_t runSeed, int chapter)
{
    if (chapter < 1 || chapter > kChapterCount) return false;
    static constexpr MapConfig chapters[kChapterCount] = {
        {8, 5, 3, 1}, {9, 6, 4, 2}, {10, 7, 5, 3}
    };
    const auto chapterSeed = runSeed ^ (0x9E3779B9u * static_cast<std::uint32_t>(chapter - 1));
    generate(chapterSeed, chapters[chapter - 1]);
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
        for (std::size_t i = 0; i < run.players.size(); ++i) {
            auto& player = run.players[i];
            if (player.hp <= 0 || player.hp >= player.maxHp) continue;
            const int amount = static_cast<int>(static_cast<std::int64_t>(player.maxHp) * 30 / 100);
            const int healed = std::min(player.maxHp - player.hp, std::max(1, amount));
            player.hp += healed;
            outcome.healedPerPlayer[i] = healed;
        }
    } else if (node.type == MapNodeType::TREASURE) {
        Rng nodeRng(node.encounterSeed ^ 0x54525352u);
        outcome.grantedRelics = grantNodeRelics(run, nodeRng, node.type);
    } else if (isBattleNode(node.type)) {
        outcome.nextState = GameState::BATTLE;
    }

    _progress.currentNodeId = nodeId;
    _progress.visitedNodeIds.push_back(nodeId);
    _progress.currentNodeResolved = outcome.nextState == GameState::MAP;
    run.floor = currentFloor();
    return outcome;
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
    const auto& pool = database.isLoaded() && !database.allIds().empty() ? database.allIds() : fallback;
    Rng rng(node->encounterSeed);

    const int extraChapters = _graph.chapter - 1;
    int count = 1;
    switch (node->type) {
    case MapNodeType::MONSTER:
        count = rng.range(1, 2);
        encounter.hpMultiplier = 1.0f + 0.1f * extraChapters;
        break;
    case MapNodeType::ELITE:
        count = 2;
        encounter.hpMultiplier = 1.35f + 0.15f * extraChapters;
        break;
    case MapNodeType::BOSS:
        encounter.hpMultiplier = 2.5f + 0.5f * extraChapters;
        break;
    default:
        break;
    }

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

        // 路径末尾就是当前节点。宝箱、休整等非战斗节点进入时已结算。
        if (!currentNodeResolved && !isBattleNode(previous->type)) return false;
    }

    MapProgress progress;
    progress.currentNodeId = currentNodeId;
    progress.currentNodeResolved = currentNodeResolved;
    progress.bossDefeated = bossDefeated;
    progress.visitedNodeIds = visitedNodeIds;
    _progress = std::move(progress);
    return true;
}
