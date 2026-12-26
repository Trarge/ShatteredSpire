# ShatteredSpire Node 联机服务器说明

本文说明 `server/` 目录中的 Node.js 联机中继服务器，包括房间管理、消息格式、每个消息的字段和完整交互流程。

---

## 1. 当前架构

```text
Windows/Android 游戏客户端
            │
            │ WebSocket + JSON
            ▼
    Node.js 房间中继服务器
            │
            ▼
其他玩家与 C++ 房主客户端
```

Node 服务器负责：

- WebSocket 连接
- 创建和加入房间
- 生成房间码
- 分配玩家编号 `0–4`
- 保存准备状态
- 广播房间状态
- 转发战斗消息
- 清理断线和空房间

Node 服务器不负责：

- 卡牌费用和效果
- 能量
- 手牌内容
- CPU 行动
- 伤害、格挡和中毒
- 回合顺序
- 战斗胜负

战斗规则仍由 C++ 房主客户端负责。

---

## 2. 工程文件

```text
server/
├── package.json
├── package-lock.json
├── src/
│   ├── index.js
│   ├── room.js
│   └── roomManager.js
├── test/
│   ├── client.js
│   └── room-test.js
└── examples/
    └── protocol.json
```

### `src/index.js`

WebSocket 服务器入口，负责：

- 监听 `34567` 端口
- 解析 JSON
- 根据 `type` 分发消息
- 调用 `Room` 和 `RoomManager`
- 向客户端发送结果
- 转发 `GAME_MESSAGE`
- 处理断线

### `src/room.js`

保存一个房间的状态：

- 房间码
- 房主连接
- 玩家列表
- 游戏是否开始
- CPU 数值倍率

每名玩家保存：

```text
playerId
name
ready
connected
```

### `src/roomManager.js`

保存服务器中的全部房间：

```text
Map<房间码, Room>
```

负责：

- 生成房间码
- 创建房间
- 查找房间
- 加入房间
- 根据连接查找玩家
- 删除空房间

### `test/room-test.js`

双客户端集成测试：

1. 房主创建房间
2. 客户端加入
3. 双方准备
4. 房主开始游戏
5. 客户端发送战斗命令
6. 房主广播战斗事件

---

## 3. 统一消息格式

WebSocket 中传输的是 JSON 文本：

```json
{
  "type": "消息名称",
  "fields": [
    "字段1",
    "字段2"
  ]
}
```

字段说明：

- `type`：消息名称
- `fields`：按顺序排列的字符串参数

布尔值使用字符串：

```text
"1" = true
"0" = false
```

数字也使用字符串：

```json
{
  "type": "READY",
  "fields": ["1"]
}
```

注意：Node 使用字符串 `"READY"`。  
C++ 内部可能使用数字枚举，但转换为 JSON 时应发送相同字符串名称。

---

## 4. 客户端发送给服务器的消息

### 4.1 `HELLO`

作用：客户端自我介绍。

```json
{
  "type": "HELLO",
  "fields": ["Alice"]
}
```

字段：

```text
fields[0] = 玩家名称
```

服务器返回：

```json
{
  "type": "WELCOME",
  "fields": ["Connected to ShatteredSpire relay"]
}
```

当前实现会在 WebSocket 刚连接时发送一次 `WELCOME`，收到 `HELLO` 时再返回一次，因此客户端可能收到两个 `WELCOME`。

---

### 4.2 `CREATE_ROOM`

作用：房主创建房间。

```json
{
  "type": "CREATE_ROOM",
  "fields": ["Host"]
}
```

字段：

```text
fields[0] = 房主名称
```

服务器直接返回：

```json
{
  "type": "ROOM_CREATED",
  "fields": ["A7K2F1", "0"]
}
```

字段：

```text
fields[0] = 房间码
fields[1] = 房主 playerId，固定为 0
```

随后服务器向房间广播 `ROOM_STATE`。

如果创建者已经在其他房间：

```json
{
  "type": "REJECT",
  "fields": [
    "ALREADY_IN_ROOM",
    "Leave the current room first"
  ]
}
```

---

### 4.3 `JOIN_ROOM`

