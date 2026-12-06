#pragma once

// ============================================================================
// LanClient.h
//
// 文件职责：
//   表示连接Node.js中继服务器的Cocos WebSocket客户端。
//
// 需要声明：
//   1. connect(serverUrl, playerName)。
//   2. createRoom()和joinRoom(roomCode)。
//   3. setReady/requestStart/leaveRoom。
//   4. sendGameMessage。
//   5. 保存playerId、roomCode和只读RoomSnapshot。
//   6. 接收ROOM_STATE、START、REJECT和GAME_MESSAGE。
//   7. 处理onOpen/onMessage/onClose/onError。
//
// 约束：
//   - Windows和Android共用同一套cocos2d::network::WebSocket代码。
//   - 客户端不监听端口、不管理房间成员。
//   - 客户端只发送操作意图，战斗结果等待房主广播。
// ============================================================================
