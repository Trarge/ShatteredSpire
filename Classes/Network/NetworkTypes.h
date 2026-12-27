#pragma once

// ============================================================================
// NetworkTypes.h
//
// 最终联机架构：
//   Windows/Android游戏客户端使用Cocos WebSocket，
//   通过Node.js中继服务器完成房间和消息转发。
//
// 文件职责：
//   定义C++客户端与Node服务器共享的协议常量和数据结构。
//
// 当前版本：
//   - 最多1名房主和4名客户端，共5人。
//   - 只有COOP_VS_CPU模式。
//   - 每场战斗按遭遇组合生成多个敌人；cpuStatMultiplier(玩家人数)放大每只敌人的关键数值。
//   - PVP仅作为后续迭代，不进入当前大厅和战斗流程。
//
// 后续需要补充的房间协议：
//   CREATE_ROOM、ROOM_CREATED、JOIN_ROOM、JOIN_FAILED、
//   START_REQUEST。
//
// 约束：
//   - 玩家编号0固定为房主，客户端使用1-4。
//   - 房间码、服务器地址和玩家编号由Node中继协议同步。
//   - 本文件不得依赖WinSock、Cocos UI或Battle内部类型。
//   - Node负责房间和转发，C++房主负责战斗权威状态。
// ============================================================================

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace network {
	constexpr std::uint8_t kProtocolVersion = 1;
	constexpr std::uint16_t kDefaultPort = 34567;
	constexpr std::size_t kMaxPlayers = 5;
	constexpr std::uint8_t kInvalidPlayerId = 0xFF;
	constexpr std::size_t kMaxPlayerNameLength = 32;

	enum class NetworkBattleMode{
		COOP_VS_CPU,
		PVP
	};

	enum class SessionState {
		IDLE,
		CONNECTING,
		HANDSHAKING,
		LOBBY,
		IN_GAME,
		CLOSED
	};

	enum class MessageType : std::uint8_t {
		HELLO = 1,
		WELCOME = 2,
		ROOM_STATE = 3,
		READY = 4,
		START = 5,
		GAME_MESSAGE = 6,
		REJECT = 7,
		PING = 8,
		PONG = 9,
		LEAVE = 10,
		CREATE_ROOM = 11,
		ROOM_CREATED = 12,
		JOIN_ROOM = 13,
		START_REQUEST = 14,
		LEFT_ROOM = 15,
		GAME_MESSAGE_TO = 16,
		JOINED_ROOM = 17
	};

	enum class NetworkEventType {
		PEER_JOINED,
		PEER_LEFT,
		ROOM_UPDATED,
		GAME_STARTED,
		GAME_MESSAGE,
		CONNECTION_LOST,
		NETWORK_ERROR
	};

	struct NetworkMessage {
		MessageType type = MessageType::PING;  //设置初始值
		std::vector<std::string> fields;

		std::string payloadJson;
		std::uint8_t senderPlayerId = kInvalidPlayerId;
		std::uint8_t targetPlayerId = kInvalidPlayerId;
	};

	struct NetworkEvent {
		NetworkEventType type = NetworkEventType::NETWORK_ERROR;
		std::uint8_t playerId = kInvalidPlayerId;
		NetworkMessage message;
		std::string detail;
	};

	struct PlayerSlot {
		std::uint8_t playerId = kInvalidPlayerId;
		std::string name;
		bool ready = false;
		bool connected = false;
	};

	struct RoomSnapshot {
		NetworkBattleMode mode = NetworkBattleMode::COOP_VS_CPU;
		std::uint16_t cpuStatMultiplier = 1;
		std::string roomCode;
		bool gameStarted = false;
		std::vector<PlayerSlot> players;

		const PlayerSlot* findPlayer(std::uint8_t playerId) const {
			for (const auto& player : players) {
				if (player.playerId == playerId) {
					return &player;
				}
			}
			return nullptr;
		}

		PlayerSlot* findPlayer(std::uint8_t playerId) {
			for (auto& player : players) {
				if (player.playerId == playerId) {
					return &player;
				}
			}
			return nullptr;
		}
	};

	struct BattleStartConfig {
		NetworkBattleMode mode = NetworkBattleMode::COOP_VS_CPU;
		std::uint32_t seed = 0;
		std::uint8_t playerCount = 0;
		std::uint16_t cpuStatMultiplier = 1;
	};

	inline const char* messageTypeName(MessageType type) {   //调试函数
		switch (type) {
		case MessageType::HELLO: return "HELLO";
		case MessageType::WELCOME: return "WELCOME";
		case MessageType::ROOM_STATE: return "ROOM_STATE";
		case MessageType::READY: return "READY";
		case MessageType::START: return "START";
		case MessageType::GAME_MESSAGE: return "GAME_MESSAGE";
		case MessageType::REJECT: return "REJECT";
		case MessageType::PING: return "PING";
		case MessageType::PONG: return "PONG";
		case MessageType::LEAVE: return "LEAVE";
		case MessageType::CREATE_ROOM: return "CREATE_ROOM";
		case MessageType::ROOM_CREATED: return "ROOM_CREATED";
		case MessageType::JOIN_ROOM: return "JOIN_ROOM";
		case MessageType::START_REQUEST: return "START_REQUEST";
		case MessageType::LEFT_ROOM: return "LEFT_ROOM";
		case MessageType::GAME_MESSAGE_TO: return "GAME_MESSAGE_TO";
		case MessageType::JOINED_ROOM: return "JOINED_ROOM";
		}
		return "UNKNOWN";
	}

	inline const char* battleModeName(NetworkBattleMode mode) {
		switch (mode) {
		case NetworkBattleMode::COOP_VS_CPU:
			return "COOP_VS_CPU";

		case NetworkBattleMode::PVP:
			return "PVP";
		}
		return "UNKNOWN";
	}
}