作用：客户端使用房间码加入房间。

```json
{
  "type": "JOIN_ROOM",
  "fields": ["A7K2F1", "Alice"]
}
```

字段：

```text
fields[0] = 房间码
fields[1] = 玩家名称
```

成功后，服务器向房间所有玩家广播最新 `ROOM_STATE`。

在广播 `ROOM_STATE` 之前，服务器还会单独向加入者发送：

```json
{
  "type": "JOINED_ROOM",
  "fields": ["A7K2F1", "1"]
}
```

字段含义：

```text
fields[0] = 房间码
fields[1] = 刚加入玩家自己的 playerId
```

客户端必须使用这个编号确定“我是谁”。不能通过玩家名称匹配自己的
编号，否则重名玩家会被识别成同一个玩家。房主仍然通过
`ROOM_CREATED` 获得编号 `0`。

失败示例：

```json
{
  "type": "REJECT",
  "fields": [
    "ROOM_NOT_FOUND",
    "Unable to join room"
  ]
}
```

可能错误：

```text
ROOM_NOT_FOUND
ROOM_FULL
ROOM_ALREADY_STARTED
PLAYER_ALREADY_IN_ROOM
```

---

### 4.4 `READY`

作用：准备或取消准备。

准备：

```json
{
  "type": "READY",
  "fields": ["1"]
}
```

取消准备：

```json
{
  "type": "READY",
  "fields": ["0"]
}
```

服务器修改准备状态后广播新的 `ROOM_STATE`。

---

### 4.5 `START_REQUEST`

作用：房主请求开始游戏。

```json
{
  "type": "START_REQUEST",
  "fields": []
}
```

服务器检查：

- 发送者是不是房主
- 是否至少有两名玩家
- 所有玩家是否已连接
- 所有玩家是否已准备

失败示例：

```json
{
  "type": "REJECT",
  "fields": [
    "PLAYERS_NOT_READY",
    "Players are not ready"
  ]
}
```

或：

```json
{
  "type": "REJECT",
  "fields": [
    "NOT_HOST",
    "Only the host can start"
  ]
}
```

---

### 4.6 `GAME_MESSAGE`

作用：发送战斗操作或战斗结果。

> 注意：下面展示的是当前Node中继代码仍在使用的旧位置参数格式。  
> 多效果卡牌统一使用本文末尾“结构化战斗消息标准”中的`payload + events[]`格式。

普通客户端出牌：

```json
{
  "type": "GAME_MESSAGE",
  "fields": ["PLAY_CARD", "3", "0"]
}
```

字段含义：

```text
PLAY_CARD
手牌下标 3
目标下标 0
```

Node 会在最前面加入发送者 `playerId`：

```json
{
  "type": "GAME_MESSAGE",
  "fields": ["1", "PLAY_CARD", "3", "0"]
}
```

字段含义：

```text
发送者 playerId = 1
动作 = PLAY_CARD
手牌下标 = 3
目标下标 = 0
```

当前转发规则：

```text
普通客户端 → Node → 房主
房主       → Node → 其他所有客户端
```

房主发送战斗事件：

```json
{
  "type": "GAME_MESSAGE",
  "fields": ["EVENT", "DAMAGE", "7"]
}
```

其他客户端收到：

```json
{
  "type": "GAME_MESSAGE",
  "fields": ["0", "EVENT", "DAMAGE", "7"]
}
```

当前版本还不支持只发送给某一玩家的私有手牌消息。

---

### 4.7 `LEAVE`

作用：主动离开房间。

```json
{
  "type": "LEAVE",
  "fields": []
}
```

普通玩家离开后，服务器广播新的 `ROOM_STATE`。  
房主离开时，整个房间关闭。

---

### 4.8 `PING`

作用：检查连接是否仍然存在。

```json
{
  "type": "PING",
  "fields": []
}
```

---

## 5. 服务器发送给客户端的消息

### 5.1 `WELCOME`

```json
{
  "type": "WELCOME",
  "fields": ["Connected to ShatteredSpire relay"]
}
```

表示 WebSocket 连接成功。

---

