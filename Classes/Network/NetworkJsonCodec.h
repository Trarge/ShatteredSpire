#pragma once

// ============================================================================
// NetworkJsonCodec.h
//
// 文件职责：
//   在 WebSocket 文本消息和 C++ NetworkMessage 之间完成 JSON 编解码。
//
// 数据方向：
//   WebSocket onMessage 收到的 UTF-8 JSON
//       ↓ decode
//   NetworkMessage
//
//   NetworkMessage
//       ↓ encode
//   WebSocket send 使用的 UTF-8 JSON
//
// 当前协议分为两类：
//
//   1. 房间消息：
//      {
//        "type": "READY",
//        "fields": ["1"]
//      }
//
//   2. 战斗消息：
//      {
//        "type": "GAME_MESSAGE",
//        "senderPlayerId": 1,
//        "payload": {
//          "action": "PLAY_CARD",
//          "sequence": 17,
//          "handIndex": 3,
//          "target": {
//            "side": "ENEMY",
//            "index": 0
//          }
//        }
//      }
//
//   私有战斗消息：
//      {
//        "type": "GAME_MESSAGE_TO",
//        "targetPlayerId": 1,
//        "senderPlayerId": 0,
//        "payload": { ... }
//      }
//
// 需要完成的工作：
//   1. 把 JSON 中的 type 字符串转换为 MessageType 枚举。
//   2. 解析房间消息的 fields 字符串数组。
//   3. 保存结构化 payload，供 NetworkBattleBridge 后续解释。
//   4. 解析可选的 senderPlayerId 和 targetPlayerId。
//   5. 把 NetworkMessage 重新编码成 WebSocket JSON 文本。
//   6. 检查 JSON 语法、字段类型、消息类型和长度限制。
//
// 错误处理：
//   - 非法 JSON 必须返回失败，不能只输出日志后继续使用半解析对象。
//   - 未知 type 应返回明确错误。
//   - fields 存在时必须是字符串数组。
//   - senderPlayerId/targetPlayerId 必须在 0-4 范围内。
//   - 解码失败时不应修改上层房间或战斗状态。
//
// 本文件不负责：
//   - WebSocket 连接和断开。
//   - 房间创建、玩家准备和消息路由。
//   - 卡牌效果、伤害、能量和战斗胜负。
//   - 解析 GAME_MESSAGE payload 内部的具体战斗含义。
//
// 依赖边界：
//   - 可以使用 RapidJSON。
//   - 不直接依赖 Socket、Cocos UI、Battle 或 CardDatabase。
//   - 战斗 payload 的语义解析属于 NetworkBattleBridge/GameMessageCodec。
// ============================================================================
#include "NetworkTypes.h"
#include <string>

namespace network {
	class NetworkJsonCodec {
	public:
		static bool decode(const std::string& text,NetworkMessage& message,std::string& error);
		static bool encode(const NetworkMessage& message,std::string& text,std::string& error);
	};
}
