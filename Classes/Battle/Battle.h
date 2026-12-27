#ifndef BATTLE_H
#define BATTLE_H

#include <vector>
#include "Core/RunState.h"
#include "Core/Rng.h"
#include "Card/CardInstance.h"
#include "Card/CardDatabase.h"
#include "Enemy/Enemy.h"
#include "Enemy/EnemyDef.h"
#include "Character/Character.h"

enum class Phase{
    PLAYER,
    ENEMY,
    VICTORY,
    DEFEAT
};

struct BattleResult{
    bool victory = false;
    int hpLeft = 0;
    int goldEarned = 0;
};

/**
 * 一次伤害事件。UI 靠它按顺序播放"敌人 A 打你 → 敌人 B 打你"。
 * 只记录结果，不参与任何规则计算。
 */
struct BattleEvent
{
    enum class Type {
        ENEMY_HIT,       // 敌人受伤（enemyIndex / amount / blocked）
        PLAYER_HIT,      // 玩家被敌人攻击（playerIndex / enemyIndex / amount / blocked）
        PLAYER_HP_LOSS,  // 玩家直接失去生命：中毒、自伤、诅咒（不经过格挡）
        BLOCK_GAINED,    // 获得格挡（playerIndex / amount）
        HEALED,          // 回复生命（playerIndex / amount）
        STATUS_APPLIED,  // 上状态（playerIndex 或 enemyIndex / statusName / amount）
        CARDS_DRAWN,     // 抽牌（playerIndex / amount）
        RELIC_TRIGGERED
    };

    Type type = Type::PLAYER_HIT;
    int  enemyIndex = -1;    // 相关敌人下标
    int  playerIndex = -1;   // 相关玩家下标
    int  amount = 0;         // 数值（掉血量/格挡量/治疗量/状态层数/抽牌数）
    int  blocked = 0;        // 本次被护甲吸收的伤害（UI 用来实时扣护甲）
    std::string statusName;  // STATUS_APPLIED 的状态名：STRENGTH/WEAK/VULNERABLE/...
    std::string relicId;

    bool triggersHitFeedback() const
    {
        return ((type == Type::PLAYER_HIT || type == Type::ENEMY_HIT) && amount >= 0)
            || (type == Type::PLAYER_HP_LOSS && amount > 0);
    }
};

/**
 * 单个玩家在战斗中的完整状态：角色数值 + 四个牌堆。
 * 每个玩家一副牌（draw/discard/exhaust/hand 都是独立的）。
 */
struct PlayerSlot {
    Character character;
    std::vector<CardInstance> hand;
    std::vector<CardInstance> draw;
    std::vector<CardInstance> discard;
    std::vector<CardInstance> exhaust;
    std::vector<RelicInstance> relics;
    int pendingEnergy = 0;
    int bonusDrawPerTurn = 0;
};

/**
 * 多人战斗：
 *   * players[i]  —— 第 i 个玩家（角色数值 + 自己的四个牌堆）
 *   * enemyList   —— 共享的敌人
 *   * 回合制：currentPlayer 轮流行动，全员结束回合后敌人才行动
 */
class Battle{
public:
    Battle(RunState& runState, std::uint32_t seed);

    // 加入一个玩家：角色状态 + 他这副牌（牌组副本，不会被战斗改乱）
    void addPlayer(const Character& c, const std::vector<CardInstance>& deck);

    // 从 RunState 的第 runIndex 个玩家建战斗角色：hp/maxHp/uid/牌组都取自 RunState
    void addPlayerFromRun(std::size_t runIndex);
    void addPlayersFromRun();                       // 全部玩家
    void addEnemy(const Enemy& enemy);
    void start();

    bool playCard(std::size_t handIndex, int targetIndext = -1);
    void drawToHand(int n);                  // 给当前行动玩家抽牌
    void endTurn();                          // 当前玩家结束回合
    bool finished() const;
    BattleResult result() const;

    // 把 v1 开头的 n 张牌移到 v2 末尾（n = 0 表示全部）
    void moveCards(std::vector<CardInstance>& v1,
        std::vector<CardInstance>& v2,
        int n = 0);

