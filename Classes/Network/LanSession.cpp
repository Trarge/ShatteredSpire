#include "Network/LanSession.h"

#include "Network/NetworkJsonCodec.h"
#include "Network/WebSocketTransport.h"

#include "base/CCUserDefault.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace network {
namespace {

constexpr const char* kReconnectRoomKey = "sp.network.reconnect.room";
constexpr const char* kReconnectTokenKey = "sp.network.reconnect.token";

std::string normalizeRoomCode(const std::string& code)
{
    std::string result = code;
    result.erase(std::remove_if(result.begin(), result.end(), [](unsigned char ch) {
        return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
    }), result.end());
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char ch) {
        return static_cast<char>(std::toupper(ch));
    });
    return result;
}

int parseInt(const std::string& text, int fallback = 0)
{
    try
    {
        return std::stoi(text);
    }
    catch (...)
    {
        return fallback;
    }
}

std::uint32_t parseUint32(
    const std::string& text,
    std::uint32_t fallback = 0)
{
    try
    {
        return static_cast<std::uint32_t>(std::stoul(text));
    }
    catch (...)
    {
        return fallback;
    }
}

std::uint8_t parsePlayerId(const std::string& text)
{
    const int value = parseInt(text, -1);

    if (value < 0 || value >= static_cast<int>(kMaxPlayers))
    {
        return kInvalidPlayerId;
    }

    return static_cast<std::uint8_t>(value);
}

} // namespace

LanSession::LanSession()
{
    auto* storage = cocos2d::UserDefault::getInstance();
    _reconnectRoomCode = storage->getStringForKey(kReconnectRoomKey, "");
    _reconnectToken = storage->getStringForKey(kReconnectTokenKey, "");
}

LanSession::~LanSession()
{
    disconnect();
}

bool LanSession::connect(const std::string& serverUrl,const std::string& playerName,std::string& error)
{
    disconnect();

    error.clear();
    _playerName = playerName;
    _state = SessionState::CONNECTING;

    _transport = std::make_unique<WebSocketTransport>();

    _transport->setHandlers(
        [this]()
        {
            onTransportOpen();
        },
        [this](const std::string& text)
        {
            onTransportMessage(text);
        },
        [this]()
        {
            onTransportClose();
        },
        [this](const std::string& message)
        {
            onTransportError(message);
        });

    if (!_transport->connect(serverUrl, error))      //主要用于排查连接流程是否启动
    {
        _transport.reset();
        _state = SessionState::CLOSED;
        return false;
    }

    return true;
}

void LanSession::disconnect()
{
    if (_transport)
    {
        _transport->setHandlers(
            nullptr,
            nullptr,
            nullptr,
            nullptr);

        _transport->disconnect();
        _transport.reset();
    }

    _state = SessionState::CLOSED;
    _room = RoomSnapshot();
    _localPlayerId = kInvalidPlayerId;
    _startConfig = BattleStartConfig();
    _hasStartConfig = false;
    _resumedSession = false;
    _events.clear();
    // 故意保留 _reconnectRoomCode / _reconnectToken：
    // 掉线、锁屏或从对局返回主菜单后，再次 JOIN_ROOM 可以接回原槽位。
}

bool LanSession::createRoom(std::string& error)
{
    NetworkMessage message;
    message.type = MessageType::CREATE_ROOM;
    message.fields = { _playerName };

    return sendMessage(message, error);
}

bool LanSession::joinRoom(
    const std::string& roomCode,
    std::string& error)
{
    NetworkMessage message;
    message.type = MessageType::JOIN_ROOM;
    message.fields = { roomCode, _playerName };
    if (!_reconnectToken.empty()
        && normalizeRoomCode(roomCode) == normalizeRoomCode(_reconnectRoomCode))
    {
        // Node 看到第三个字段后会用 token 查找断线槽位；普通新房客没有 token。
        message.fields.push_back(_reconnectToken);
    }

    return sendMessage(message, error);
}

bool LanSession::setReady(bool ready, std::string& error)
{
    NetworkMessage message;
    message.type = MessageType::READY;
    message.fields = { ready ? "1" : "0" };

    return sendMessage(message, error);
}

bool LanSession::requestStart(std::string& error)
{
    NetworkMessage message;
    message.type = MessageType::START_REQUEST;

    return sendMessage(message, error);
}

bool LanSession::leaveRoom(std::string& error)
{
    NetworkMessage message;
    message.type = MessageType::LEAVE;

    if (!sendMessage(message, error))
    {
        return false;
    }

    _room = RoomSnapshot();
    _localPlayerId = kInvalidPlayerId;
    _hasStartConfig = false;
    _state = SessionState::LOBBY;
    // 只有玩家明确点击“退出房间/返回大厅”才永久销毁重连资格。
    clearReconnectInfo();

    return true;
}

