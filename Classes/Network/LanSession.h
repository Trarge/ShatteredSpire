#pragma once

// ============================================================================
// LanSession.h
//
// 文件职责：
//   给LanLobbyScene和NetworkBattleBridge提供统一网络入口。
//
// 最终接口方向：
//   1. connect(serverUrl, playerName)。
//   2. createRoom()。
//   3. joinRoom(roomCode)。
//   4. setReady/requestStart/leaveRoom。
//   5. sendGameMessage。
//   6. takeEvents/room/localPlayerId/close。
//
// 状态机：
//   IDLE -> CONNECTING -> HANDSHAKING -> LOBBY
//        -> IN_GAME -> CLOSED
//
// 结构：
//   LanLobbyScene -> LanSession -> WebSocketTransport
//   LanSession -> NetworkJsonCodec/NetworkMessage
//   LanSession -> LanServer（房主权威）或Battle镜像（普通客户端）
//
// 约束：
//   - 不再判断本机IP或监听端口。
//   - Windows和Android走相同WebSocket流程。
//   - WebSocket回调转换成事件，由Cocos主线程消费。
// ============================================================================