### 5.2 `ROOM_CREATED`

```json
{
  "type": "ROOM_CREATED",
  "fields": ["A7K2F1", "0"]
}
```

```text
fields[0] = 房间码
fields[1] = 房主 playerId
```

---

### 5.3 `ROOM_STATE`

完整房间状态示例：

```json
{
  "type": "ROOM_STATE",
  "fields": [
    "A7K2F1",
    "COOP_VS_CPU",
    "0",
    "1",
    "2",
    "0",
    "Host",
    "1",
    "1",
    "1",
    "Alice",
    "0",
    "1"
  ]
}
```

固定字段：

| 下标 | 含义 | 示例 |
|---|---|---|
| `fields[0]` | 房间码 | `A7K2F1` |
| `fields[1]` | 游戏模式 | `COOP_VS_CPU` |
| `fields[2]` | 游戏是否开始 | `0` |
| `fields[3]` | CPU 数值倍率 | `1` |
| `fields[4]` | 玩家数量 | `2` |

之后每名玩家占四个字段：

```text
[playerId, name, ready, connected]
```

#### 玩家0

```text
fields[5]  playerId
fields[6]  name
fields[7]  ready
fields[8]  connected
```

#### 玩家1

```text
fields[9]  playerId
fields[10] name
fields[11] ready
fields[12] connected
```

#### 玩家2

```text
fields[13] playerId
fields[14] name
fields[15] ready
fields[16] connected
```

#### 玩家3

```text
fields[17] playerId
fields[18] name
fields[19] ready
fields[20] connected
```

#### 玩家4

```text
fields[21] playerId
fields[22] name
fields[23] ready
fields[24] connected
```

---

### 5.4 `START`

```json
{
  "type": "START",
  "fields": [
    "COOP_VS_CPU",
    "123456789",
    "3",
    "3"
  ]
}
```

| 下标 | 含义 |
|---|---|
| `fields[0]` | 游戏模式 |
| `fields[1]` | 随机种子 |
| `fields[2]` | 玩家数量 |
| `fields[3]` | CPU 数值倍率 |

当前 CPU 规则：

- CPU 永远只有一个
- CPU 数值倍率等于玩家人数

例如三名玩家：

```text
CPU 生命和关键数值放大 3 倍
```

---

### 5.5 `REJECT`

```json
{
  "type": "REJECT",
  "fields": ["ROOM_FULL", "Unable to join room"]
}
```

```text
fields[0] = 错误码
fields[1] = 错误说明
```

---

### 5.6 `PONG`

```json
{
  "type": "PONG",
  "fields": []
}
```

回复 `PING`。

---

### 5.7 `LEFT_ROOM`

```json
{
  "type": "LEFT_ROOM",
  "fields": []
}
```

表示服务器确认玩家已离开房间。

---

## 6. 完整流程

### 第一步：连接

服务器发送：

```json
{
  "type": "WELCOME",
  "fields": ["Connected to ShatteredSpire relay"]
}
```

### 第二步：创建房间

房主发送：

```json
{
  "type": "CREATE_ROOM",
  "fields": ["Host"]
}
```

服务器返回：

```json
{
  "type": "ROOM_CREATED",
  "fields": ["A7K2F1", "0"]
}
```

随后广播：

```json
{
  "type": "ROOM_STATE",
  "fields": [
    "A7K2F1",
    "COOP_VS_CPU",
    "0",
    "1",
    "1",
    "0",
    "Host",
    "0",
    "1"
  ]
}
```

### 第三步：客户端加入

Alice 发送：

```json
{
  "type": "JOIN_ROOM",
  "fields": ["A7K2F1", "Alice"]
}
```

服务器广播：

```json
{
  "type": "ROOM_STATE",
  "fields": [
    "A7K2F1",
    "COOP_VS_CPU",
    "0",
    "1",
    "2",
    "0",
    "Host",
    "0",
    "1",
    "1",
    "Alice",
    "0",
    "1"
  ]
}
```

### 第四步：双方准备

双方分别发送：

```json
{
  "type": "READY",
  "fields": ["1"]
}
```

最终广播：

