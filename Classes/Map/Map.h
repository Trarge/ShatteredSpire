// Map.h —— 冒险地图的数据与规则
//
// 用法（UI 侧）：
//   1. 绘图：从 run.map.graph().nodes 读取行、列、类型和 nextIds，按
//      run.map.availableNextNodeIds() 启用可点击节点，isVisited(id) 标记走过的路。
//   2. 点选：auto outcome = run.enterMapNode(id)。accepted 时按 nextState 跳转，
//      用 healedPerPlayer 和 grantedRelics 显示休息或宝箱的即时结算。
//   3. 刷怪：进入战斗后读 run.map.buildCurrentEncounter()，用其中的
//      enemyIds、hpMultiplier、encounterSeed 初始化这场战斗。
//   4. 战后：胜利时调用 run.completeCurrentMapNode()，用返回值显示每人金币、
//      遗物和本章 Boss 状态。通过非最终章时，完成选牌后调用 run.advanceChapter()。
#ifndef MAP_H
#define MAP_H

#include <cstdint>
#include <string>
#include <vector>

#include "Core/GameState.h"
#include "Relic/RelicInstance.h"

struct RunState;

enum class MapNodeType
{
    MONSTER,
    ELITE,
    REST,
    TREASURE,
    BOSS,
    SHOP,
    EVENT
};

constexpr int kChapterCount = 3;

struct MapConfig
{
    int totalRows = 8;
    int totalCols = 5;
    int pathCount = 3;
    int chapter = 1;
    bool multiplayer = false;
};

struct MapNode
{
    int id = -1;
    int row = 0;
    int col = 0;
    MapNodeType type = MapNodeType::MONSTER;
    std::uint32_t encounterSeed = 0;
    std::vector<int> nextIds;
};

struct MapGraph
{
    bool multiplayer = false;
    int chapter = 1;
    std::uint32_t seed = 0;
    int totalRows = 0;
    int totalCols = 0;
    int bossNodeId = -1;
    std::vector<MapNode> nodes;

    const MapNode* findNode(int nodeId) const;
    std::vector<int> nodesInRow(int row) const;
};

struct MapProgress
{
    int currentNodeId = -1;
    bool currentNodeResolved = true;
    bool bossDefeated = false;
    std::vector<int> visitedNodeIds;
};

struct MapEncounterSpec
{
    int nodeId = -1;
    MapNodeType type = MapNodeType::MONSTER;
    std::uint32_t encounterSeed = 0;
    std::vector<std::string> enemyIds;
    float hpMultiplier = 1.0f;
};

// 节点抽取和 RunState 的批量发放使用同一份奖励数据。
struct RelicReward
{
    std::uint32_t playerUid;
    RelicId relicId;
};

struct MapNodeOutcome
{
    bool accepted = false;
    int nodeId = -1;
    MapNodeType nodeType = MapNodeType::MONSTER;
    GameState nextState = GameState::MAP;
    bool bossDefeated = false;
    int goldGranted = 0;
    std::vector<int> healedPerPlayer;
    std::vector<RelicReward> grantedRelics;
};

class DungeonMap
{
public:
    void generate(std::uint32_t seed, const MapConfig& config = {});
    // 第一章沿用旧种子，后续章节仅依赖整局种子和章节号。
    bool generateChapter(std::uint32_t runSeed, int chapter, bool multiplayer = false);
    void reset();

    bool empty() const { return _graph.nodes.empty(); }
    const MapGraph& graph() const { return _graph; }
    const MapProgress& progress() const { return _progress; }
    const MapNode* currentNode() const;
    int currentFloor() const;
    bool isVisited(int nodeId) const;

    std::vector<int> availableNextNodeIds() const;
    bool canSelectNode(int nodeId) const;
    MapNodeOutcome enterNode(RunState& run, int nodeId);
    // Zero means heal. A positive ID identifies one permanent deck card.
    bool chooseRest(RunState& run, std::size_t slot, int nodeId, std::uint32_t cardUid);
    MapEncounterSpec buildCurrentEncounter() const;
    MapNodeOutcome completeCurrentNode(RunState& run);

    // 用同一份地图配置生成图后再还原进度。
    bool restoreProgress(int currentNodeId, bool currentNodeResolved, bool bossDefeated,
                         const std::vector<int>& visitedNodeIds);

private:
    MapGraph _graph;
    MapProgress _progress;
};

#endif // MAP_H
