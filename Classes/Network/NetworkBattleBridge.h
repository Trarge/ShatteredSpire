#pragma once

// ============================================================================
// NetworkBattleBridge.h
//
// 把 GAME_MESSAGE/GAME_MESSAGE_TO 中的 JSON 与联机流程连接起来。
//
// 职责：
//   1. 角色选择：成员只提交自己的选择；房主保存全队状态并广播。
//   2. 地图：只有房主执行 RunState::enterMapNode，并同步最新 RunState。
//   3. 战斗：成员只发送 PLAY_CARD / END_TURN；房主调用 Battle 执行，
//      再广播事件、公开快照和 RunState。
//   4. 成员只应用房主快照，不自行结算卡牌，避免两套规则结果分叉。
//
// 所有玩家手牌本来就是公开信息，所以快照包含每名玩家的手牌。
// GAME_MESSAGE_TO 继续用于向单个玩家返回 ACTION_REJECTED。
// ============================================================================

#include "Battle/Battle.h"
#include "Network/NetworkTypes.h"

#include "json/document.h"

#include <cstdint>
#include <string>
#include <vector>

namespace network {

class LanSession;

class NetworkBattleBridge final
{
public:
    enum class Stage
    {
        NONE,
        CHARACTER_SELECT,
        MAP,
        REWARD,
        BATTLE
    };

    enum class CommandResult
    {
        EXECUTED,   // 房主已执行
        SUBMITTED,  // 普通成员已发送，等待房主结果
        REJECTED
    };

    struct CharacterSlot
    {
        std::uint8_t playerId = kInvalidPlayerId;
        std::string name;
        std::string characterId;
        bool ready = false;
        bool connected = true;
    };

    NetworkBattleBridge() = default;

    // 清空阶段、槽位、暂存消息和脏标记；由 GameManager 在退出/重开联机时调用。
    void reset();

    // 大厅收到 START 后调用；槽位顺序来自大厅的 room.players。
    void beginCharacterSelection(LanSession& session, int playerCount);

    // ---- 各场景每帧调用的网络泵 ----
    // 场景只负责调用对应 poll；从 LanSession 取事件、解析 JSON、更新状态
    // 都由 Bridge 完成。pollBattle 会把房主快照写入传入的 Battle 镜像。
    void pollCharacterSelection(LanSession& session);
    void enterMapScene(LanSession& session, RunState& run);
    void pollMap(LanSession& session, RunState& run);
    void enterRewardScene(LanSession& session);
    void pollReward(LanSession& session, RunState& run);
    void pollBattle(LanSession& session, RunState& run, Battle& battle);

    // ---- 界面命令入口 ----
    // 成员发送请求并返回 SUBMITTED；房主直接执行权威逻辑并返回 EXECUTED。
    // 调用位置分别是 CharacterSelectScene / RewardScene / BattleScene。
    CommandResult selectCharacter(LanSession& session, const std::string& characterId);
    CommandResult setCharacterReady(LanSession& session, bool ready);
    bool takeRunStart(std::uint32_t& seed, std::vector<std::string>& characters);

    // 房主会真正选节点；成员只发送请求，返回值不表示节点已经执行。
    bool requestRest(LanSession& session, RunState& run, int nodeId, std::uint32_t cardUid);
    bool requestMapNode(LanSession& session, RunState& run, int nodeId);
    bool takeMapOutcome(MapNodeOutcome& outcome);
    bool takeRunStateRefresh();

    // 章末先确认个人奖励。房主等在线玩家都确认后统一换图或通关。
    bool finishChapterRewards(LanSession& session, const RunState& run);
    bool takeChapterExit();

    CommandResult chooseRewardCard(LanSession& session,
                                   RunState& run,
                                   const std::string& cardId,
                                   bool upgraded);

    CommandResult requestPlayCard(LanSession& session,
                                  RunState& run,
                                  Battle& battle,
                                  int handIndex,
                                  int targetIndex);
    CommandResult requestEndTurn(LanSession& session,
                                 RunState& run,
                                 Battle& battle);

    // 重连客户端在大厅收到房主 RESUME_STATE 后调用：
    // 还原 RunState/待应用战斗快照，并由 outStage 告诉场景应进入 MAP 还是 BATTLE。
    bool restoreResumedState(LanSession& session,
                             RunState& run,
                             const std::string& payloadJson,
                             std::string& outStage);