```json
{
  "type": "ROOM_STATE",
  "fields": [
    "A7K2F1",
    "COOP_VS_CPU",
    "0",
    "1",
    "2",
    "0",
    "Host",
    "1",
    "1",
    "1",
    "Alice",
    "1",
    "1"
  ]
}
```

### 第五步：房主开始

房主发送：

```json
{
  "type": "START_REQUEST",
  "fields": []
}
```

服务器广播：

```json
{
  "type": "START",
  "fields": ["COOP_VS_CPU", "123456789", "2", "2"]
}
```

### 第六步：客户端出牌

Alice 发送：

```json
{
  "type": "GAME_MESSAGE",
  "fields": ["PLAY_CARD", "3", "0"]
}
```

房主收到：

```json
{
  "type": "GAME_MESSAGE",
  "fields": ["1", "PLAY_CARD", "3", "0"]
}
```

### 第七步：房主广播结果

房主发送：

```json
{
  "type": "GAME_MESSAGE",
  "fields": ["EVENT", "DAMAGE", "7"]
}
```

其他客户端收到：

```json
{
  "type": "GAME_MESSAGE",
  "fields": ["0", "EVENT", "DAMAGE", "7"]
}
```

---

## 7. 常用错误码

| 错误码 | 含义 |
|---|---|
| `INVALID_JSON` | 数据不是合法 JSON |
| `INVALID_MESSAGE` | 缺少 `type` 或消息结构错误 |
| `NOT_IN_ROOM` | 玩家还没有加入房间 |
| `ROOM_NOT_FOUND` | 房间码不存在 |
| `ROOM_FULL` | 房间已有五名玩家 |
| `ROOM_ALREADY_STARTED` | 游戏已开始，不能加入或准备 |
| `PLAYERS_NOT_READY` | 还有玩家未准备 |
| `NOT_HOST` | 只有房主可以开始 |
| `GAME_NOT_STARTED` | 游戏尚未开始 |
| `ROOM_CLOSED` | 房主离开或房间关闭 |

---

## 8. 运行与测试

### 启动服务器

```powershell
cd "E:\同济大学\程序设计范式\期末游戏设计\ShatteredSpire\server"
npm start
```

启动成功应显示：

```text
WebSocket room relay listening on ws://0.0.0.0:34567
```

### 房间集成测试

另开终端：

```powershell
cd "E:\同济大学\程序设计范式\期末游戏设计\ShatteredSpire\server"
npm run test:room
```

测试内容：

- 房主创建房间
- 客户端加入房间
- 双方准备
- 房主开始游戏
- 客户端向房主发送战斗消息
- 房主向客户端广播战斗事件

---

## 9. 当前限制

当前 Node 工程尚未实现：

- 私有手牌定向发送
- 断线重连
- 房间密码
- 观战
- PVP
- 公网 WSS
- 自动房间发现

当前版本只实现：

```text
多人合作对抗一个 CPU
房间创建和加入
最多五人
准备与开始
基础战斗消息转发
```

---

## 10. 结构化多效果战斗消息标准

位置参数格式无法清晰表达“一张牌产生多个不同效果”，因此战斗消息采用：

```text
type + payload
```

房间消息仍然使用：

```text
type + fields
```

### 10.1 客户端出牌

客户端只发送操作意图，不发送卡牌效果：

```json
{
  "type": "GAME_MESSAGE",
  "payload": {
    "action": "PLAY_CARD",
    "sequence": 17,
    "handIndex": 3,
    "target": {
      "side": "ENEMY",
      "index": 0
    }
  }
}
```

字段：

| 字段 | 含义 |
|---|---|
| `action` | 动作名称 |
| `sequence` | 客户端递增的操作序号 |
| `handIndex` | 手牌下标 |
| `target.side` | `PLAYER`或`ENEMY` |
| `target.index` | 目标玩家或战斗内敌人下标 |

`CPU`表示控制器，不是目标类别，因此不使用`side: "CPU"`。

### 10.2 Node转发给房主

Node在消息外层添加发送者：

