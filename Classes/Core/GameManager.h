// 单机存档用法（省略路径时使用默认的 run_save.json）：
//   auto& game = GameManager::getInstance();
//   game.saveCurrentRun();                         // 节点结算后显式保存
//   if (game.hasSavedRun()) game.continueSavedRun(); // 续玩成功后进入地图
//   game.clearSavedRunOnRunEnd();                  // 仅单机战败或通关时自动清档
//   game.clearSavedRun();                          // 菜单确认放弃单机进度
#ifndef GAME_MANAGER_H
#define GAME_MANAGER_H

#include "GameState.h"
#include "Rng.h"
#include "RunState.h"
#include "Seed.h"
#include "Card/Deck.h"
#include "Card/CardDatabase.h"
#include "Character/CharacterDatabase.h"
#include "Core/CharacterSelect.h"
#include "Core/RunSave.h"
#include "Relic/RelicDatabase.h"
#include "Network/LanSession.h"
#include "Network/NetworkBattleBridge.h"

#include <cstdint>
#include <vector>
#include <string>
#include <utility>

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
    bool _startedInLan = false;  // 断线后仍需保护原有单机档。
    CharacterSelect _characterSelect;   // 角色选择状态（UI 只读/写入，不自己做规则）
    network::LanSession _lanSession;
    network::NetworkBattleBridge _networkBattleBridge;

    // 初始化进入菜单
    GameManager() : currentState(GameState::MENU) {}

    bool isLanSessionActive() const {
        const auto state = _lanSession.state();
        return state != network::SessionState::IDLE && state != network::SessionState::CLOSED;
    }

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

    // 存盘和续玩只接受同一种检查点，避免恢复到尚未结算的战斗。
    static bool validateSinglePlayerSaveState(const RunState& state, std::string* outError) {
        const char* reason = nullptr;
        if (state.players.size() != 1) reason = "单机存档必须恰好有一名玩家";
        else if (state.isDead()) reason = "玩家已阵亡，无法保存或续玩";
        else if (state.map.empty()) reason = "地图尚未生成，无法保存或续玩";
        else if (!state.map.progress().currentNodeResolved) reason = "当前节点尚未结算，无法保存或续玩";
        else if (state.isVictory()) reason = "本局已通关，无法保存或续玩";
        else if (state.map.progress().bossDefeated) reason = "请先领取章节奖励并进入下一章";

        if (!reason) return true;
        if (outError) *outError = reason;
        return false;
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

        _startedInLan = isLanSessionActive() || characterIds.size() > 1;
        runState.resetPlayers(characterIds, initialHp, seed);
        for (auto& p : runState.players) {
            p.deck = Deck::makeStartingDeck(p.characterId);   // 每人一副，每张牌独立 uid
            if (_startedInLan) {
                // 联机额外初始牌：玻璃球
                p.deck.push_back(CardDatabase::instance().makeInstance("glass_orb"));
            }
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
        if (_lanSession.state() == network::SessionState::IN_GAME
            && _lanSession.hasStartConfig())
        {
            _networkBattleBridge.beginCharacterSelection(_lanSession, playerCount);
        }
        else
        {
            _networkBattleBridge.reset();
        }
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

        _startedInLan = isLanSessionActive() || characterIds.size() > 1;
        runState.resetPlayersWithHp(characterIds, hps, seed);
        for (auto& p : runState.players) {
            p.deck = Deck::makeStartingDeck(p.characterId);   // 每人一副
            if (_startedInLan) {
                // 联机额外初始牌：玻璃球
                p.deck.push_back(CardDatabase::instance().makeInstance("glass_orb"));
            }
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

    // ---------------- 单机存档（仅在调用时读写磁盘） ----------------

    // 只检查文件是否存在，内容在续玩时校验。
    bool hasSavedRun(const std::string& path = "") const {
        return RunSave::hasSaveFile(path);
    }

    // 地图可据此跳过联机和未结算节点，避免误报磁盘错误。
    bool canSaveCurrentRun(std::string* outError = nullptr) const {
        if (_startedInLan || isLanSessionActive()) {
            if (outError) *outError = "联机模式下不支持单机存档";
            return false;
        }
        return validateSinglePlayerSaveState(runState, outError);
    }

    // 仅允许在单机节点间保存，校验失败时保留原存档。
    bool saveCurrentRun(const std::string& path = "", std::string* outError = nullptr) const {
        if (!canSaveCurrentRun(outError)) return false;
        return RunSave::saveToFile(runState, path, outError);
    }

    // 读取并校验临时数据，成功后才断开联机并切换到存档中的地图。
    bool continueSavedRun(const std::string& path = "", std::string* outError = nullptr) {
        auto& db = CharacterDatabase::instance();
        if (!db.isLoaded() && !db.load("data/characters/index.json")) {
            if (outError) *outError = "角色数据加载失败，无法续玩";
            return false;
        }

        RunState loaded;
        if (!RunSave::loadFromFile(loaded, path, outError, validateSinglePlayerSaveState)) return false;

        _lanSession.disconnect();
        _startedInLan = false;
        runState = std::move(loaded);
        rng.reseed(runState.seed);
        currentState = GameState::MAP;
        if (outError) outError->clear();
        return true;
    }

    // 战败和通关共用这个入口。联机局即使已经断开，也不能删除单机进度。
    bool clearSavedRunOnRunEnd(const std::string& path = "") const {
        if (_startedInLan || isLanSessionActive() || runState.players.size() != 1) return false;
        if (!runState.isDead() && !runState.isVictory()) return false;
        return clearSavedRun(path);
    }

    // 玩家在菜单确认放弃存档时调用，此时内存中可能没有进行中的游戏。
    bool clearSavedRun(const std::string& path = "") const {
        return RunSave::deleteSaveFile(path);
    }

    // 清空本局数据并回到主菜单。
    void returnToMenu() {
        _startedInLan = false;
        runState = RunState();
        currentState = GameState::MENU;
        _lanSession.disconnect();
        _networkBattleBridge.reset();
    }

    // 从地图/战斗/选角/结算返回主菜单时使用：先退出房间，再彻底断开连接。
    // 调用位置：MapScene 顶栏菜单、BattleScene 暂停/返回、CharacterSelectScene
    // 返回键、GameoverScene 继续按钮。缺少这一步会让大厅仍认为本地在 IN_GAME。
    void leaveGameToMenu() {
        const auto state = _lanSession.state();
        if (state != network::SessionState::IDLE
            && state != network::SessionState::CLOSED)
        {
            if (!_lanSession.room().roomCode.empty())
            {
                // 房主离开会关闭整个房间；普通成员在已开局阶段只断开连接，
                // 保留 token 让 Node 的宽限期结束后仍可用同一房间码恢复。
                if (_lanSession.localPlayerId() == 0)
                {
                    std::string error;
                    _lanSession.leaveRoom(error);
                }
            }
        }
        returnToMenu();
    }

    RunState& getRunState() {
        return runState;
    }

    const RunState& getRunState() const {
        return runState;
    }

    // 联机时 RunState::players 的下标就是角色选择槽位，不能总看成 0 号玩家。
    std::size_t localPlayerIndex() const {
        const int slot = _characterSelect.localIndex();
        return (slot >= 0 && static_cast<std::size_t>(slot) < runState.players.size())
            ? static_cast<std::size_t>(slot) : 0;
    }

    PlayerRunState& localRunPlayer() {
        return runState.at(localPlayerIndex());
    }

    const PlayerRunState& localRunPlayer() const {
        return runState.at(localPlayerIndex());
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

    network::NetworkBattleBridge& networkBattleBridge()
    {
        return _networkBattleBridge;
    }

    const network::NetworkBattleBridge& networkBattleBridge() const
    {
        return _networkBattleBridge;
    }
};

#endif
