#include "Map/MapGenerator.h"

#include "Core/Rng.h"

#include <algorithm>
#include <map>
#include <utility>

namespace {

struct RoutePoint
{
    int id = -1;
    std::vector<int> nextCols;
};

using RouteRow = std::map<int, RoutePoint>;

bool hasEdge(const RouteRow& row, int from, int to)
{
    const auto point = row.find(from);
    if (point == row.end()) return false;
    const auto& next = point->second.nextCols;
    return std::find(next.begin(), next.end(), to) != next.end();
}

int chooseNextColumn(const RouteRow& row, int col, int cols, Rng& rng)
{
    std::vector<int> candidates;
    for (int next = std::max(0, col - 1); next <= std::min(cols - 1, col + 1); ++next) {
        // 相邻两列同时交换位置时才会交叉。直线始终可走。
        if (next != col && hasEdge(row, next, col)) continue;
        candidates.push_back(next);
    }
    return candidates[rng.range(0, static_cast<int>(candidates.size()) - 1)];
}

MapNodeType chooseNodeType(int row, int rows, int chapter, Rng& rng)
{
    if (row == 0) return MapNodeType::MONSTER;
    if (row == rows / 2 - 1) return MapNodeType::TREASURE;
    if (row == rows - 2) return MapNodeType::REST;
    if (row == rows - 1) return MapNodeType::BOSS;

    const int roll = rng.range(1, 100);
    if (row == 1) return roll <= 75 ? MapNodeType::MONSTER : MapNodeType::REST;
    // 普通随机行的精英占比依次为 25%、35%、45%，保留休整概率。
    if (roll <= 55 - 10 * (chapter - 1)) return MapNodeType::MONSTER;
    return roll <= 80 ? MapNodeType::ELITE : MapNodeType::REST;
}

} // namespace

MapGraph MapGenerator::generate(std::uint32_t runSeed, const MapConfig& config)
{
    MapGraph graph;
    graph.seed = runSeed;
    graph.chapter = std::max(1, std::min(kChapterCount, config.chapter));
    graph.totalRows = std::max(4, config.totalRows);
    graph.totalCols = std::max(3, config.totalCols);
    const int pathCount = std::max(2, config.pathCount);
    const int bossRow = graph.totalRows - 1;
    const int bossCol = graph.totalCols / 2;
    Rng mapRng((runSeed == 0 ? 1u : runSeed) ^ 0x4D415031u);
    std::vector<RouteRow> rows(graph.totalRows);

    const int first = mapRng.range(0, graph.totalCols - 1);
    const int secondRoll = mapRng.range(0, graph.totalCols - 2);
    const int second = secondRoll < first ? secondRoll : secondRoll + 1;
    for (int path = 0; path < pathCount; ++path) {
        int col = first;
        if (path == 1) col = second;
        if (path >= 2) col = mapRng.range(0, graph.totalCols - 1);

        for (int row = 0; row < bossRow - 1; ++row) {
            auto& points = rows[row];
            const int next = chooseNextColumn(points, col, graph.totalCols, mapRng);
            auto& edges = points[col].nextCols;
            if (std::find(edges.begin(), edges.end(), next) == edges.end()) edges.push_back(next);
            col = next;
        }
        rows[bossRow - 1][col].nextCols = {bossCol};
    }
    rows[bossRow][bossCol];

    for (int row = 0; row <= bossRow; ++row) {
        for (auto& point : rows[row]) {
            MapNode node;
            node.id = static_cast<int>(graph.nodes.size());
            node.row = row;
            node.col = point.first;
            node.type = chooseNodeType(row, graph.totalRows, graph.chapter, mapRng);
            do {
                node.encounterSeed = mapRng.nextUInt();
            } while (node.encounterSeed == 0);
            point.second.id = node.id;
            if (node.type == MapNodeType::BOSS) graph.bossNodeId = node.id;
            graph.nodes.push_back(std::move(node));
        }
    }

    for (int row = 0; row < bossRow; ++row) {
        for (auto& point : rows[row]) {
            auto& cols = point.second.nextCols;
            std::sort(cols.begin(), cols.end());
            auto& node = graph.nodes[point.second.id];
            for (const int col : cols) {
                node.nextIds.push_back(rows[row + 1].at(col).id);
            }
        }
    }
    return graph;
}