```json
{
  "type": "GAME_MESSAGE",
  "senderPlayerId": 1,
  "payload": {
    "action": "PLAY_CARD",
    "sequence": 17,
    "handIndex": 3,
    "target": {
      "side": "ENEMY",
      "index": 0
    }
  }
}
```

Node不解释卡牌效果。

### 10.3 结束回合

```json
{
  "type": "GAME_MESSAGE",
  "payload": {
    "action": "END_TURN",
    "sequence": 18
  }
}
```

### 10.4 房主返回多效果结果

```json
{
  "type": "GAME_MESSAGE",
  "senderPlayerId": 0,
  "payload": {
    "action": "PLAY_CARD_RESULT",
    "sequence": 17,
    "success": true,
    "events": [],
    "snapshot": {}
  }
}
```

`events`是数组。客户端通过：

```text
events.length
```

知道这次操作实际产生了多少个效果事件。

客户端按照`eventIndex`顺序处理，不能自行根据`CardDef.effects`猜测。

### 10.5 毒刃：伤害+中毒

```json
{
  "action": "PLAY_CARD_RESULT",
  "sequence": 17,
  "success": true,
  "events": [
    {
      "eventIndex": 0,
      "type": "CARD_PLAYED",
      "playerId": 1,
      "cardId": "poison_blade",
      "upgraded": false
    },
    {
      "eventIndex": 1,
      "type": "DAMAGE",
      "target": {
        "side": "ENEMY",
        "index": 0
      },
      "amount": 4
    },
    {
      "eventIndex": 2,
      "type": "APPLY_STATUS",
      "target": {
        "side": "ENEMY",
        "index": 0
      },
      "status": "POISON",
      "stacks": 3
    }
  ]
}
```

### 10.6 肾上腺素：抽牌+获得能量

```json
{
  "action": "PLAY_CARD_RESULT",
  "sequence": 19,
  "success": true,
  "events": [
    {
      "eventIndex": 0,
      "type": "CARD_PLAYED",
      "playerId": 1,
      "cardId": "adrenaline",
      "upgraded": false
    },
    {
      "eventIndex": 1,
      "type": "DRAW",
      "playerId": 1,
      "amount": 1
    },
    {
      "eventIndex": 2,
      "type": "GAIN_ENERGY",
      "playerId": 1,
      "amount": 1
    }
  ]
}
```

`DRAW`事件只公开“抽了几张”。抽到的具体卡牌通过私有`HAND_STATE`发送。

### 10.7 卸力：格挡+抽牌

```json
{
  "events": [
    {
      "eventIndex": 0,
      "type": "BLOCK",
      "target": {
        "side": "PLAYER",
        "index": 1
      },
      "amount": 8
    },
    {
      "eventIndex": 1,
      "type": "DRAW",
      "playerId": 1,
      "amount": 1
    }
  ]
}
```

### 10.8 支持的完整事件类型

| 事件 | 关键字段 | 说明 |
|---|---|---|
| `CARD_PLAYED` | `playerId`、`cardId`、`upgraded` | 玩家打出卡牌 |
| `DAMAGE` | `target`、`amount` | 实际伤害 |
| `BLOCK` | `target`、`amount` | 实际获得格挡 |
| `DRAW` | `playerId`、`amount` | 抽牌数量 |
| `GAIN_ENERGY` | `playerId`、`amount` | 获得能量 |
| `APPLY_STATUS` | `target`、`status`、`stacks` | 施加状态 |
| `HEAL` | `target`、`amount` | 实际恢复生命 |
| `POISON_TICK` | `target`、`amount` | 中毒结算伤害 |
| `TURN_CHANGED` | `turn`、`activePlayerId`、`phase` | 回合切换 |
| `GAME_ENDED` | `result` | 战斗结束 |

### 10.9 多段和全体伤害

多段攻击每段可以生成一个`DAMAGE`事件。

例如双斩：

```text
DAMAGE 5
DAMAGE 5
```

全体攻击每个敌人可以生成一个独立`DAMAGE`事件，便于UI分别播放动画。

### 10.10 `GAME_MESSAGE_TO`通用定向消息

