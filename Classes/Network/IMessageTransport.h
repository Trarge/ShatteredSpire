#pragma once

// ============================================================================
// IMessageTransport.h
//
// 文件职责：
//   定义客户端网络传输抽象，隔离房间/战斗协议和具体传输库。
//
// 最终主实现：
//   WebSocketTransport
//   - Windows和Android统一使用cocos2d::network::WebSocket。
//   - 连接Node.js中继服务器。
//   - 使用JSON作为应用层消息格式。
//   - WebSocket自行处理消息边界，因此不需要TCP长度帧和解码缓冲区。
//
// 传输层负责：
//   1. connect/disconnect生命周期。
//   2. 发送NetworkMessage。
//   3. onOpen/onMessage/onClose/onError回调。
//   4. 把回调转换为主线程安全的网络事件。
//
// 传输层不负责：
//   - 房间和玩家规则。
//   - 卡牌、CPU和战斗规则。
//   - Cocos界面显示。
// ============================================================================