bool LanSession::sendGameMessage(
    const NetworkMessage& message,
    std::string& error)
{
    return sendMessage(message, error);
}

std::vector<NetworkEvent> LanSession::takeEvents()
{
    auto events = std::move(_events);
    _events.clear();
    return events;
}

void LanSession::requeueEvents(std::vector<NetworkEvent> events)
{
    if (events.empty())
    {
        return;
    }
    events.insert(
        events.end(),
        std::make_move_iterator(_events.begin()),
        std::make_move_iterator(_events.end()));
    _events = std::move(events);
}

SessionState LanSession::state() const
{
    return _state;
}

std::uint8_t LanSession::localPlayerId() const
{
    return _localPlayerId;
}

const RoomSnapshot& LanSession::room() const
{
    return _room;
}

const BattleStartConfig& LanSession::startConfig() const
{
    return _startConfig;
}

bool LanSession::hasStartConfig() const
{
    return _hasStartConfig;
}

bool LanSession::wasResumed() const
{
    return _resumedSession;
}

const std::string& LanSession::reconnectRoomCode() const
{
    return _reconnectRoomCode;
}

void LanSession::saveReconnectInfo(const std::string& roomCode,
                                   const std::string& token)
{
    if (roomCode.empty() || token.empty())
    {
        return;
    }
    _reconnectRoomCode = roomCode;
    _reconnectToken = token;
    auto* storage = cocos2d::UserDefault::getInstance();
    storage->setStringForKey(kReconnectRoomKey, roomCode);
    storage->setStringForKey(kReconnectTokenKey, token);
    storage->flush();
}

void LanSession::clearReconnectInfo()
{
    _reconnectRoomCode.clear();
    _reconnectToken.clear();
    auto* storage = cocos2d::UserDefault::getInstance();
    storage->deleteValueForKey(kReconnectRoomKey);
    storage->deleteValueForKey(kReconnectTokenKey);
    storage->flush();
}

void LanSession::onTransportOpen()
{
    _state = SessionState::HANDSHAKING;

    NetworkMessage hello;
    hello.type = MessageType::HELLO;
    hello.fields = { _playerName };

    std::string error;
    if (!sendMessage(hello, error))
    {
        pushEvent(
            NetworkEventType::NETWORK_ERROR,
            hello,
            error);
    }
}

void LanSession::onTransportMessage(const std::string& text)
{
    NetworkMessage message;
    std::string error;

    if (!NetworkJsonCodec::decode(text, message, error))
    {
        pushEvent(
            NetworkEventType::NETWORK_ERROR,
            message,
            error);
        return;
    }

    handleMessage(message);
}

void LanSession::onTransportClose()
{
    _state = SessionState::CLOSED;

    NetworkMessage message;
    pushEvent(
        NetworkEventType::CONNECTION_LOST,
        message,
        "WebSocket连接已关闭");
}

void LanSession::onTransportError(const std::string& error)
{
    _state = SessionState::CLOSED;

    NetworkMessage message;
    pushEvent(
        NetworkEventType::NETWORK_ERROR,
        message,
        error);
}

void LanSession::handleMessage(const NetworkMessage& message)
{
    switch (message.type)
    {
    case MessageType::WELCOME:
        _state = SessionState::LOBBY;
        break;

    case MessageType::ROOM_CREATED:
        handleRoomCreated(message);
        break;

    case MessageType::JOINED_ROOM:
        handleJoinedRoom(message);
        break;

    case MessageType::ROOM_STATE:
        handleRoomState(message);
        break;

    case MessageType::START:
        handleStart(message);
        break;

    case MessageType::REJECT:
        handleReject(message);
        break;

    case MessageType::LEFT_ROOM:
        _room = RoomSnapshot();
        _localPlayerId = kInvalidPlayerId;
        _hasStartConfig = false;
        _state = SessionState::LOBBY;
        break;

    case MessageType::GAME_MESSAGE:
    case MessageType::GAME_MESSAGE_TO:
        pushEvent(
            NetworkEventType::GAME_MESSAGE,
            message);
        break;

    default:
        break;
    }
}

void LanSession::handleRoomCreated(const NetworkMessage& message)
{
    if (message.fields.size() >= 2)
    {
        _room.roomCode = message.fields[0];
        _localPlayerId = parsePlayerId(message.fields[1]);
    }
    if (message.fields.size() >= 3)
    {
        saveReconnectInfo(message.fields[0], message.fields[2]);
    }

    _state = SessionState::LOBBY;
}

