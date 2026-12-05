#pragma once

// ============================================================================
// LanSession.h
//
// 文件职责：
//   给 LanLobbyScene 和 NetworkBattleBridge 提供统一的高层网络入口。
//
// 需要声明：
//   1. host：创建房间并成为编号 0。
//   2. join：输入房主 IP 加入房间。
//   3. poll：每帧驱动非阻塞网络收发。
//   4. close：离开房间并释放所有连接。
//   5. setReady/startGame：房间流程操作。
//   6. sendGameMessage：客户端发给房主，房主广播给客户端。
//   7. sendGameMessageToPlayer：房主向指定玩家发送私有状态。
//   8. takeEvents：把网络事件交给 UI 和战斗桥接层。
//   9. room/localPlayerId/isHost/isGameStarted 等查询接口。
//   10. 查询或设置 NetworkBattleMode：COOP_VS_CPU 或 PVP。
//
// 状态机：
//   IDLE -> LISTENING/CONNECTING -> HANDSHAKING -> LOBBY
//        -> STARTING -> IN_BATTLE -> ENDED/CLOSED
//
// 线程约定：
//   - 所有接口在 Cocos 主线程调用。
//   - 暂不使用独立网络线程。
// ============================================================================
