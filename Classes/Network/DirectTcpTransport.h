#pragma once

// ============================================================================
// DirectTcpTransport.h
//
// 状态：旧方案遗留，不是当前最终网络架构。
//
// 旧方案：
//   房主游戏进程使用WinSock/POSIX Socket直接监听，
//   客户端直接连接房主，并由MessageCodec处理TCP拆包。
//
// 当前决策：
//   Windows/Android客户端统一使用Cocos WebSocket，
//   笔记本运行Node.js中继服务器。
//
// 本文件暂不继续实现。
//   等WebSocketTransport、Node房间和中继流程稳定后，
//   再从CMake和源码目录移除DirectTcpTransport。
// ============================================================================