    // ---- 场景取走 Bridge 生成的 UI 通知 ----
    // takeBattleRefresh：客户端快照已覆盖，BattleScene 需要 refreshHud()；
    // takeVisualEvents：取出本次结果的事件副本用于动画；
    // takeNotice：取出拒绝/连接提示并显示到状态栏。
    bool takeBattleRefresh();
    std::vector<BattleEvent> takeVisualEvents();
    bool takeNotice(std::string& notice);

    // 只读状态查询：界面根据这些值显示按钮、阶段和等待状态，不直接改协议状态。
    bool active() const { return _stage != Stage::NONE; }
    bool isHost() const { return _localPlayerId == 0; }
    Stage stage() const { return _stage; }
    std::uint8_t localPlayerId() const { return _localPlayerId; }
    int localSlot() const { return _localSlot; }
    bool battleReady() const { return isHost() || _battleReady; }
    bool waitingForResult() const { return _waitingForResult; }
    const std::string& lastError() const { return _lastError; }
    const std::vector<CharacterSlot>& characterSlots() const { return _characterSlots; }
    bool localReady() const;
    std::string localCharacterId() const;

private:
    // 所有 poll 最终调用 handleGameMessage；它根据 action 分派到下面三个处理器。
    void handleGameMessage(LanSession& session,
                           const NetworkMessage& message,
                           RunState* run,
                           Battle* battle);
    void handleCharacterMessage(LanSession& session,
                                const rapidjson::Value& root,
                                const NetworkMessage& message);
    void handleMapMessage(LanSession& session,
                          const NetworkMessage& message,
                          const rapidjson::Value& root,
                          RunState& run);
    void handleBattleMessage(LanSession& session,
                             const rapidjson::Value& root,
                             RunState& run,
                             Battle* battle,
                             const NetworkMessage& message);

    // playerId 是网络编号，slot 是 Battle/RunState 的下标；房间缺号时两者不等。
    int slotOfPlayer(std::uint8_t playerId) const;
    std::uint8_t playerOfSlot(int slot) const;
    CharacterSlot* localSlotState();
    const CharacterSlot* localSlotState() const;

    // 发送与广播工具：sendPayload 走 GAME_MESSAGE，sendToPlayer 走定向消息。
    bool sendPayload(LanSession& session, const std::string& payload);
    bool sendToPlayer(LanSession& session,
                      std::uint8_t playerId,
                      const std::string& payload);
    void broadcastCharacterState(LanSession& session);
    bool broadcastRunState(LanSession& session,
                           const RunState& run,
                           const MapNodeOutcome* outcome = nullptr,
                           const char* reason = "RUN_SYNC");
    void broadcastBattleState(LanSession& session,
                              const RunState& run,
                              Battle& battle,
                              const char* action,
                              std::uint32_t sequence = 0,
                              const std::vector<BattleEvent>* events = nullptr);
    void rejectCommand(LanSession& session,
                       std::uint8_t playerId,
                       const char* action,
                       std::uint32_t sequence,
                       const char* reason);
    void tryCompleteCharacterSelection(LanSession& session);
    void setNotice(const std::string& message);
    void syncConnectionState(LanSession& session,
                             std::vector<std::uint8_t>& newlyConnected,
                             std::vector<std::uint8_t>& newlyDisconnected);
    bool isSlotConnected(std::size_t slot) const;
    bool autoSkipDisconnectedTurns(Battle& battle);
    void sendResumeState(LanSession& session,
                         std::uint8_t targetPlayerId,
                         RunState* run,
                         Battle* battle);

    Stage _stage = Stage::NONE;
    std::uint8_t _localPlayerId = kInvalidPlayerId;
    int _localSlot = 0;
    bool _hostCharacterStateSent = false;
    bool _hostMapStateSent = false;
    bool _battleAnnounced = false;
    bool _battleReady = false;
    bool _waitingForResult = false;
    bool _runStartPending = false;
    bool _mapOutcomePending = false;
    bool _runStateDirty = false;
    bool _battleDirty = false;

    std::uint32_t _runSeed = 0;
    std::vector<std::string> _runCharacters;
    std::vector<CharacterSlot> _characterSlots;
    MapNodeOutcome _pendingMapOutcome;

    std::uint32_t _nextSequence = 1;
    std::uint32_t _lastAcceptedSequence[kMaxPlayers] = {};
    std::uint32_t _lastSubmittedSequence = 0;
    bool _rewardPicked[kMaxPlayers] = {};
    bool _chapterReady[kMaxPlayers] = {};
    bool _chapterExitPending = false;

    std::vector<NetworkMessage> _deferredMessages;
    std::string _resumeBattleSnapshotJson;
    std::vector<BattleEvent> _visualEvents;
    std::string _notice;
    std::string _lastError;
};

} // namespace network
