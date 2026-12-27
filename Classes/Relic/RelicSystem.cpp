#include "Relic/RelicSystem.h"

#include "Battle/Battle.h"
#include "Relic/RelicDatabase.h"

#include <algorithm>

namespace {

void modifyMaxHp(int& maxHp, int& hp, int value)
{
    maxHp = std::max(1, maxHp + value);
    hp = std::min(maxHp, value > 0 ? hp + value : hp);
}

bool matchesCard(RelicCardFilter filter, CardType type)
{
    return filter == RelicCardFilter::ANY
        || (filter == RelicCardFilter::ATTACK && type == CardType::ATTACK)
        || (filter == RelicCardFilter::SKILL && type == CardType::SKILL)
        || (filter == RelicCardFilter::POWER && type == CardType::POWER);
}

bool meetsHealthCondition(int hp, int maxHp, int percent)
{
    // 交叉相乘，避免奇数生命上限导致百分比截断。
    return percent == 0 || (hp > 0 && 100LL * hp <= 1LL * maxHp * percent);
}

// 出牌和回合事件共用计数器。未达到阈值的进度由 RunState 跨战斗保留。
bool advanceCounter(RelicInstance& instance, int threshold)
{
    if (threshold == 0) return true;
    if (instance.counter < threshold - 1) {
        ++instance.counter;
        return false;
    }
    instance.counter = 0;
    return true;
}

int passiveBonus(const std::vector<RelicInstance>& relics, int RelicDef::*value)
{
    int total = 0;
    for (const auto& instance : relics) {
        if (const auto* def = findRelicDef(instance.defId)) total += def->*value;
    }
    return total;
}

} // namespace

void RelicSystem::onPickup(PlayerRunState& player, const RelicInstance& relic)
{
    const auto* def = findRelicDef(relic.defId);
    if (!def || def->trigger != RelicTrigger::ON_PICKUP) return;

    for (const auto& effect : def->effects) {
        if (effect.scope != RelicTargetScope::SELF) continue;
        switch (effect.type) {
        case RelicEffectType::GAIN_GOLD:
            player.money = std::max(0, player.money + effect.value);
            break;
        case RelicEffectType::MODIFY_MAX_HP:
            modifyMaxHp(player.maxHp, player.hp, effect.value);
            break;
        default:
            break;
        }
    }
}

int RelicSystem::computeMaxEnergyBonus(const std::vector<RelicInstance>& relics)
{
    return passiveBonus(relics, &RelicDef::passiveMaxEnergy);
}

int RelicSystem::computeDrawBonus(const std::vector<RelicInstance>& relics)
{
    return passiveBonus(relics, &RelicDef::passiveDrawPerTurn);
}

void RelicSystem::onBattleStart(RelicBattleContext& context)
{
    auto& battle = context.battle;
    for (std::size_t owner = 0; owner < battle.players.size(); ++owner) {
        trigger(battle, owner, RelicTrigger::ON_BATTLE_START, battle.turn);
    }
}

void RelicSystem::onTurnStart(RelicBattleContext& context, std::size_t ownerIndex, int turn)
{
    trigger(context.battle, ownerIndex, RelicTrigger::ON_TURN_START, turn);
}

void RelicSystem::onCardPlayed(RelicBattleContext& context, std::size_t ownerIndex, const CardDef& card)
{
    auto& battle = context.battle;
    trigger(battle, ownerIndex, RelicTrigger::ON_CARD_PLAYED, battle.turn, &card);
}

void RelicSystem::onPlayerHpLoss(RelicBattleContext& context, std::size_t ownerIndex,
                                 std::size_t attackerEnemyIndex, int lostHp)
{
    if (lostHp <= 0) return;
    auto& battle = context.battle;
    trigger(battle, ownerIndex, RelicTrigger::ON_PLAYER_HP_LOSS, battle.turn, nullptr, attackerEnemyIndex);
}

void RelicSystem::onEnemyKilled(RelicBattleContext& context, std::size_t killerPlayerIndex,
                                std::size_t enemyIndex)
{
    auto& battle = context.battle;
    if (enemyIndex >= battle.enemyList.size()) return;
    trigger(battle, killerPlayerIndex, RelicTrigger::ON_ENEMY_KILLED, battle.turn);
}

void RelicSystem::onTurnEnd(RelicBattleContext& context, std::size_t ownerIndex)
{
    auto& battle = context.battle;
    trigger(battle, ownerIndex, RelicTrigger::ON_TURN_END, battle.turn);
}

void RelicSystem::onBattleVictory(RelicBattleContext& context)
{
    auto& battle = context.battle;
    for (std::size_t owner = 0; owner < battle.players.size(); ++owner) {
        trigger(battle, owner, RelicTrigger::ON_BATTLE_VICTORY, battle.turn);
    }
}