    // ---- 本地玩家（联机时由服务器分配；单机 = 0）----
    void setLocalPlayer(std::size_t index);
    std::size_t localIndex() const;
    const Character& localCharacter() const;
    const std::vector<CardInstance>& localHand() const;   // 只有自己的手牌该给 UI 画

    // ---- UI ----
    const std::vector<CardInstance>& hand() const;            // 当前行动玩家的手牌
    const std::vector<CardInstance>& handOf(std::size_t i) const;

    // 【调试/观战接口】查看任意玩家手牌；联机正式版服务器必须裁剪成空表
    std::size_t handCountOf(std::size_t i) const;
    std::size_t drawCountOf(std::size_t i) const;
    std::size_t discardCountOf(std::size_t i) const;
    std::size_t exhaustCountOf(std::size_t i) const;

    // 牌堆内容（给「查看牌堆」用）。下标越界时返回空表。
    const std::vector<CardInstance>& drawPileOf(std::size_t i) const;
    const std::vector<CardInstance>& discardPileOf(std::size_t i) const;
    const std::vector<CardInstance>& exhaustPileOf(std::size_t i) const;
    const std::vector<RelicInstance>& relicsOf(std::size_t i) const;

    const std::vector<Enemy>& enemies() const;
    std::size_t characterCount() const;
    std::size_t activeIndex() const;
    const Character& characterAt(std::size_t i) const;
    std::uint32_t uidOf(std::size_t i) const;          // 第 i 个玩家的唯一 uid
    int indexOfUid(std::uint32_t uid) const;           // 按 uid 找下标，找不到返回 -1
    const Character& activeCharacter() const;

    // 敌人当前意图（UI 画头顶的剑/盾/加号）；没有模板时返回 nullptr
    const EnemyAction* enemyIntent(std::size_t enemyIndex) const;

    // 本次操作产生的伤害事件（按发生顺序），UI 用来逐段播放动画
    const std::vector<BattleEvent>& events() const { return _events; }
    void clearEvents() { _events.clear(); }

    // ---- 伤害预览（只读，不改变任何状态；UI 选目标时显示“实际能打多少”）----
    // 计算链与真实结算一致：基础值(+valueFrom) -> 力量/虚弱 -> 敌人易伤 -> 扣目标格挡
    struct DamagePreview {
        int damage = 0;
        int blocked = 0;
        int hpLoss = 0;
    };
    DamagePreview previewAttack(const CardInstance& inst, std::size_t enemyIndex) const;
    int previewDamage(const CardInstance& inst, std::size_t enemyIndex) const;
    int previewDamage(std::size_t handIndex, std::size_t enemyIndex) const;

    // ---- 敌方伤害预览（只读，不改变任何状态；UI 用在“结束回合”提示上）----
    // 返回该敌人本次意图打到该玩家身上「实际会掉多少血」（已算敌人力量/虚弱、玩家易伤/格挡、多段）
    int previewEnemyDamage(std::size_t enemyIndex, std::size_t playerIndex) const;
    // 所有敌人本次意图对该玩家的合计掉血（共享同一份格挡，按敌人顺序模拟）
    int previewTotalIncomingDamage(std::size_t playerIndex) const;

    // ---- 规则模块（PowerHooks / 诅咒）可调用的动作 ----
    void gainBlock(PlayerSlot& slot, int amount);        // 获得格挡（会触发主宰）
    void loseHp(PlayerSlot& slot, int amount);           // 失去生命（会触发破裂）
    void drawCards(PlayerSlot& slot, int n);             // 给指定玩家抽牌
    bool damageRandomEnemy(int amount);                  // 对随机存活敌人造成伤害
    bool damageAllEnemies(int amount);                   // 对所有存活敌人造成伤害
    void applyStatusToAllEnemies(StatusType status, int stacks);
    int discardCards(PlayerSlot& slot, int count, const std::string& filter = "");
    void addCardToHand(PlayerSlot& slot, const std::string& cardId, int count = 1, bool upgraded = false);

    int getEnergy() const;        // 当前玩家剩余能量
    int getPlayerBlock() const;   // 当前玩家格挡
    Phase getPhase() const;
    int getTurn() const;
    bool dealAllAtStart = false;  // 测试开关：开局把整副牌都发到手牌（默认关闭）

