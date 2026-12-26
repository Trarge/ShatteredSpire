#pragma once

#include "Network/NetworkTypes.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace network {

class WebSocketTransport;

class LanSession final
{
public:
    LanSession();
    ~LanSession();

    LanSession(const LanSession&) = delete;
    LanSession& operator=(const LanSession&) = delete;

    bool connect(const std::string& serverUrl,const std::string& playerName,std::string& error);

    void disconnect();

    bool createRoom(std::string& error);
    bool joinRoom(const std::string& roomCode, std::string& error);
    bool setReady(bool ready, std::string& error);
    bool requestStart(std::string& error);
    bool leaveRoom(std::string& error);

    bool sendGameMessage(
        const NetworkMessage& message,
        std::string& error);

    std::vector<NetworkEvent> takeEvents();
    void requeueEvents(std::vector<NetworkEvent> events);

    SessionState state() const;
    std::uint8_t localPlayerId() const;
    const RoomSnapshot& room() const;
    const BattleStartConfig& startConfig() const;
    bool hasStartConfig() const;
    bool wasResumed() const;
    const std::string& reconnectRoomCode() const;

private:
    void onTransportOpen();
    void onTransportMessage(const std::string& text);
    void onTransportClose();
    void onTransportError(const std::string& error);

    void handleMessage(const NetworkMessage& message);
    void handleRoomCreated(const NetworkMessage& message);
    void handleJoinedRoom(const NetworkMessage& message);
    void handleRoomState(const NetworkMessage& message);
    void handleStart(const NetworkMessage& message);
    void handleReject(const NetworkMessage& message);

    bool sendMessage(
        const NetworkMessage& message,
        std::string& error);

    void pushEvent(
        NetworkEventType type,
        const NetworkMessage& message,
        const std::string& detail = "");

    void saveReconnectInfo(const std::string& roomCode,
                           const std::string& token);
    void clearReconnectInfo();

    std::unique_ptr<WebSocketTransport> _transport;

    SessionState _state = SessionState::IDLE;
    std::string _playerName;

    RoomSnapshot _room;
    std::uint8_t _localPlayerId = kInvalidPlayerId;

    BattleStartConfig _startConfig;
    bool _hasStartConfig = false;

    // 断线恢复凭证：disconnect() 不清空，只有明确 leaveRoom() 才删除。
    // 同时写入 UserDefault，程序关闭重开后仍能用同一 token 接回原槽位。
    std::string _reconnectRoomCode;
    std::string _reconnectToken;
    bool _resumedSession = false;

    std::vector<NetworkEvent> _events;
};

} // namespace network