void RelicSystem::trigger(Battle& battle, std::size_t ownerIndex, RelicTrigger event, int turn,
                          const CardDef* card, std::size_t attackerIndex)
{
    if (ownerIndex >= battle.players.size()) return;

    // 同一事件统一使用触发瞬间的血量，避免反伤击杀回血改变后续遗物的判定。
    auto& owner = battle.players[ownerIndex];
    // 多人战斗仍会轮到倒下的槽位。只跳过回合事件，保留致死一击的反伤。
    if ((event == RelicTrigger::ON_TURN_START || event == RelicTrigger::ON_TURN_END) &&
        !owner.character.alive()) return;

    const int hp = owner.character.hp;
    const int maxHp = owner.character.maxHp;
    for (auto& instance : owner.relics) {
        const auto* def = findRelicDef(instance.defId);
        if (!def || def->trigger != event || (def->firstTurnOnly && turn != 1) ||
            (def->oncePerBattle && instance.used)) {
            continue;
        }
        if (event == RelicTrigger::ON_CARD_PLAYED && (!card || !matchesCard(def->cardFilter, card->type))) {
            continue;
        }
        if (!meetsHealthCondition(hp, maxHp, def->hpPercentAtMost)) continue;
        if (!advanceCounter(instance, def->threshold)) continue;

        // 先消耗本场触发次数，再执行可能引发其它遗物事件的效果。
        if (def->oncePerBattle) instance.used = true;
        BattleEvent record;
        record.type = BattleEvent::Type::RELIC_TRIGGERED;
        record.playerIndex = static_cast<int>(ownerIndex);
        record.relicId = def->id;
        battle._events.push_back(record);

        for (const auto& effect : def->effects) {
            applyEffect(battle, effect, ownerIndex, attackerIndex);
        }
    }
}

void RelicSystem::applyEffect(Battle& battle, const RelicEffect& effect,
                               std::size_t ownerIndex, std::size_t attackerIndex)
{
    switch (effect.scope) {
    case RelicTargetScope::SELF:
        applyToPlayer(battle, effect, ownerIndex);
        break;
    case RelicTargetScope::NEXT_ALLY: {
        const auto count = battle.players.size();
        for (std::size_t offset = 1; offset < count; ++offset) {
            const auto next = (ownerIndex + offset) % count;
            if (battle.players[next].character.alive()) {
                applyToPlayer(battle, effect, next);
                return;
            }
        }
        applyToPlayer(battle, effect, ownerIndex);
        break;
    }
    case RelicTargetScope::ALL_ALLIES:
        for (std::size_t index = 0; index < battle.players.size(); ++index) {
            if (battle.players[index].character.alive()) applyToPlayer(battle, effect, index);
        }
        break;
    case RelicTargetScope::ATTACKER_ENEMY:
        applyToEnemy(battle, effect, ownerIndex, attackerIndex);
        break;
    case RelicTargetScope::ALL_ENEMIES:
        for (std::size_t index = 0; index < battle.enemyList.size(); ++index) {
            applyToEnemy(battle, effect, ownerIndex, index);
        }
        break;
    case RelicTargetScope::RANDOM_ENEMY:
        applyToEnemy(battle, effect, ownerIndex, battle.pickTargetEnemy());
        break;
    }
}

void RelicSystem::applyToPlayer(Battle& battle, const RelicEffect& effect, std::size_t playerIndex)
{
    auto& slot = battle.players[playerIndex];
    auto& character = slot.character;
    if (!character.alive() && effect.type != RelicEffectType::GAIN_GOLD &&
        effect.type != RelicEffectType::MODIFY_MAX_HP) {
        return;
    }

    switch (effect.type) {
    case RelicEffectType::BLOCK:
        battle.gainBlock(slot, effect.value);
        break;
    case RelicEffectType::DRAW:
        battle.drawCards(slot, effect.value);
        break;
    case RelicEffectType::GAIN_ENERGY:
        if (playerIndex == battle.currentPlayer && battle.phase == Phase::PLAYER) {
            character.energy += effect.value;
        } else {
            slot.pendingEnergy += effect.value;
        }
        break;
    case RelicEffectType::HEAL:
        battle.recordHpChange(static_cast<int>(playerIndex), character.heal(effect.value));
        break;
    case RelicEffectType::APPLY_STATUS:
        character.addStatus(effect.status, effect.value);
        battle.recordStatus(static_cast<int>(playerIndex), -1, effect.status, effect.value);
        break;
    case RelicEffectType::GAIN_GOLD:
        if (playerIndex < battle.run.players.size()) {
            auto& money = battle.run.players[playerIndex].money;
            money = std::max(0, money + effect.value);
        }
        break;
    case RelicEffectType::MODIFY_MAX_HP:
        modifyMaxHp(character.maxHp, character.hp, effect.value);
        break;
    case RelicEffectType::FIXED_DAMAGE:
        break;
    }
}

void RelicSystem::applyToEnemy(Battle& battle, const RelicEffect& effect,
                                std::size_t ownerIndex, std::size_t enemyIndex)
{
    if (enemyIndex >= battle.enemyList.size()) return;
    auto& enemy = battle.enemyList[enemyIndex];
    if (!enemy.alive()) return;

    if (effect.type == RelicEffectType::FIXED_DAMAGE) {
        battle.damageEnemyFixed(enemy, effect.value, ownerIndex);
    } else if (effect.type == RelicEffectType::APPLY_STATUS) {
        enemy.addStatus(effect.status, effect.value);
        battle.recordStatus(-1, static_cast<int>(enemyIndex), effect.status, effect.value);
    }
}
