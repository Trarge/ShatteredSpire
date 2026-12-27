#include "Core/RunState.h"
#include "Relic/RelicDatabase.h"
#include "Relic/RelicSystem.h"

#include <unordered_set>

bool PlayerRunState::hasRelic(const RelicId& id) const
{
    return std::any_of(relics.begin(), relics.end(), [&id](const RelicInstance& relic) {
        return relic.defId == id;
        });
}

MapNodeOutcome RunState::enterMapNode(int nodeId)
{
    return map.enterNode(*this, nodeId);
}

MapNodeOutcome RunState::completeCurrentMapNode()
{
    return map.completeCurrentNode(*this);
}

bool RunState::advanceChapter()
{
    if (players.empty() || isDead() || !map.progress().bossDefeated || isVictory()) return false;
    if (!map.generateChapter(seed, currentChapter() + 1, players.size() > 1)) return false;
    floor = 1;
    return true;
}

std::vector<RelicId> RunState::allOwnedRelicIds() const
{
    std::vector<RelicId> ids;
    std::unordered_set<RelicId> seen;
    for (const auto& player : players) {
        for (const auto& relic : player.relics) {
            if (seen.insert(relic.defId).second) ids.push_back(relic.defId);
        }
    }
    return ids;
}

RelicRewardResult RunState::grantRelicRewards(const std::vector<RelicReward>& rewards)
{
    struct PendingReward
    {
        std::size_t playerIndex;
        RelicInstance relic;
    };

    std::vector<PendingReward> pending;
    pending.reserve(rewards.size());
    std::vector<std::size_t> additions(players.size(), 0);
    std::vector<std::unordered_set<RelicId>> startersInBatch(players.size());
    std::unordered_set<RelicId> teamRelicsInBatch;
    const auto& database = RelicDatabase::instance();

    for (const auto& reward : rewards) {
        const auto player = std::find_if(players.begin(), players.end(), [&reward](const PlayerRunState& candidate) {
            return candidate.uid == reward.playerUid;
            });
        if (player == players.end()) return RelicRewardResult::UNKNOWN_PLAYER;
        const auto* def = database.find(reward.relicId);
        if (!def) return RelicRewardResult::UNKNOWN_RELIC;
        if (player->hasRelic(def->id)) return RelicRewardResult::ALREADY_OWNED;

        const auto index = static_cast<std::size_t>(player - players.begin());
        if (def->rarity == RelicRarity::STARTER) {
            if (!startersInBatch[index].insert(def->id).second) {
                return RelicRewardResult::DUPLICATE_IN_BATCH;
            }
        } else {
            const bool ownedByTeam = std::any_of(players.begin(), players.end(), [def](const PlayerRunState& member) {
                return member.hasRelic(def->id);
            });
            if (ownedByTeam) return RelicRewardResult::ALREADY_OWNED;
            if (!teamRelicsInBatch.insert(def->id).second) {
                return RelicRewardResult::DUPLICATE_IN_BATCH;
            }
        }
        pending.push_back({ index, database.makeInstance(def->id) });
        ++additions[index];
    }

    // 先为全部玩家预留空间，再提交遗物，避免分配失败造成部分发放。
    for (std::size_t index = 0; index < players.size(); ++index) {
        if (additions[index] > 0) {
            auto& relics = players[index].relics;
            relics.reserve(relics.size() + additions[index]);
        }
    }
    for (auto& reward : pending) {
        auto& player = players[reward.playerIndex];
        player.relics.push_back(std::move(reward.relic));
        RelicSystem::onPickup(player, player.relics.back());
    }
    return RelicRewardResult::GRANTED;
}
