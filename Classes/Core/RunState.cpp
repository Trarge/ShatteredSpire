#include "Core/RunState.h"
#include "Relic/RelicDatabase.h"

#include <unordered_set>

bool PlayerRunState::hasRelic(const RelicId& id) const
{
    return std::any_of(relics.begin(), relics.end(), [&id](const RelicInstance& relic) {
        return relic.defId == id;
        });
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
    std::unordered_set<RelicId> idsInBatch;

    for (const auto& reward : rewards) {
        const auto player = std::find_if(players.begin(), players.end(), [&reward](const PlayerRunState& candidate) {
            return candidate.uid == reward.playerUid;
            });
        if (player == players.end()) return RelicRewardResult::UNKNOWN_PLAYER;
        if (!findRelicDef(reward.relicId)) return RelicRewardResult::UNKNOWN_RELIC;
        if (player->hasRelic(reward.relicId)) return RelicRewardResult::ALREADY_OWNED;
        if (!idsInBatch.insert(reward.relicId).second) return RelicRewardResult::DUPLICATE_IN_BATCH;

        const auto index = static_cast<std::size_t>(player - players.begin());
        RelicInstance relic;
        relic.defId = reward.relicId;
        pending.push_back({ index, std::move(relic) });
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
        players[reward.playerIndex].relics.push_back(std::move(reward.relic));
    }
    return RelicRewardResult::GRANTED;
}
