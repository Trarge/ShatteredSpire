// PowerHooks.h —— 能力牌（POWER）与诅咒的触发规则
//
// 设计目的：Battle 只负责"在正确时机调用"，具体每个能力做什么集中在本模块。
// 新增一张能力牌时，只需要在 PowerHooks.cpp 对应函数里加一行，不用改 Battle。
//
// 触发时机：
//   onTurnStart   玩家回合开始（能量回满之后）
//   onTurnEnd     玩家回合结束（清护甲之后，格挡能保留到敌方回合）
//   onGainBlock   获得格挡后（主宰）
//   onLoseHp      失去生命后（破裂；中毒、自伤、诅咒都会走这里）
//   onExhaust     有牌被消耗后（无痛 / 黑暗之拥）
//   onCardDrawn   每次抽牌后（进化 / 火焰吐息，内部只对状态/诅咒生效）
//   onAttackPlayed 打出一张攻击牌后（暴怒）
//
// 注意：这些函数里调用 battle.gainBlock / loseHp 等会再次进入对应 hook，
// 所以规则实现必须避免"自我触发"（例如主宰只会造成伤害，不会再获得格挡）。
#ifndef POWER_HOOKS_H
#define POWER_HOOKS_H

class Battle;
struct PlayerSlot;
struct CardInstance;

class PowerHooks {
public:
    static PowerHooks& instance();

    void onTurnStart(Battle& battle, PlayerSlot& slot);
    void onTurnEnd(Battle& battle, PlayerSlot& slot);
    void onGainBlock(Battle& battle, PlayerSlot& slot, int amount);
    void onLoseHp(Battle& battle, PlayerSlot& slot, int amount);
    void onExhaust(Battle& battle, PlayerSlot& slot);
    void onCardDrawn(Battle& battle, PlayerSlot& slot, const CardInstance& drawn);
    void onAttackPlayed(Battle& battle, PlayerSlot& slot);

private:
    PowerHooks() = default;
};

#endif
