#ifndef RUNSTATE_H
#define RUNSTATE_H

#include <algorithm>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Card/CardInstance.h"
#include "Map/Map.h"
#include "Relic/RelicInstance.h"

// ---------------------------------------------------------------
// 单个玩家在整个 run 中的数据（不含一关之内的临时状态，如力量/格挡）
// ---------------------------------------------------------------
struct PlayerRunState
{
    std::uint32_t uid = 0;                 // 玩家唯一编号（同一角色可被多人选）
    std::string characterId = "ironclad";
    int maxHp = 0;
    int hp    = 0;
    int money = 0;

    std::vector<CardInstance> deck;        // 这个玩家的牌组（每人一副）
    std::vector<RelicInstance> relics;

    bool restPending = false;
    int restHealAmount() const {
        if (hp <= 0 || hp >= maxHp) return 0;
        return std::min(maxHp - hp, std::max(1, static_cast<int>(std::int64_t(maxHp) * 30 / 100)));
    }

    bool hasRelic(const RelicId& id) const;

    bool isDead() const { return maxHp > 0 && hp <= 0; }
};

enum class RelicRewardResult
{
    GRANTED,
    UNKNOWN_PLAYER,
    UNKNOWN_RELIC,
    ALREADY_OWNED,
    DUPLICATE_IN_BATCH
};

// ---------------------------------------------------------------
// 整局数据：多人 => 多个 PlayerRunState
// ---------------------------------------------------------------
struct RunState
{
    std::vector<PlayerRunState> players;
    int floor = 0;
    std::uint32_t seed = 0;
    DungeonMap map;

    // 卡牌永久成长：key = CardInstance::uid，value = 累加值（跨战斗保留，换 run 清空）
    std::unordered_map<std::uint32_t, int> cardBonus;

    // 单人开局（兼容旧调用）
    void reset(const std::string& newCharacterId, int initialHp, std::uint32_t newseed)
    {
        resetPlayers(std::vector<std::string>{ newCharacterId }, initialHp, newseed);
    }

    // 多人开局：每人血量可不同（角色选择用，角色最大生命不同）
    void resetPlayersWithHp(const std::vector<std::string>& characterIds,
                            const std::vector<int>& maxHps,
                            std::uint32_t newseed)
    {
        players.clear();
        cardBonus.clear();
        players.reserve(characterIds.size());
        std::uint32_t nextUid = 1;
        for (std::size_t i = 0; i < characterIds.size(); ++i) {
            PlayerRunState p;
            p.uid         = nextUid++;
            p.characterId = characterIds[i];
            const int hp  = (i < maxHps.size() && maxHps[i] > 0) ? maxHps[i] : 80;
            p.maxHp = p.hp = hp;
            players.push_back(std::move(p));
        }
        floor = 1;
        seed  = newseed;
        map.generateChapter(seed, 1, players.size() > 1);
    }

    // 多人开局：每人一个角色 id
    void resetPlayers(const std::vector<std::string>& characterIds,
                      int initialHp,
                      std::uint32_t newseed)
    {
        std::vector<int> hps(characterIds.size(), initialHp);
        resetPlayersWithHp(characterIds, hps, newseed);
    }

    // 传入同一次奖励的全部发放项。校验失败时，所有玩家的遗物保持原样。
    RelicRewardResult grantRelicRewards(const std::vector<RelicReward>& rewards);

    std::vector<RelicId> allOwnedRelicIds() const;

    MapNodeOutcome enterMapNode(int nodeId);
    MapNodeOutcome completeCurrentMapNode();

    // 章节号与图一起保存。Boss 奖励处理完毕后才能换图，floor 表示章内层数。
    int currentChapter() const { return map.graph().chapter; }
    bool isVictory() const { return currentChapter() == kChapterCount && map.progress().bossDefeated; }
    bool advanceChapter();

    std::size_t playerCount() const { return players.size(); }

    // 全队总血量（结算/UI 汇总用）
    int totalHp() const
    {
        int sum = 0;
        for (const auto& p : players) sum += p.hp;
        return sum;
    }

    // 全员倒下才算死（空表视为未死，避免开局判断误伤）
    bool isDead() const
    {
        if (players.empty()) return false;
        for (const auto& p : players) {
            if (!p.isDead()) return false;
        }
        return true;
    }

    // 直接查看玩家名称与血量
    PlayerRunState& at(std::size_t i)
    {
        static PlayerRunState dummy;
        return (i < players.size()) ? players[i] : dummy;
    }

    const PlayerRunState& at(std::size_t i) const
    {
        static const PlayerRunState dummy;
        return (i < players.size()) ? players[i] : dummy;
    }

    // 本地玩家（联机时由服务器指定；单机 = 0）
    PlayerRunState& local() { return at(0); }
    const PlayerRunState& local() const { return at(0); }

    // TODO: 其他玩家加入房间时加入player列表，并分配index



};

#endif // RUNSTATE_H