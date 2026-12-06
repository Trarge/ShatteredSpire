#pragma once

// ============================================================================
// NetworkBattleBridge.h
//
// 文件职责：
//   在Node转发的JSON GAME_MESSAGE和C++ Battle之间转换。
//
// 房主方向：
//   JSON GAME_MESSAGE -> CombatCommand
//   -> LanServer验证 -> Battle执行
//   -> 公开BattleSnapshot + 每名玩家PrivateHandSnapshot
//
// 客户端方向：
//   JSON GAME_MESSAGE -> 只读战斗镜像 -> UI/动画事件
//
// 必须与战斗负责人约定：
//   1. CombatCommand字段和actionSequence防重复。
//   2. BattleSnapshot公开字段。
//   3. 每名玩家自己的手牌字段。
//   4. 当前行动玩家和多人回合顺序。
//   5. CPU只有一个，按cpuStatMultiplier放大数值。
//
// 约束：
//   Node服务器只转发，不解释卡牌效果。
//   客户端不能执行权威卡牌效果。
//   其他玩家不能看到具体手牌。
// ============================================================================