当前所有玩家手牌公开，手牌通过公开`snapshot.players[].hand`同步。
`GAME_MESSAGE_TO`仍保留，用于房主向指定玩家发送其他定向响应。

```json
{
  "type": "GAME_MESSAGE_TO",
  "targetPlayerId": 1,
  "senderPlayerId": 0,
  "payload": {
    "action": "PLAYER_NOTICE",
    "message": "targeted response"
  }
}
```

Node必须验证：

- 发送者是不是房主
- 目标玩家是否在同一房间

然后只发送给`targetPlayerId`对应的玩家。

### 10.11 客户端处理规则

客户端收到`PLAY_CARD_RESULT`后：

1. 检查`sequence`是否对应当前操作。
2. 按顺序遍历`payload.events`。
3. 根据`event.type`播放效果或更新状态。
4. 应用公开`snapshot`。
5. 等待自己的`HAND_STATE`更新具体手牌。

客户端不能自己执行卡牌效果。

### 10.12 房主处理规则

房主收到`GAME_MESSAGE`后：

1. 检查`action`。
2. 检查`sequence`是否重复。
3. 检查`sequence`是否属于该玩家。
4. 检查`senderPlayerId`是否等于`battle.activeIndex()`。
5. `PLAY_CARD`调用`battle.playCard()`。
6. `END_TURN`调用`battle.endTurn()`。
7. 从Battle获取完整实际事件。
8. 生成`events`数组。
9. 广播结果和公开快照。
10. 向每名玩家定向发送自己的`HAND_STATE`。

当前C++`BattleEvent`只记录两种伤害事件，因此后续必须扩展事件类型，覆盖所有卡牌效果。

---

## 11. 当前 C++ `NetworkBattleBridge` 的实际协议

> 本节是当前代码已经落地的版本。旧的第 10 节保留了早期设想，其中“私有手牌”
> 和“客户端再等待 `HAND_STATE`”已不再使用：当前合作模式所有玩家手牌公开，
> 每次房主结果都直接携带完整公开 `snapshot`。

### 11.1 统一信封

客户端发给房主的消息：

```json
{
  "type": "GAME_MESSAGE",
  "payload": {
    "action": "动作名"
  }
}
```

Node 转发时只做两件事：

1. 在消息外层写入真实的 `senderPlayerId`；
2. 原样保留 `payload`。

房主广播给所有其他成员时仍是 `GAME_MESSAGE`，Node 会把
`senderPlayerId` 设为 `0`。房主发给单个成员的拒绝或提示使用
`GAME_MESSAGE_TO`，并带 `targetPlayerId`。

客户端提交身份相关动作时不发送 `slot`。房主只根据 Node 写入的
`senderPlayerId` 找槽位，防止成员伪造别人的角色、准备状态或手牌。

### 11.2 角色选择

成员选择角色：

```json
{
  "action": "SELECT_CHARACTER",
  "characterId": "silent"
}
```

成员准备或取消准备：

```json
{
  "action": "CHARACTER_READY",
  "ready": true
}
```

房主验证后广播完整队伍状态：

```json
{
  "action": "CHARACTER_SELECTION_STATE",
  "players": [
    {
      "playerId": 0,
      "name": "Host",
      "characterId": "ironclad",
      "ready": true
    },
    {
      "playerId": 1,
      "name": "Guest",
      "characterId": "silent",
      "ready": false
    }
  ]
}
```

只有所有槽位都选了角色并且全部准备后，房主才广播一次：

```json
{
  "action": "CHARACTER_SELECTION_COMPLETE",
  "seed": 123456789,
  "characters": ["ironclad", "silent"]
}
```

`characters` 按房间槽位顺序排列，同时决定 `Battle` 的玩家下标和行动顺序。
每个客户端收到完成消息后，使用同一 `seed` 和角色列表调用
`GameManager::startRunWithCharacterIds()`，再进入地图。

### 11.3 地图同步

成员点击节点时发送：

```json
{
  "action": "MAP_SELECT_NODE",
  "nodeId": 3
}
```

房主检查 `availableNextNodeIds()`，只让房主执行
`RunState::enterMapNode()`，然后广播：

