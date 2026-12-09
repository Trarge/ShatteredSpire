#ifndef RELIC_SYSTEM_H
#define RELIC_SYSTEM_H

#include <cstddef>
#include <vector>

#include "Relic/RelicDef.h"
#include "Relic/RelicInstance.h"

class Battle;
struct PlayerRunState;

struct RelicBattleContext
{
    Battle& battle;
};

class RelicSystem
{
public:
    static void onPickup(PlayerRunState& player, const RelicInstance& relic);
    static int computeMaxEnergyBonus(const std::vector<RelicInstance>& relics);
    static int computeDrawBonus(const std::vector<RelicInstance>& relics);

    static void onBattleStart(RelicBattleContext& context);
    static void onTurnStart(RelicBattleContext& context, std::size_t ownerIndex, int turn);
    static void onCardPlayed(RelicBattleContext& context, std::size_t ownerIndex, const CardDef& card);
    static void onPlayerHpLoss(RelicBattleContext& context, std::size_t ownerIndex,
        std::size_t attackerEnemyIndex, int lostHp);
    static void onEnemyKilled(RelicBattleContext& context, std::size_t killerPlayerIndex,
        std::size_t enemyIndex);
    static void onTurnEnd(RelicBattleContext& context, std::size_t ownerIndex);
    static void onBattleVictory(RelicBattleContext& context);

private:
    static void trigger(Battle& battle, std::size_t ownerIndex, RelicTrigger event, int turn,
                        const CardDef* card = nullptr, std::size_t attackerIndex = 0);
    static void applyEffect(Battle& battle, const RelicEffect& effect,
                            std::size_t ownerIndex, std::size_t attackerIndex);
    static void applyToPlayer(Battle& battle, const RelicEffect& effect, std::size_t playerIndex);
    static void applyToEnemy(Battle& battle, const RelicEffect& effect,
                             std::size_t ownerIndex, std::size_t enemyIndex);
};

#endif // RELIC_SYSTEM_H
