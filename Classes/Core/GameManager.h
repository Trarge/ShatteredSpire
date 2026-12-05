#ifndef GAME_MANAGER_H
#define GAME_MANAGER_H

#include "GameState.h"
#include "Rng.h"
#include "RunState.h"
#include "Seed.h"
#include "Card/Deck.h"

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

    // 初始化进入菜单
    GameManager() : currentState(GameState::MENU) {}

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

        rng.reseed(seed);
        currentState = GameState::CHARACTER;
    }

    // 清空本局数据并回到主菜单。
    void returnToMenu() {
        runState = RunState();
        currentState = GameState::MENU;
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
};

#endif