```json
{
  "action": "RUN_STATE",
  "reason": "MAP_NODE",
  "run": {},
  "outcome": {
    "accepted": true,
    "nodeId": 3,
    "nodeType": "MONSTER",
    "nextState": "BATTLE",
    "bossDefeated": false,
    "goldGranted": 0,
    "healedPerPlayer": [],
    "grantedRelics": []
  }
}
```

`run` 中包含种子、层数、每名玩家的角色/生命/金币/牌组/遗物、卡牌成长表
和地图进度。成员收到后直接覆盖本地 `RunState`，不自己执行节点规则。

`reason` 可能是：

- `MAP_NODE`：真正推进了一个节点；
- `MAP_SYNC`：进入地图或回到地图时的全量校准；
- `REWARD_CARD`：房主接受了某名玩家的奖励卡牌。

### 11.4 奖励卡牌

当前奖励界面的三选一由本地生成选项，但最终入账由房主决定：

```json
{
  "action": "REWARD_PICK_CARD",
  "cardId": "pommel_strike",
  "upgraded": false
}
```

房主按真实 `senderPlayerId` 找到玩家，检查这张牌是否属于该角色奖励池、
该玩家本场奖励是否已经领过，再创建带房主唯一 `cardUid` 的
`CardInstance`，追加到权威牌组并广播 `RUN_STATE`。

### 11.5 战斗指令

出牌：

```json
{
  "action": "PLAY_CARD",
  "sequence": 17,
  "handIndex": 3,
  "targetIndex": 0
}
```

结束回合：

```json
{
  "action": "END_TURN",
  "sequence": 18
}
```

`targetIndex = -1` 表示不需要敌人目标。`sequence` 由发送方持续递增；
房主按 `senderPlayerId` 分开记录，并拒绝重复或旧序号。

房主依次检查：

1. 发送者是否是房间里的真实玩家；
2. `sequence` 是否重复；
3. 战斗是否已经结束；
4. 发送者对应槽位是否等于 `battle.activeIndex()`；
5. `Battle::playCard()` 是否接受该手牌与目标。

通过后房主执行唯一一份权威 `Battle`，并广播：

```json
{
  "action": "PLAY_CARD_RESULT",
  "sequence": 17,
  "success": true,
  "events": [],
  "snapshot": {}
}
```

结束回合使用相同结构，动作名是 `END_TURN_RESULT`。进入战斗后房主还会广播
一次 `BATTLE_STATE`，它的 `sequence` 是 `0`，用于给成员建立初始镜像。

### 11.6 战斗快照

公开快照大意如下（省略了 `Character` 的完整属性）：

```json
{
  "phase": "PLAYER",
  "turn": 4,
  "activeSlot": 1,
  "activePlayerId": 1,
  "players": [
    {
      "character": {
        "uid": 4,
        "id": "silent",
        "name": "静默猎手",
        "hp": 60,
        "maxHp": 70,
        "block": 5,
        "energy": 2,
        "strength": 1,
        "vulnerable": 0,
        "weak": 0,
        "poison": 0,
        "powers": { "metallicize": 3 }
      },
      "hand": [
        { "cardId": "strike", "upgraded": false, "constModifier": 0, "cardUid": 501 }
      ],
      "draw": [],
      "discard": [],
      "exhaust": [],
      "relics": []
    }
  ],
  "enemies": [
    {
      "defId": "cultist",
      "name": "邪教徒",
      "maxHp": 120,
      "hp": 90,
      "block": 0,
      "strength": 0,
      "vulnerable": 0,
      "weak": 0,
      "poison": 1,
      "damageMultiplier": 2
    }
  ],
  "run": {}
}
```

成员通过 `Battle::applyNetworkMirror()` 用快照直接覆盖只读镜像，不会执行
`playCard()` 或 `endTurn()`。`run` 也在快照内，所以生命、遗物、卡牌永久成长
和牌组不会因为客户端没有跑规则而落后。

当前 `events` 与现有 `BattleEvent::Type` 一致，包含：

```text
ENEMY_HIT / PLAYER_HIT / PLAYER_HP_LOSS / BLOCK_GAINED /
HEALED / STATUS_APPLIED / CARDS_DRAWN / RELIC_TRIGGERED
```

