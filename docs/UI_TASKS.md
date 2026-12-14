# UI 待办：战斗分支更新后需要接的东西

> 对应逻辑改动：角色选择、伤害预览、LOCK 回合限制、heal 语义、卡池拆分、诅咒/状态牌、玻璃球成长。
> 原则：**本文只列 UI 侧要做的事**，逻辑层接口都已就绪（除标注「依赖逻辑」的项）。

---

## P0 · 必须做（不做会显示错误或点不动）

### 1. 角色选择场景（`Classes/Scenes/CharacterSelectScene.*` 目前是空文件）

**要做**
- 菜单「开始游戏」→ 调 `GameManager::beginCharacterSelection(playerCount, localPlayerIndex)`
- 用 `CharacterDatabase::instance().allIds()` 列出角色，`find(id)` 取 `name / description / maxHp / energy / unlocked`
- 每个槽位显示当前选择：`characterSelect().selectionOf(slot)`
- 点角色 → `characterSelect().setLocalSelection(id)`（多人时只改本地槽位）
- 开始按钮：`characterSelect().isComplete()` 才可点 → `confirmCharacterSelection(seed)`
- 成功后 `SceneRouter::goTo(GameState::MAP)`

**注意**
- 允许重复角色（默认已开），不要做"已被选走就置灰"
- `unlocked == false` 的角色要置灰
- 多人：`selectionOf` 越界返回空串；本地玩家槽位 = `localIndex()`

### 2. 手牌卡面的伤害数字

**要做**
- `CardView::setDamageResolver` 换成
  `_battle->previewDamage(handIndex, targetEnemyIndex)`
- 多敌人时：选中目标 / 悬停敌人后按该敌人重算并刷新卡面
- 全家桶卡（`ALL_ENEMY`）按每个敌人分别预览显示

**注意**
- `previewDamage` 已经包含：力量/临时力量、虚弱、敌人易伤、敌人护甲、`valueFrom`（含玻璃球成长）
- 现在 UI 里接的是 `localCharacter().outgoingDamage(base)`，**少了敌人易伤/护甲**

### 3. 结束回合按钮：预计受伤提示

**要做**
- 每帧或 `refreshStats()` 时取 `_battle->previewTotalIncomingDamage(_battle->localIndex())`
- `> 0` 时在按钮旁显示「预计受到 X 点伤害」，或按钮变红
- 单个敌人头顶可显示 `previewEnemyDamage(enemyIndex, localIndex)`

**注意**
- 多个敌人时请用 **合计** 接口（它共享同一份护甲，按敌人顺序模拟）
- 单独预览之和 ≠ 合计（护甲会被前一个敌人吃掉）

### 4. 本回合限制（LOCK）反馈

**要做**
- 出牌前检查 `_battle->localCharacter().noPlayThisTurn` / `noAttackThisTurn`：
  - `noPlay` → 所有手牌置灰
  - `noAttack` → 攻击牌置灰，技能牌正常
- 抽牌堆/抽牌动画：`noDrawThisTurn` 时显示「本回合不能抽牌」
- 回合开始时这些标记会被逻辑层清零，UI 在 `refreshStats()` 重新读即可

**注意**
- 字段在 `Character` 上是公开的：`noDrawThisTurn / noPlayThisTurn / noAttackThisTurn`
- 点击被拒时 `playCard` 返回 false，建议给不同文案（能量不足 / 本回合禁出 / 不可打出）

---

## P1 · 建议做（影响体验/正确性）

### 5. 不可打出的牌（诅咒/状态牌）

- `CardDef::hasKeyword(CardKeyword::UNPLAYABLE)` → 卡面灰化、显示「无法打出」、点击不进入出牌流程
- `status.json` 里的伤口/眩晕/燃烧已经带 `"keywords": ["UNPLAYABLE"]`，数据层已就绪

### 6. 诅咒的结算提示

- 诅咒在**回合结束仍在手牌**时生效（掉血/掉力量/掉敏捷）
- 现有 `BattleEvent` 只有伤害事件；诅咒掉血不会产生事件 → 建议 `endTurn` 后对比 HP 差值显示飘字
- 若要做更好的反馈，**依赖逻辑**：扩展 `BattleEvent` 增加 `SELF_DAMAGE / STATUS_LOST`

### 7. 玻璃球的成长数值

- 卡面描述没有占位符，当前伤害显示不出来
- **依赖逻辑**：需要新增只读接口（如 `Battle::previewCardDamage(handIndex)` 或 `cardBonusOf(uid)`）
- 备选：接目标预览 `previewDamage(handIndex, target)`，目标确定后再显示

### 8. 治疗 / 失去生命的表现区分

- `HEAL` 效果正数 = 回血（绿色 +N），负数 = 失去生命（红色 -N，会触发破裂）
- 描述文案与飘字颜色建议区分开

### 9. 护甲时机变化

- 护甲现在在**自己回合开始**清除（不再是回合结束时）
- `refreshStats()` 每帧读 `character.block` 即可，但「结束回合」瞬间不要再手动把护甲显示为 0
- 敌人护甲同理：敌人回合开始才清，UI 别在玩家回合结束时清显示

---

## P2 · 数据/资源相关（不写代码也要同步）

### 10. 卡池文件拆分

- 奖励/牌库界面从 `CardDatabase::idsOfPool(...)` 取，**不要再读 `ch1_cards.json` / `ironclad_full.json`（已删除）**
- 卡池名：`ironclad` / `silent` / `colorless` / `curse` / `status`

### 11. 角色表资源

