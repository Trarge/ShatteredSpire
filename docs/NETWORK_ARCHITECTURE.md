# 联机架构

## 最终方案

```text
Windows客户端 ─┐
Android客户端 ─┤
Android客户端 ─┼─> Node.js WebSocket中继服务器
Windows客户端 ─┤
Android客户端 ─┘

其中一名客户端同时担任战斗房主。
```

选择该方案的原因：

- Windows和Android客户端统一使用`cocos2d::network::WebSocket`。
- 不需要维护WinSock和Android POSIX Socket两套实现。
- WebSocket负责消息边界，不需要TCP拆包协议。
- Node负责房间和中继，C++房主负责战斗权威状态。
- 后续可以把Node服务器迁移到公网并升级为WSS。

## 职责边界

### Node.js中继服务器

- 接受WebSocket连接。
- 创建房间和生成房间码。
- 加入房间、离开房间。
- 分配玩家编号。
- 同步准备状态。
- 检查最多5名玩家。
- 转发公开消息。
- 向指定玩家转发私有消息。
- 清理断线玩家和空房间。

Node不负责：

- 卡牌效果。
- 能量和回合验证。
- 玩家手牌内容。
- CPU数值倍率。
- 战斗胜负。

### C++游戏客户端

- 连接Node服务器。
- 创建或加入房间。
- 显示大厅和房间码。
- 发送出牌和结束回合意图。
- 接收房主广播的状态。
- 接收自己的私有手牌。
- 处理Android/Windows网络生命周期。

### C++房主会话

当前文件名`LanServer`暂时保留，但语义已改为房主战斗会话：

- 验证玩家编号和动作序号。
- 验证回合、能量、目标和卡牌归属。
- 调用`Battle`执行操作。
- 生成公开战斗状态。
- 生成每名玩家的私有手牌状态。
- 只创建一个CPU，并按`cpuStatMultiplier`缩放数值。

## C++模块关系

```text
LanLobbyScene
    ↓
LanSession
    ├── WebSocketTransport
    │       └── cocos2d::network::WebSocket
    ├── NetworkJsonCodec
    ├── LanServer（房主战斗权威）
    └── NetworkBattleBridge
            ↓
          Battle
```

### 新旧文件状态

| 文件 | 状态 |
|---|---|
| `NetworkTypes.h` | 保留，后续增加房间码消息 |
| `IMessageTransport.h` | 改为WebSocket传输抽象 |
| `WebSocketTransport.*` | 新增，最终主传输 |
| `DirectTcpTransport.*` | 旧方案遗留，迁移后移除 |
| `MessageCodec.*` | 旧TCP分帧，WebSocket主流程不接入 |
| `NetworkJsonCodec.*` | 新增，处理`NetworkMessage ↔ JSON` |
| `LanClient.*` | 改为Node WebSocket客户端 |
| `LanServer.*` | 改为房主战斗会话 |
| `LanSession.*` | 统一网络入口和连接状态 |
| `NetworkBattleBridge.*` | 保留并接入多人Battle |
| `LanLobbyScene.*` | 服务器地址、房间码、准备和开始 |

## 当前游戏模式

```text
COOP_VS_CPU
最多5名玩家
CPU固定1个
CPU关键数值 × cpuStatMultiplier
PVP后续迭代，当前不显示入口
```

## 建议消息流程

### 创建房间

```text
房主客户端 -> Node：CREATE_ROOM
Node -> 房主：ROOM_CREATED + roomCode
Node -> 房间：ROOM_STATE
```

### 加入房间

```text
客户端 -> Node：JOIN_ROOM + roomCode
Node -> 房间：ROOM_STATE
```

### 准备和开始

```text
客户端 -> Node：READY
Node -> 房间：ROOM_STATE
房主 -> Node：START_REQUEST
Node检查人数和准备状态
Node -> 房间：START
```

### 出牌

```text
客户端 -> Node：GAME_MESSAGE(PLAY_CARD)
Node -> 房主：GAME_MESSAGE(PLAY_CARD)
房主验证并执行Battle
房主 -> Node：公开事件 + 私有手牌
Node -> 对应客户端
```

## Android迁移要求

`proj.android/app/AndroidManifest.xml`需要：

```xml
<uses-permission android:name="android.permission.INTERNET" />
```

局域网`ws://`测试需要允许明文流量；正式公网环境应使用`wss://`。

## 待完成顺序

1. 定义房间码相关协议字段。
2. 实现`NetworkJsonCodec`。
3. 实现`WebSocketTransport`并连接Echo服务器。
4. 实现Node房间创建、加入、准备和开始。
5. 改造大厅显示房间码。
6. 实现房主战斗权威会话。
7. 接入多人Battle和私有手牌。
8. 完成Android权限和真机联调。
9. 稳定后从CMake移除旧TCP传输和TCP分帧实现。