    // 联机客户端镜像房主快照：只覆盖数据，不执行任何卡牌或回合规则。
    void applyNetworkMirror(std::vector<PlayerSlot> newPlayers,
                            std::vector<Enemy> newEnemies,
                            Phase newPhase,
                            std::size_t activePlayer,
                            int newTurn,
                            int newPlayersEnded,
                            std::size_t keepLocalPlayer);

private:
    friend class RelicSystem;
    friend class PowerHooks;
    void recordStatus(int player, int enemy, const std::string& name, int amount);
    void recordStatus(int player, int enemy, StatusType status, int amount);
    void recordHpChange(int player, int delta);

    PlayerSlot& current();
    const PlayerSlot& current() const;
    bool allPlayersDown() const;
    void syncRunState();                       // 把战斗中的玩家状态写回 RunState
    void beginPlayerTurn();
    void finishCardPlay(const CardDef& def);

    void resolveEffect(const CardDef& def, const CardEffect& e, bool upgraded, int targetIndex);
    void exhaustCard(PlayerSlot& slot, const CardInstance& card);  // 进消耗堆 + 哨卫等被消耗触发
    void discountBloodForBlood(PlayerSlot& slot);        // 血债血偿：失去一次生命，本场费用 -1
    void applyHandCurses(PlayerSlot& slot);              // 回合结束时手上的诅咒结算
    void applyPlayerPoison(PlayerSlot& slot);            // 回合开始：中毒扣血（无视格挡）后层数 -1
    void applyEnemyPoison(Enemy& enemy);                 // 敌人回合开始：中毒扣血后层数 -1
    void discardCard(PlayerSlot& slot, const CardInstance& card); // 弃一张牌并触发被弃效果
    void resetTurnCardModifiers(PlayerSlot& slot);       // 清除本回合产生的费用修改
    int  playerIndexOf(const PlayerSlot& slot) const;     // PlayerSlot -> 玩家下标（找不到 -1）
    std::size_t pickTargetEnemy();                       // 随机一个活着的敌人

    void damageEnemy(Enemy& enemy, int base);
    void damageEnemyFixed(Enemy& enemy, int amount, std::size_t killerPlayerIndex);
    void recordEnemyHit(Enemy& enemy, int lost, bool wasAlive, std::size_t killerPlayerIndex);
    // TRANSFORM：把角色某个属性加减 delta（属性名见 CardEffect::attribute）
    void applyTransform(Character& c, const std::string& attr, int delta);
    void enemyAttack(Enemy& enemy, std::size_t target, int base);
    int actionIndexForRound(int round, const std::string& defId) const;   // (round-1) % actions.size()
    void executeEnemyAction(Enemy& enemy);          // 按 def.actions 循环执行
    std::size_t pickTargetPlayer();            // 随机挑一个活着的玩家
    void checkBattleEnd();

private:
    RunState& run;
    Rng rng;

    std::vector<PlayerSlot> players;
    std::vector<Enemy> enemyList;
    std::vector<BattleEvent> _events;   // 伤害事件流水，UI 用完自己 clear
    int currentX = 0;                   // X 费牌本次的 X（打出时确定）
    std::uint32_t currentCardUid = 0;   // 本次打出的卡实例 uid（CARD_BONUS / GROW 用）

    std::size_t currentPlayer = 0;   // 当前行动玩家（回合顺序）
    std::size_t localPlayer   = 0;   // 本地客户端对应的玩家（联机时由服务器指定）
    int playersEnded = 0;            // 本轮已结束回合的人数
    std::uint32_t nextPlayerUid = 1;  // 自动分配 uid 用
    int cardPerTurn = 5;
    int turn = 0;
    Phase phase = Phase::PLAYER;
    int cardsPlayedThisTurn = 0;   // 常态诅咒：每回合出牌计数
    int damageDealtThisCard = 0;   // 收割：本次出牌造成的总掉血
    int currentCardBattleBonus = 0; // 当前打出的牌在本场战斗中的伤害修正
};
#endif
