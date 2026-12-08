# 战斗系统说明（Battle）

> 适用范围：`Classes/Battle`、`Classes/Character`、`Classes/Rules`、`Classes/Card`
> 维护：战斗逻辑层。改规则请同步更新本文。

## 1. 模块职责

| 模块 | 职责 |
| --- | --- |
| `Battle` | 战斗流程：出牌、回合推进、胜负、伤害结算、UI 只读接口 |
| `Character` | 玩家数值与公式：血/护甲/能量/状态/临时值/能力表 |
| `PowerHooks` | 能力牌触发：回合开始/结束、获得护甲、失去生命、消耗、抽牌、打攻击牌 |
| `CardDatabase` | JSON → `CardDef`，卡池索引 |
| `Deck` | 初始牌组（`data/starting_decks.json`，支持 `{"id":"*"}` 全卡池） |
| `Enemy` / `EnemyDatabase` | 敌人模板与按回合循环的行动 |

## 2. 回合流程

```
玩家 A 出牌 → endTurn()
   ├─ 手上诅咒结算（applyHandCurses）
   ├─ 手牌进弃牌堆
   ├─ 状态递减 / 临时力量敏捷倒计时（Character::endTurn）
   ├─ 能力触发：金属化、自燃（PowerHooks::onTurnEnd）
   ├─ 若还有其他玩家：下一位 startTurn → 能力触发 → 抽牌
   └─ 全员结束：敌人阶段
        每个敌人：startTurn（清自己的护甲）→ 执行当前意图 → 状态递减
        判定全灭 → 新回合：turn+1、第一位玩家 startTurn → 能力触发 → 抽牌
```

**护甲规则（重要）**

- 玩家护甲在**自己回合开始时**清除（`Character::startTurn`，壁垒除外）
- 敌人护甲在**自己回合开始时**清除（`Enemy::startTurn`）
- 因此护甲能撑过对方的整个回合

**能量**：每个玩家回合开始回满 `maxEnergy`
**抽牌**：每回合 5 张（手牌上限 10）

## 3. 卡牌数据（`CardEffect`）

| 效果 | 关键字段 | 说明 |
| --- | --- | --- |
| `DAMAGE` | value / times / valueFrom / target | 伤害；`valueFrom` 支持 `BLOCK`、`ENERGY`、`HAND_SIZE`、`X`、`STRENGTH_X_TIMES`、`CARD_BONUS` |
| `BLOCK` | value | 获得护甲（吃敏捷） |
| `DRAW` | value | 抽牌（受手牌上限） |
| `GAIN_ENERGY` | value | 临时能量 |
| `APPLY_STATUS` | status / value / duration | `duration>0` 为临时力量/敏捷；`0` 为永久层数 |
| `HEAL` | value | 治疗；**负数按失去生命结算**（走 `loseHp`） |
| `TRANSFORM` | attribute / value | 改属性：力量/敏捷/易伤/虚弱/中毒/最大生命/生命/能量/护甲 |
| `DELIVER` | value | 交给队友（-1 随机），所有效果结算完后执行 |
| `GRANT_POWER` | attribute / value | 获得能力（`metallicize`、`demon_form`、`combust`、`juggernaut`、`rupture`、`evolve`、`feel_no_pain`、`fire_breathing`、`dark_embrace`、`brutality`、`berserk`、`barricade`、`corruption`、`rage`） |
| `EXHAUST_HAND` | attribute / value / valueFrom | 消耗手牌；`BLOCK_PER_CARD`/`DAMAGE_PER_CARD` 时按张数结算且不设上限 |
| `ADD_CARD` | attribute / pile / times | 生成卡牌到 `DRAW`/`DISCARD`/`HAND`；`"$SELF"` 复制本牌 |
| `DOUBLE` | attribute | 翻倍 `BLOCK`/`STRENGTH`/`DEXTERITY` |
| `GROW` | value | 永久成长：每打一次，本牌实例在 `RunState.cardBonus` 里累加 |
| `LOCK` | attribute | 本回合限制：`NO_DRAW` 不能抽牌、`NO_PLAY` 不能出牌、`NO_ATTACK` 不能打攻击牌；回合开始自动解除 |

**费用**：`cost`；`costUpgraded`（-1 = 升级不变）；`xCost: true` 为 X 费（消耗全部能量，`cost` 建议写 -1）。
**不可打出**：`unplayable: true`（诅咒/状态牌）。
**虚无**：`ethereal` 字段已解析，**结算尚未接入**。

## 4. 诅咒

诅咒是 `type: CURSE` 的卡，`unplayable: true`；它的 `effects` 只在**回合结束仍留在手牌**时结算（`Battle::applyHandCurses`）。

| 诅咒 | 效果 |
| --- | --- |
| 腐朽 / 疑虑 / 羞耻 | 结束回合失去 2 血 / 1 力量 / 1 敏捷 |
| 后悔 | 失去等同于手牌数的生命 |
| 痛苦 | 手牌有时，打出攻击牌失去 1 生命 |
| 其它（伤痛、常态、寄生虫…） | 只占手牌，无结算 |

## 5. 对 UI 的只读接口

```cpp
// 回合/状态
Phase getPhase();  int getTurn();  int getEnergy();  int getPlayerBlock();

// 玩家
const Character& activeCharacter();      // 当前行动者
const Character& localCharacter();       // 本地玩家
const std::vector<CardInstance>& hand(); // 当前行动者手牌
const std::vector<CardInstance>& localHand();

// 敌人
const std::vector<Enemy>& enemies();
const EnemyAction* enemyIntent(std::size_t enemyIndex);   // 头顶意图

// 预览（只读，不改变状态）
int previewDamage(std::size_t handIndex, std::size_t enemyIndex);      // 我打敌人掉多少血
int previewEnemyDamage(std::size_t enemyIndex, std::size_t playerIndex); // 敌人打我掉多少血
int previewTotalIncomingDamage(std::size_t playerIndex);                 // 结束回合总共掉多少血

// 事件（UI 逐段播放）
const std::vector<BattleEvent>& events();
void clearEvents();
```

## 6. 数据文件

```
Resource/data/
  cards/index.json       卡池索引
  cards/ironclad.json    铁甲战士（75）
  cards/silent.json      静默猎手（2）
  cards/colorless.json   无色（玻璃球）
  cards/curses.json      诅咒（12）
  cards/status.json      状态牌（伤口/眩晕/燃烧）
  enemies/index.json     敌人索引
  starting_decks.json    初始牌组（"*" = 整个卡池）
  characters/index.json  角色表（血量/能量/解锁）
```

## 7. 已知限制（未实现）

| 项 | 现状 |
| --- | --- |
| 中毒 | 只累加/递减层数，**不扣血**（玩家与敌人均未接入） |
| 虚无（ethereal） | 字段已解析，回合结束不会自动消耗 |
| 状态牌 | `status.json` 里的三张牌**没有标 `unplayable`**，可以被"空打" |
| 敌人全体状态 | `APPLY_STATUS` 只支持单体，全体易伤/虚弱靠数据近似 |
| 卡牌奖励 / 金币 | `BattleResult::goldEarned` 恒为 0；奖励流程未接 |
| 事件类型 | 只记录伤害（`ENEMY_HIT`/`PLAYER_HIT`），治疗/护甲/状态无事件 |
| 死亡玩家 | `playCard` 未检查"当前玩家是否存活" |
| 满手抽牌 | 到达 10 张直接停止，不会像 StS 那样把抽到的牌烧进弃牌堆 |