多效果卡牌不依赖客户端重新计算。无论一次卡牌有几个效果，最终状态都以
`snapshot` 为准；`events` 只供当前战斗 UI 播放已有动画。若以后需要逐效果
动画，应先扩展 `BattleEvent`，再由 Bridge 自动带上，不需要修改 Node。

### 11.7 拒绝

成员命令失败时，房主通过 `GAME_MESSAGE_TO` 只通知该成员：

```json
{
  "action": "ACTION_REJECTED",
  "command": "PLAY_CARD",
  "sequence": 17,
  "reason": "NOT_YOUR_TURN"
}
```

常见 `reason`：

```text
NOT_YOUR_TURN
CARD_CANNOT_BE_PLAYED
DUPLICATE_OR_STALE_COMMAND
BATTLE_FINISHED
NODE_NOT_AVAILABLE
CARD_NOT_IN_REWARD_POOL
```

### 11.8 场景切换时的事件保留

`LanSession` 一次可能交付同一帧到达的多条消息。例如地图切到战斗时，
`RUN_STATE` 后面可能紧接着就是 `BATTLE_STATE`。Bridge 会把“属于下一个场景”
的消息暂存到 `_deferredMessages`，由对应场景下一次 `poll...()` 继续处理，
不会在地图场景里丢掉战斗快照。

---

## 12. 断线保留、跳过回合与重连

### 12.1 重连凭证

Node 为每名玩家生成随机 `reconnectToken`：

- `ROOM_CREATED.fields[2]`：房主 token；
- `JOINED_ROOM.fields[2]`：成员 token；
- `JOINED_ROOM.fields[3] == "1"`：表示本次加入是断线恢复。

客户端把 token 和房间码写入 `UserDefault`。`LanSession::disconnect()` 不会删除
它们，只有明确执行 `leaveRoom()` 或服务器返回房间失效时才清除。

### 12.2 掉线后的宽限期

房间已经开始时，普通成员的 WebSocket 关闭不会立刻删除槽位：

1. Node 把 `player.connected` 设为 `false`；
2. 广播 `ROOM_STATE`，对应玩家的 connected 字段变为 `0`；
3. 保留槽位 60 秒（可用环境变量 `DISCONNECT_GRACE_MS` 调整）；
4. 宽限期内携带原 token 重连则恢复原 `playerId` 和槽位；
5. 超时后真正移除该玩家。

房主当前不做迁移：房主主动离开或掉线时关闭房间，其他成员收到 `ROOM_CLOSED`，
不会继续无限等待。

### 12.3 成员重新加入同一个房间

客户端在大厅点“加入房间”时仍使用 `JOIN_ROOM`：

```json
{
  "type": "JOIN_ROOM",
  "fields": ["房间码", "玩家名称", "reconnectToken"]
}
```

房间未开局且没有保存的 token 时，第三个字段可以省略，行为和以前一样。
已开局时，只有 token 能匹配某个保留槽位才会恢复；陌生玩家仍然会被
`ROOM_ALREADY_STARTED` / `INVALID_RECONNECT_TOKEN` 拒绝。

### 12.4 跳过掉线玩家的回合

房主 Bridge 从 `ROOM_STATE` 发现某槽位断线后：

- 如果正轮到该玩家，房主自动调用 `Battle::endTurn()` 跳过；
- 如果之后切换行动者时轮到他，也会继续自动跳过；
- 房主广播 `PLAYER_DISCONNECTED`，携带最新 `snapshot`；
- 其他客户端看到提示并刷新状态，不会停在“等待离线玩家”的界面。

离线期间该角色仍保留在 RunState 和 Battle 中；重连后会收到房主补发的
`RESUME_STATE`：

```json
{
  "action": "RESUME_STATE",
  "stage": "BATTLE",
  "run": {},
  "snapshot": {}
}
```

`stage` 可能是 `CHARACTER`、`MAP` 或 `BATTLE`。重连客户端据此直接恢复到
对应场景，不需要重新选角色或重开一局。
