#pragma once

// ============================================================================
// NetworkTypes.h
//
// 文件职责：
//   定义整个联机模块共享的常量、消息类型、玩家槽位和网络事件。
//
// 需要定义：
//   1. 协议版本、默认端口 34567、最大玩家数 5。
//   2. NetworkBattleMode：
//      - COOP_VS_CPU：多人合作对抗 CPU，CPU 数量和强度可随玩家数缩放。
//      - PVP：玩家之间对战，不生成 CPU。
//   3. MessageType：HELLO、WELCOME、ROOM_STATE、READY、START、
//      GAME_MESSAGE、REJECT、PING、PONG、LEAVE。
//   4. NetworkMessage：消息类型和一组字符串字段。
//   5. PlayerSlot：玩家编号、名称、准备状态、连接状态。
//   6. RoomSnapshot：房间模式、是否开始及全部玩家槽位。
//   7. NetworkEvent：交给 UI/Battle 层处理的房间、开始、消息和错误事件。
//
// 约束：
//   - 玩家编号 0 固定为房主，客户端使用 1-4。
//   - 房间模式由房主选择，ROOM_STATE 和 START 必须携带模式。
//   - 本文件不能包含 Winsock、Cocos UI 或 Battle 内部类型。
// ============================================================================
