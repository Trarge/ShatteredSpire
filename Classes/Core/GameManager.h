#ifndef GAME_MANAGER_H
#define GAME_MANAGER_H

#include "GameState.h"
#include "Rng.h"
#include "RunState.h"
#include "Seed.h"
#include "Card/Deck.h"
#include "Character/CharacterDatabase.h"
#include "Core/CharacterSelect.h"
#include "Relic/RelicDatabase.h"
#include "Network/LanSession.h"

#include <cstdint>
#include <vector>
#include <string>

/**
 * @brief 全局唯一的游戏会话入口。
 *
 * 只管两件事：
 *   1. 当前屏幕状态（GameState）；
 *   2. 当前这一局的数据（RunState）。
 */
class GameManager {
private:
    GameState currentState;
    RunState runState;
    Rng rng;
    CharacterSelect _characterSelect;   // 角色选择状态（UI 只读/写入，不自己做规则）
    network::LanSession _lanSession;

    // 初始化进入菜单
    GameManager() : currentState(GameState::MENU) {}

    void grantStarterRelics() {
        const auto& database = RelicDatabase::instance();
        std::vector<RelicReward> rewards;
        rewards.reserve(runState.players.size());
        for (const auto& player : runState.players) {
            const auto id = database.starterForCharacter(player.characterId);
            if (!id.empty()) rewards.push_back({player.uid, id});
        }
        runState.grantRelicRewards(rewards);
    }

public:
    // 直接获取游戏状态
    static GameManager& getInstance() {
        static GameManager instance;
        return instance;
    }

    void setState(GameState state) {
        currentState = state;
    }

    GameState getState() const {
        return currentState;
    }

    /**
     * @brief 开一局：确定种子、重置本局数据，并进入角色选择。
     *
     * @param seed        0 表示自动生成；非 0 表示固定种子（用于复现某一局）。
     * @param characterId 暂时给默认角色，等 Character 模块就绪后从角色定义取。
     * @param initialHp   暂时给默认血量，同上。
     */
    void startNewRun(std::uint32_t seed = 0,
                     const std::string& characterId = "ironclad",
                     int initialHp = 80) {
        startNewRunMulti(seed, std::vector<std::string>{ characterId }, initialHp);
    }

    /**
     * @brief 多人开局：每个角色各自一副初始牌组。
     * @param characterIds 联机时由服务器/房主确定，顺序即回合顺序。
     */
    void startNewRunMulti(std::uint32_t seed,
                          const std::vector<std::string>& characterIds,
                          int initialHp = 80) {
        if (seed == 0) seed = generateSeed();
        if (characterIds.empty()) return;

        runState.resetPlayers(characterIds, initialHp, seed);
        for (auto& p : runState.players) {
            p.deck = Deck::makeStartingDeck(p.characterId);   // 每人一副，每张牌独立 uid
        }
        grantStarterRelics();

        rng.reseed(seed);
        currentState = GameState::CHARACTER;
    }

    // ---------------- 角色选择（逻辑层，UI 只负责显示/点击） ----------------

    CharacterSelect& characterSelect() { return _characterSelect; }
    const CharacterSelect& characterSelect() const { return _characterSelect; }

    // 进入角色选择：playerCount 个槽位，localIndex = 本地玩家槽位
    // 允许多人选同一个角色（重复角色是正常玩法）
    void beginCharacterSelection(int playerCount, int localIndex = 0) {
        auto& db = CharacterDatabase::instance();
        if (!db.isLoaded()) db.load("data/characters/index.json");
        _characterSelect.reset(playerCount, localIndex, /*allowDuplicates=*/true);
        currentState = GameState::CHARACTER;
    }

    // 按角色 id 列表直接开局（每人血量取角色表），成功后进入地图
    bool startRunWithCharacterIds(std::uint32_t seed, const std::vector<std::string>& characterIds) {
        if (characterIds.empty()) return false;

        auto& db = CharacterDatabase::instance();
        if (!db.isLoaded()) db.load("data/characters/index.json");
        if (seed == 0) seed = generateSeed();

        std::vector<int> hps;
        hps.reserve(characterIds.size());
        for (const auto& id : characterIds) {
            const CharacterDef* d = db.find(id);
            hps.push_back(d ? d->maxHp : 80);
        }

        runState.resetPlayersWithHp(characterIds, hps, seed);
        for (auto& p : runState.players) {
            p.deck = Deck::makeStartingDeck(p.characterId);   // 每人一副
        }
        grantStarterRelics();

        rng.reseed(seed);
        currentState = GameState::MAP;
        return true;
    }

    // 确认角色选择 -> 开局；没选完返回 false（UI 用这个控制「开始」按钮）
    bool confirmCharacterSelection(std::uint32_t seed = 0) {
        if (!_characterSelect.isComplete()) return false;
        return startRunWithCharacterIds(seed, _characterSelect.buildCharacterIds());
    }

    // 清空本局数据并回到主菜单。
    void returnToMenu() {
        runState = RunState();
        currentState = GameState::MENU;
        _lanSession.disconnect();
    }

    RunState& getRunState() {
        return runState;
    }

    const RunState& getRunState() const {
        return runState;
    }

    // 洗牌、奖励、敌人意图都从这里取随机数。
    Rng& getRng() {
        return rng;
    }

    network::LanSession& lanSession()
    {
        return _lanSession;
    }

    const network::LanSession& lanSession() const
    {
        return _lanSession;
    }
};

#endif