void LanSession::handleJoinedRoom(const NetworkMessage& message)
{
    if (message.fields.size() < 2)
    {
        pushEvent(
            NetworkEventType::NETWORK_ERROR,
            message,
            "JOINED_ROOM字段不足");
        return;
    }

    _room.roomCode = message.fields[0];
    _localPlayerId = parsePlayerId(message.fields[1]);

    if (_localPlayerId == kInvalidPlayerId)
    {
        pushEvent(
            NetworkEventType::NETWORK_ERROR,
            message,
            "JOINED_ROOM玩家编号无效");
        return;
    }

    if (message.fields.size() >= 3)
    {
        saveReconnectInfo(message.fields[0], message.fields[2]);
    }
    _resumedSession = message.fields.size() >= 4 && message.fields[3] == "1";

    _state = SessionState::LOBBY;
}

void LanSession::handleRoomState(const NetworkMessage& message)
{
    if (message.fields.size() < 5)
    {
        pushEvent(
            NetworkEventType::NETWORK_ERROR,
            message,
            "ROOM_STATE字段不足");
        return;
    }

    const int count = parseInt(message.fields[4], -1);

    if (count < 0
        || count > static_cast<int>(kMaxPlayers))
    {
        pushEvent(
            NetworkEventType::NETWORK_ERROR,
            message,
            "ROOM_STATE玩家数量无效");
        return;
    }

    const std::size_t playerCount =
        static_cast<std::size_t>(count);

    if (message.fields.size() < 5 + playerCount * 4)
    {
        pushEvent(
            NetworkEventType::NETWORK_ERROR,
            message,
            "ROOM_STATE玩家字段不足");
        return;
    }

    RoomSnapshot room;
    room.roomCode = message.fields[0];
    room.mode = message.fields[1] == "PVP"
        ? NetworkBattleMode::PVP
        : NetworkBattleMode::COOP_VS_CPU;
    room.gameStarted = message.fields[2] == "1";
    room.cpuStatMultiplier =
        static_cast<std::uint16_t>(
            std::max(1, parseInt(message.fields[3], 1)));

    std::size_t index = 5;

    for (std::size_t i = 0; i < playerCount; ++i)
    {
        PlayerSlot player;
        player.playerId = parsePlayerId(message.fields[index]);
        player.name = message.fields[index + 1];
        player.ready = message.fields[index + 2] == "1";
        player.connected = message.fields[index + 3] == "1";

        room.players.push_back(player);
        index += 4;
    }

    _room = std::move(room);

    if (_room.gameStarted)
    {
        _state = SessionState::IN_GAME;
    }

    pushEvent(
        NetworkEventType::ROOM_UPDATED,
        message);
}

void LanSession::handleStart(const NetworkMessage& message)
{
    if (message.fields.size() < 4)
    {
        pushEvent(
            NetworkEventType::NETWORK_ERROR,
            message,
            "START字段不足");
        return;
    }

    _startConfig.mode = message.fields[0] == "PVP"
        ? NetworkBattleMode::PVP
        : NetworkBattleMode::COOP_VS_CPU;
    _startConfig.seed = parseUint32(message.fields[1]);
    _startConfig.playerCount =
        static_cast<std::uint8_t>(
            std::max(0, parseInt(message.fields[2])));
    _startConfig.cpuStatMultiplier =
        static_cast<std::uint16_t>(
            std::max(1, parseInt(message.fields[3], 1)));

    _hasStartConfig = true;
    _state = SessionState::IN_GAME;

    pushEvent(
        NetworkEventType::GAME_STARTED,
        message);
}

void LanSession::handleReject(const NetworkMessage& message)
{
    std::string detail = "服务器拒绝请求";
    std::string code;

    if (!message.fields.empty())
    {
        code = message.fields[0];
        detail = code;

        if (message.fields.size() >= 2)
        {
            detail += ": " + message.fields[1];
        }
    }

    // 房间已消失、房主关闭或 token 过期后，旧凭证不再可用；
    // 清掉自动回填的房间码，避免玩家反复携带失效 token 加入。
    if (code == "ROOM_NOT_FOUND"
        || code == "ROOM_CLOSED"
        || code == "INVALID_RECONNECT_TOKEN")
    {
        clearReconnectInfo();
    }

    pushEvent(
        NetworkEventType::NETWORK_ERROR,
        message,
        detail);
}

bool LanSession::sendMessage(const NetworkMessage& message,std::string& error)
{
    error.clear();

    if (!_transport || !_transport->isOpen())
    {
        error = "WebSocket未连接";
        return false;
    }

    std::string text;

    if (!NetworkJsonCodec::encode(message, text, error))
    {
        return false;
    }

    if (!_transport->sendText(text))
    {
        error = "WebSocket发送失败";
        return false;
    }

    return true;
}

void LanSession::pushEvent(
    NetworkEventType type,
    const NetworkMessage& message,
    const std::string& detail)
{
    NetworkEvent event;
    event.type = type;
    event.playerId = _localPlayerId;
    event.message = message;
    event.detail = detail;

    _events.push_back(std::move(event));
}

} // namespace network