- 新增 `Resource/data/characters/`，打包/热更要包含
- 角色最大生命不同（铁甲 80 / 静默 70），血条上限用 `character.maxHp`

### 12. 多人槽位

- 顶部/侧边显示每个玩家（`uidOf(i)`、`characterAt(i)`）
- 只能操作本地玩家手牌：`localHand()`，其它玩家只显示 `handCountOf(i)`

---

## 依赖逻辑层、UI 暂时做不了的

| 项 | 需要逻辑先提供 |
| --- | --- |
| 统一的「这张牌能不能打」查询 | `Battle::canPlay(handIndex, targetIndex)`（避免 UI 自己算费用/规则） |
| 玻璃球/成长牌的当前伤害 | `previewCardDamage(handIndex)` 或 `cardBonusOf(uid)` |
| 治疗/护甲/状态动画事件 | 扩展 `BattleEvent` |
| 本回合禁抽的抽牌表现 | 逻辑已支持，但抽牌被拦是静默的；可加事件 |
| 角色初始能量（角色表有 `energy`） | `Battle::addPlayerFromRun` 目前写死 3，需要读角色表 |

---

## 一句话清单（照着勾）

- [ ] 角色选择场景（列表 + 槽位 + 开始按钮）
- [ ] 卡面伤害预览改接 `previewDamage`
- [ ] 结束回合的预计受伤提示（`previewTotalIncomingDamage`）
- [ ] LOCK 三种限制的置灰与提示
- [ ] 不可打出的牌灰化（status.json 已带 `UNPLAYABLE`，UI 只需读关键字）
- [ ] 诅咒结算反馈（掉血飘字）
- [ ] 治疗/失去生命的颜色区分
- [ ] 奖励/牌库界面改用卡池接口
- [ ] 多人槽位与手牌可见性

---

# 第二轮 · 新逻辑对应的 UI 改动（事件系统 / 虚无 / 状态牌 / 烧牌）

> 逻辑层已完成：虚无结算、状态牌 unplayable、满手烧牌、死亡保护、8 种 `BattleEvent`。
> UI 侧**不需要改逻辑**，主要工作是「消费事件 + 处理手牌离手的几种情况」。

## P0 · 事件消费（不做会出现动画和数值对不上）

当前 `BattleScene::onEndTurn` 只收集 `PLAYER_HIT` 来播敌人攻击，`playCard` 后只看血量差。
新逻辑下一次操作会产生多种事件，需要按顺序处理：

| 事件 | UI 应该做什么 | 容易漏掉的场景 |
| --- | --- | --- |
| `PLAYER_HP_LOSS` | 玩家红色飘字 `-N`、血条动画 | 中毒回合开始扣血、自伤牌、诅咒（之前完全没有） |
| `BLOCK_GAINED` | 护甲徽章 +N、飘字 | 金属化/主宰在回合结束加的格挡 |
| `HEALED` | 玩家绿色 `+N` 飘字 | 治疗牌、遗物回血 |
| `STATUS_APPLIED` | 状态图标/层数飘字，读 `statusName` | 力量/敏捷/易伤/虚弱/中毒；敌人状态也要 |
| `CARDS_DRAWN` | 抽牌动画数量 = `amount` | **满手时不是固定 5 张**，被烧的牌要从抽牌堆飞向弃牌堆 |
| `ENEMY_HIT` | 敌人受击 + 掉血数字 | 敌人**中毒**死亡/受伤也走这个事件，发生在 `endTurn()` 的敌人阶段 |

**注意**
- `events()` 是"自上次 clear 以来的流水"，一次操作可能有好几条，建议做成小的播放队列，而不是只筛一种类型。
- `PLAYER_HP_LOSS` 的 `enemyIndex == -1`，不要按敌人下标找来源（中毒没有来源敌人）。
- 敌方中毒事件在 `endTurn()` 里产生，不是 `playCard()`，所以结束回合的动画序列要包含"敌人中毒掉血"这一步。

## P1 · 手牌与卡面

### 状态牌不可打出
- `status.json` 三张（伤口/眩晕/燃烧）现在带 `"keywords": ["UNPLAYABLE"]`
- 卡面灰化、不可拖拽、点击提示「无法打出」
- 代码已经走 `CardDef::hasKeyword(CardKeyword::UNPLAYABLE)`（上一轮改过）

### 虚无牌离手
- 回合结束虚无牌**进消耗堆**，不是弃牌堆
- UI 要区分动画落点：消耗堆 +1、手牌 -1；不要再按"弃牌"处理

### 满手抽牌
- 手牌满 10 时抽到的牌直接进弃牌堆（烧牌）
- 抽牌动画张数用 `CARDS_DRAWN` 的 `amount`，不要用"每回合固定 5 张"

## P1 · 回合开始时点

- 中毒在**玩家回合开始、抽牌之前**结算
- UI 顺序应为：回合横幅 → 中毒掉血（`PLAYER_HP_LOSS`）→ 抽牌动画（`CARDS_DRAWN`）
- 如果 UI 现在把血量重置/刷新的时机放在抽牌后，会出现"先抽牌再掉血"的错位

## P2 · 杂项

- 多人：已倒下的玩家不能再操作（`playCard` 返回 false），UI 要置灰/自动跳过，并提示「已倒下」
- 敌人不死于毒时也会产生 `ENEMY_HIT`，敌人血条动画要能接受"非出牌来源"的掉血
- 顶部牌堆数字（抽牌堆/弃牌堆/消耗堆）建议每帧或每个事件后刷新一次，避免漏事件
- 敌人贴图白色方块是老问题（资源未加载），与本次逻辑无关