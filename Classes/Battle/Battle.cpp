#include "Battle.h"
#include "Rules/PowerHooks.h"
#include "Character/CharacterDatabase.h"
#include "Relic/RelicSystem.h"
#include "Enemy/EnemyDatabase.h"
#include <cocos2d.h>
#include <algorithm>

USING_NS_CC;

namespace {

// StatusType -> 属性名（TRANSFORM 的 attribute 为空时用）
const char* statusName(StatusType t)
{
    switch (t) {
    case StatusType::STRENGTH:   return "STRENGTH";
    case StatusType::DEXTERITY:  return "DEXTERITY";
    case StatusType::VULNERABLE: return "VULNERABLE";
    case StatusType::WEAK:       return "WEAK";
    case StatusType::POISON:     return "POISON";
    }
    return "STRENGTH";
}

// 日志用：取某属性当前值
std::string describeAttribute(const Character& c, const std::string& attr)
{
    int v = 0;
    if      (attr == "STRENGTH")   v = c.strength;
    else if (attr == "DEXTERITY")  v = c.dexterity;
    else if (attr == "VULNERABLE") v = c.vulnerable;
    else if (attr == "WEAK")       v = c.weak;
    else if (attr == "POISON")     v = c.poison;
    else if (attr == "MAX_HP" || attr == "MAX_HEALTH") v = c.maxHp;
    else if (attr == "HP")         v = c.hp;
    else if (attr == "MAX_ENERGY") v = c.maxEnergy;
    else if (attr == "ENERGY")     v = c.energy;
    else if (attr == "BLOCK")      v = c.block;
    return std::to_string(v);
}

} // namespace

Battle::Battle(RunState& runState, std::uint32_t seed)
    :   run(runState), rng(seed){}


// ------------游戏准备----------------
void Battle::addPlayer(const Character& c, const std::vector<CardInstance>& deck)
{
    PlayerSlot slot;
    slot.character = c;
    slot.draw      = deck;          // 牌组副本

    // 防呆：hp 不能超过 maxHp、也不能是负数（Character 的默认值是 80，只改 maxHp 时会不匹配）
    if (slot.character.maxHp <= 0) slot.character.maxHp = 80;
    slot.character.hp = std::max(0, std::min(slot.character.hp, slot.character.maxHp));

    // uid：没给就分配；和已有玩家撞号也重新分配（两人选同一角色时必须能区分）
    if (slot.character.uid == 0) slot.character.uid = nextPlayerUid;
    for (const auto& p : players) {
        if (p.character.uid == slot.character.uid) { slot.character.uid = 0; break; }
    }
    if (slot.character.uid == 0) {
        do { slot.character.uid = nextPlayerUid++; }
        while (std::any_of(players.begin(), players.end(),
                           [&](const PlayerSlot& p) { return p.character.uid == slot.character.uid; }));
    } else if (slot.character.uid >= nextPlayerUid) {
        nextPlayerUid = slot.character.uid + 1;
    }

    players.push_back(std::move(slot));
}

void Battle::addEnemy(const Enemy& enemy)
{
    enemyList.push_back(enemy);
}


void Battle::start(){
    if (players.empty()) {          // 兜底：至少一个玩家
        players.push_back(PlayerSlot());
    }

    for (auto& p : players) {
        p.hand.clear();
        p.discard.clear();
        p.exhaust.clear();
        rng.shuffle(p.draw);        // 每人独立洗牌（同一 seed 下结果确定）
        // 固有（INNATE）：排到抽牌堆顶（front 先抽），保证进起手牌
        std::stable_partition(p.draw.begin(), p.draw.end(), [](const CardInstance& c) {
            const CardDef* d = CardDatabase::instance().find(c.defId);
            return d && d->hasKeyword(CardKeyword::INNATE, c.upgraded);
        });
        for (auto& c : p.draw) c.turnModifier = 0;
        p.character.resetForBattle();
        p.pendingEnergy = 0;
        for (auto& relic : p.relics) relic.used = false;
    }

    currentPlayer = 0;
    localPlayer   = (localPlayer < players.size()) ? localPlayer : 0;
    playersEnded  = 0;
    turn          = 1;
    phase         = Phase::PLAYER;

    RelicBattleContext context{*this};
    RelicSystem::onBattleStart(context);
    beginPlayerTurn();
    if (!enemyList.empty()) checkBattleEnd();

    CCLOG("[Battle] 开始：%zu 名玩家，%zu 个敌人", players.size(), enemyList.size());
    for (std::size_t i = 0; i < players.size(); ++i) {
        CCLOG("  玩家%zu %s：抽牌堆 %zu，手牌 %zu，HP %d/%d",
              i, players[i].character.name.c_str(), players[i].draw.size(),
              players[i].hand.size(), players[i].character.hp, players[i].character.maxHp);
    }
}

bool Battle::finished() const {
    return (phase == Phase::VICTORY || phase == Phase::DEFEAT);
}

BattleResult Battle::result() const {
    BattleResult r;
    r.hpLeft = players.empty() ? run.totalHp() : players[0].character.hp;
    r.victory = (phase == Phase::VICTORY);
    r.goldEarned = 0;               // TODO: 奖励系统
    return r;
}

// ---------------- 访问 ----------------

PlayerSlot& Battle::current() {
    static PlayerSlot dummy;
    if (players.empty()) return dummy;
    if (currentPlayer >= players.size()) currentPlayer = 0;
    return players[currentPlayer];
}

const PlayerSlot& Battle::current() const {
    static const PlayerSlot dummy;
    if (players.empty()) return dummy;
    return players[std::min(currentPlayer, players.size() - 1)];
}

const std::vector<CardInstance>& Battle::hand() const { return current().hand; }

const std::vector<CardInstance>& Battle::handOf(std::size_t i) const {
    static const std::vector<CardInstance> kEmpty;
    return (i < players.size()) ? players[i].hand : kEmpty;
}

std::size_t Battle::handCountOf(std::size_t i) const {
    return (i < players.size()) ? players[i].hand.size() : 0;
}

std::size_t Battle::drawCountOf(std::size_t i) const {
    return (i < players.size()) ? players[i].draw.size() : 0;
}

std::size_t Battle::discardCountOf(std::size_t i) const {
    return (i < players.size()) ? players[i].discard.size() : 0;
}

std::size_t Battle::exhaustCountOf(std::size_t i) const {
    return (i < players.size()) ? players[i].exhaust.size() : 0;
}

const std::vector<CardInstance>& Battle::drawPileOf(std::size_t i) const {
    static const std::vector<CardInstance> kEmpty;
    return (i < players.size()) ? players[i].draw : kEmpty;
}

const std::vector<CardInstance>& Battle::discardPileOf(std::size_t i) const {
    static const std::vector<CardInstance> kEmpty;
    return (i < players.size()) ? players[i].discard : kEmpty;
}

const std::vector<CardInstance>& Battle::exhaustPileOf(std::size_t i) const {
    static const std::vector<CardInstance> kEmpty;
    return (i < players.size()) ? players[i].exhaust : kEmpty;
}

const std::vector<RelicInstance>& Battle::relicsOf(std::size_t i) const {
    static const std::vector<RelicInstance> kEmpty;
    return (i < players.size()) ? players[i].relics : kEmpty;
}

const std::vector<Enemy>& Battle::enemies() const { return enemyList; }
std::size_t Battle::characterCount() const { return players.size(); }
std::size_t Battle::activeIndex() const { return currentPlayer; }

std::uint32_t Battle::uidOf(std::size_t i) const {
    return (i < players.size()) ? players[i].character.uid : 0;
}

int Battle::indexOfUid(std::uint32_t uid) const {
    for (std::size_t i = 0; i < players.size(); ++i)
        if (players[i].character.uid == uid) return (int)i;
    return -1;
}

const Character& Battle::characterAt(std::size_t i) const {
    static const Character kDummy;
    return (i < players.size()) ? players[i].character : kDummy;
}

const Character& Battle::activeCharacter() const { return current().character; }

int Battle::getEnergy() const { return current().character.energy; }
int Battle::getPlayerBlock() const { return current().character.block; }
Phase Battle::getPhase() const { return phase; }
int Battle::getTurn() const { return turn; }

void Battle::applyNetworkMirror(std::vector<PlayerSlot> newPlayers,
                                std::vector<Enemy> newEnemies,
                                Phase newPhase,
                                std::size_t activePlayer,
                                int newTurn,
                                int newPlayersEnded,
                                std::size_t keepLocalPlayer)
{
    // 仅供 NetworkBattleBridge 在成员收到房主 snapshot 后调用。
    // 这里只搬运数据，不触发任何卡牌、遗物或回合逻辑，避免客户端二次结算。
    players = std::move(newPlayers);
    enemyList = std::move(newEnemies);
    phase = newPhase;
    currentPlayer = activePlayer < players.size() ? activePlayer : 0;
    turn = newTurn;
    playersEnded = newPlayersEnded;
    localPlayer = keepLocalPlayer < players.size() ? keepLocalPlayer : 0;
}

void Battle::setLocalPlayer(std::size_t index) {
    localPlayer = (index < players.size()) ? index : 0;
}

std::size_t Battle::localIndex() const { return localPlayer; }
const Character& Battle::localCharacter() const { return characterAt(localPlayer); }
const std::vector<CardInstance>& Battle::localHand() const { return handOf(localPlayer); }

bool Battle::allPlayersDown() const {
    for (const auto& p : players) if (p.character.alive()) return false;
    return true;
}

void Battle::syncRunState() {
    for (std::size_t i = 0; i < players.size(); ++i) {
        if (i < run.players.size()) {
            run.players[i].hp    = players[i].character.hp;
            run.players[i].maxHp = players[i].character.maxHp;
            run.players[i].uid   = players[i].character.uid;
            run.players[i].relics = players[i].relics;
        }
    }
}

// ---------------- 回合流程 ----------------

void Battle::beginPlayerTurn()
{
    auto& slot = current();
    cardsPlayedThisTurn = 0;               // 常态：每回合重置出牌计数
    damageDealtThisCard = 0;
    const int openingBlock = slot.character.block;
    slot.character.startTurn();
    // 首回合前没有上一回合，保留开战或队友赋予的格挡。
    if (turn == 1) slot.character.block = openingBlock;
    resetTurnCardModifiers(slot);

    // 静默猎手：下回合生效的格挡 / 能量 / 抽牌 / 双倍伤害
    if (const int nextBlock = slot.character.power("next_turn_block")) {
        slot.character.addPower("next_turn_block", -nextBlock);
        gainBlock(slot, nextBlock);
    }

    applyPlayerPoison(slot);          // 回合开始：中毒先扣血（无视格挡）

    const int extraEnergy = slot.character.power("next_turn_energy");
    if (extraEnergy > 0) {
        slot.character.addPower("next_turn_energy", -extraEnergy);
    }
    const int extraDraw = slot.character.power("next_turn_draw");
    if (extraDraw > 0) {
        slot.character.addPower("next_turn_draw", -extraDraw);
    }
    if (const int nextDouble = slot.character.power("next_turn_double_damage")) {
        slot.character.addPower("next_turn_double_damage", -nextDouble);
        slot.character.addPower("double_damage_turn", nextDouble);
    }

    slot.character.energy += slot.pendingEnergy;
    slot.character.energy += std::max(0, extraEnergy);
    slot.pendingEnergy = 0;
    PowerHooks::instance().onTurnStart(*this, slot);

    // 梦魇：上回合选中的牌，此时将复制加入手牌
    if (slot.character.nightmareCount > 0 && !slot.character.nightmareCardId.empty()) {
        for (int i = 0; i < slot.character.nightmareCount && slot.hand.size() < 10; ++i) {
            slot.hand.push_back(CardDatabase::instance().makeInstance(
                slot.character.nightmareCardId, slot.character.nightmareUpgraded));
        }
        slot.character.nightmareCardId.clear();
        slot.character.nightmareUpgraded = false;
        slot.character.nightmareCount = 0;
    }

    if (turn == 1 && dealAllAtStart) {
        // 测试模式：整副牌直接进手牌（绕过 10 张上限和抽牌堆）
        moveCards(slot.draw, slot.hand);
    } else {
        drawToHand(cardPerTurn + slot.bonusDrawPerTurn + std::max(0, extraDraw));
    }

    RelicBattleContext context{*this};
    RelicSystem::onTurnStart(context, currentPlayer, turn);
    syncRunState();
}

void Battle::endTurn() {
    if(phase != Phase::PLAYER)  return;

    PlayerSlot& slot = current();
    applyHandCurses(slot);                    // 回合结束：手上的诅咒生效
    if (allPlayersDown()) { phase = Phase::DEFEAT; syncRunState(); return; }
    // 勒脖只持续到当前行动玩家的回合结束
    for (auto& enemy : enemyList) enemy.choke = 0;
    // 虚无：回合结束仍留在手里 -> 进消耗堆（会触发耗牌类能力）
    std::vector<CardInstance> ethereal;
    for (auto it = slot.hand.begin(); it != slot.hand.end(); ) {
        const CardDef* d = CardDatabase::instance().find(it->defId);
        if (d && d->hasKeyword(CardKeyword::ETHEREAL, it->upgraded)) {
            ethereal.push_back(*it);
            it = slot.hand.erase(it);
        } else {
            ++it;
        }
    }
    for (const auto& c : ethereal) {
        const CardDef* d = CardDatabase::instance().find(c.defId);
        CCLOG("[Battle] 虚无「%s」被消耗", d ? d->name.c_str() : c.defId.c_str());
        exhaustCard(slot, c);
        if (allPlayersDown()) { phase = Phase::DEFEAT; syncRunState(); return; }
    }

    // 深谋远虑：随机保留最多 N 张手牌（无选择界面）
    std::vector<CardInstance> retained;
    const int retainCount = std::min<int>(
        std::max(0, slot.character.power("well_laid_plans")),
        static_cast<int>(slot.hand.size()));
    for (int k = 0; k < retainCount; ++k) {
        const int pick = rng.range(0, static_cast<int>(slot.hand.size()) - 1);
        retained.push_back(slot.hand[static_cast<std::size_t>(pick)]);
        slot.hand.erase(slot.hand.begin() + pick);
    }
    // 弃掉剩余手牌并触发被弃效果（战术家 / 反射等）
    discardCards(slot, 0, "");
    for (auto& card : retained) slot.hand.push_back(card);
    slot.character.endTurn(turn);              // 清护甲、状态递减、清理到期的临时力量/敏捷
    PowerHooks::instance().onTurnEnd(*this, slot);
    slot.character.powers.erase("rage");         // 暴怒只在本回合生效
    slot.character.powers.erase("double_tap");   // 双发只在本回合生效
    slot.character.powers.erase("burst");        // 爆发只在本回合生效
    slot.character.powers.erase("double_damage_turn"); // 幻影杀手只在下回合生效
    RelicBattleContext context{*this};
    RelicSystem::onTurnEnd(context, currentPlayer);
    checkBattleEnd();
    if (finished()) return;
    ++playersEnded;

    // 还有玩家没行动 -> 下一个
    if (playersEnded < (int)players.size()) {
        ++currentPlayer;
        beginPlayerTurn();
        checkBattleEnd();
        return;
    }

    // 全员结束 -> 敌人行动
    phase = Phase::ENEMY;

    // 敌人回合开始：所有敌人先清护甲，再统一结算中毒（都在任何敌人行动之前）
    for (auto& enemy : enemyList) {
        enemy.startTurn();
        applyEnemyPoison(enemy);
    }

    for (auto& enemy : enemyList) {
        if (!enemy.alive()) continue;         // 毒死了就不行动

        executeEnemyAction(enemy);            // 按 def.actions 循环执行（几动一循环）
        enemy.endTurn();                      // 回合类状态递减（护甲保留到玩家回合）

        if (allPlayersDown()) { phase = Phase::DEFEAT; syncRunState(); return; }
        checkBattleEnd();
        if (finished()) return;
    }

    // 新一轮
    playersEnded  = 0;
    currentPlayer = 0;
    ++turn;
    phase = Phase::PLAYER;
    beginPlayerTurn();
    checkBattleEnd();
}

void Battle::drawToHand(int n){
    drawCards(current(), n);
}

// 给指定玩家抽牌（不切换 current）
void Battle::drawCards(PlayerSlot& slot, int n){
    if (slot.character.noDrawThisTurn) return;   // 本回合不能再抽牌

    int drawn = 0;
    for (int i = 0; i < n; ++i){
        if (slot.draw.empty()){
            if (slot.discard.empty()) break;      // 这套牌抽干了
            moveCards(slot.discard, slot.draw);   // 弃牌堆洗回抽牌堆
            rng.shuffle(slot.draw);
        }
        if (slot.hand.size() >= 10){
            // 手牌已满：这张牌直接进弃牌堆（烧掉），然后继续抽下一张
            slot.discard.push_back(slot.draw.front());
            slot.draw.erase(slot.draw.begin());
            continue;
        }
        slot.hand.push_back(slot.draw.front());
        slot.draw.erase(slot.draw.begin());
        ++drawn;
        const CardInstance drawnCard = slot.hand.back();
        PowerHooks::instance().onCardDrawn(*this, slot, drawnCard);      // 进化 / 火焰吐息
        // 无尽苦痛：抽到时将一张复制加入手牌
        if (drawnCard.defId == "endless_agony") {
            CardInstance copy = CardDatabase::instance().makeInstance(drawnCard.defId, drawnCard.upgraded);
            if (slot.hand.size() < 10) slot.hand.push_back(copy);
            else slot.discard.push_back(copy);
            CCLOG("[Battle] 无尽苦痛：抽到时加入一张复制");
        }
    }

    if (drawn > 0) {
        BattleEvent ev;
        ev.type        = BattleEvent::Type::CARDS_DRAWN;
        ev.playerIndex = playerIndexOf(slot);
        ev.amount      = drawn;
        _events.push_back(ev);
    }
}

void Battle::moveCards(std::vector<CardInstance>& v1,
    std::vector<CardInstance>& v2,
    int n){

    if(n < 0)  return;

    if(n == 0 || n > (int)v1.size())  n = (int)v1.size();

    for(int i = 0; i < n; ++i){
        v2.push_back(v1[i]);
    }
    v1.erase(v1.begin(), v1.begin() + n);
    return;
}

// 进消耗堆 + 触发被消耗时效果（哨卫）与能力（无痛 / 黑暗之拥等）
void Battle::exhaustCard(PlayerSlot& slot, const CardInstance& card){
    const CardDef* d = CardDatabase::instance().find(card.defId);
    slot.exhaust.push_back(card);
    if (d && d->uid == "ic_sentinel") {
        const int gain = card.upgraded ? 3 : 2;
        slot.character.energy += gain;
        CCLOG("[Battle] 哨卫被消耗：%s 获得 %d 点能量", slot.character.name.c_str(), gain);
    }
    PowerHooks::instance().onExhaust(*this, slot);
}

// 出牌：handIndex 为当前玩家手牌序号，targetIndex 为敌人序号（-1 = 无目标/自己）
bool Battle::playCard(std::size_t handIndex, int targetIndex){
    if(phase != Phase::PLAYER)  return false;

    PlayerSlot& slot = current();
    if (!slot.character.alive())        return false;   // 已倒下的玩家不能再出牌
    if(handIndex >= slot.hand.size())   return false;

    const CardInstance inst = slot.hand[handIndex];
    const CardDef* def = CardDatabase::instance().find(inst.defId);
    if(!def){
        CCLOG("未知卡牌 id：%s", inst.defId.c_str());
        return false;
    }

    if (def->hasKeyword(CardKeyword::UNPLAYABLE, inst.upgraded)) {
        CCLOG("[Battle] 「%s」不可打出", def->name.c_str());
        return false;
    }
    if (slot.character.noPlayThisTurn) {
        CCLOG("[Battle] 本回合不能再出牌");
        return false;
    }
    if (slot.character.noAttackThisTurn && def->type == CardType::ATTACK) {
        CCLOG("[Battle] 本回合不能再打攻击牌");
        return false;
    }
    // 卡牌可打出条件
    if (def->condition == "ONLY_ATTACKS_IN_HAND") {
        for (const auto& c : slot.hand) {
            const CardDef* cd = CardDatabase::instance().find(c.defId);
            if (cd && cd->type != CardType::ATTACK) {
                CCLOG("[Battle] 「%s」需要手牌里全是攻击牌", def->name.c_str());
                return false;
            }
        }
    }
    if (def->condition == "DRAW_PILE_EMPTY" && !slot.draw.empty()) {
        CCLOG("[Battle] 「%s」需要抽牌堆为空时才能打出", def->name.c_str());
        return false;
    }
    // 诅咒「常态」：在手牌中时，本回合最多打出 3 张牌
    if (def->uid != "ic_normality") {
        for (const auto& c : slot.hand) {
            if (c.defId == "ic_normality" && cardsPlayedThisTurn >= 3) {
                CCLOG("[Battle] 诅咒「常态」：本回合最多只能打出 3 张牌");
                return false;
            }
        }
    }

    if(def->target == TargetType::SINGLE_ENEMY){
        if(targetIndex < 0 || targetIndex >= (int)enemyList.size()) return false;
        if(!enemyList[targetIndex].alive()) return false;
    }

    // 费用
    currentX = 0;
    currentCardUid = inst.uid;
    currentCardBattleBonus = inst.battleDamageModifier;
    const int cost = def->effectiveCost(inst, slot.character.power("corruption") > 0);
    if (def->hasKeyword(CardKeyword::XCOST, inst.upgraded)) {
        currentX = slot.character.energy;
        slot.character.energy = 0;
    } else {
        if (cost < 0 || slot.character.energy < cost) return false;
        slot.character.energy -= cost;
    }
    CCLOG("[Battle] %s 打出「%s」费用 %d，能量 %d（X=%d）",
          slot.character.name.c_str(), def->name.c_str(), cost, slot.character.energy, currentX);

    // 牌离手：先移除再结算效果（EXHAUST_HAND / HAND_SIZE 都只看剩下的手牌）
    CardInstance played = slot.hand[handIndex];
    slot.hand.erase(slot.hand.begin() + handIndex);
    played.freeUntilPlayed = false;
    ++cardsPlayedThisTurn;                 // 常态计数
    damageDealtThisCard = 0;               // 收割：从本次出牌开始累计伤害
    if (def->type == CardType::ATTACK) {
        slot.character.addPower("attacks_played_this_turn", 1);
    }

    // 勒脖：本回合每次再出牌时，被标记的敌人失去生命（无视格挡）
    for (auto& enemy : enemyList) {
        if (!enemy.alive() || enemy.choke <= 0) continue;
        const int lost = std::min(enemy.hp, enemy.choke);
        if (lost <= 0) continue;
        enemy.hp -= lost;
        recordEnemyHit(enemy, lost, true, currentPlayer);
        CCLOG("[Battle] 勒脖：%s 失去 %d 点生命", enemy.name.c_str(), lost);
    }

    // 暴怒：本回合每打出一张攻击牌获得格挡
    if (def->type == CardType::ATTACK) {
        PowerHooks::instance().onAttackPlayed(*this, slot);   // 暴怒等能力

        // 诅咒「痛苦」：手牌里有它时，打出攻击牌失去 1 点生命
        for (const auto& c : slot.hand) {
            const CardDef* cd = CardDatabase::instance().find(c.defId);
            if (cd && cd->type == CardType::CURSE && cd->uid == "ic_pain") { loseHp(slot, 1); break; }
        }
    }

    // 双发：本回合打出的下一张攻击牌效果结算两次（只付一次费用）
    int repeat = 1;
    if (def->type == CardType::ATTACK && slot.character.power("double_tap") > 0) {
        repeat = 2;
        slot.character.addPower("double_tap", -1);
        CCLOG("[Battle] 双发：「%s」将打出两次", def->name.c_str());
    }
    // 爆发：本回合接下来 N 张技能牌效果结算两次
    if (def->type == CardType::SKILL && slot.character.power("burst") > 0) {
        repeat = 2;
        slot.character.addPower("burst", -1);
        CCLOG("[Battle] 爆发：「%s」将打出两次", def->name.c_str());
    }
    for (int rep = 0; rep < repeat && !finished(); ++rep) {
        for(const CardEffect& e : def->effects){
            resolveEffect(*def, e, inst.upgraded, targetIndex);
            if(finished())  break;
        }
    }

    // GROW：战斗内的变化只写入战斗副本，跨战斗成长按实例记录在 RunState
    for (const CardEffect& e : def->effects) {
        if (e.type != EffectType::GROW) continue;
        const int grow = (inst.upgraded && e.valueUpgraded != -1) ? e.valueUpgraded : e.value;
        if (e.attribute == "BATTLE") {
            played.battleDamageModifier += grow;        // 暴走、玻璃刀刃
        } else {
            run.cardBonus[currentCardUid] += grow;
            CCLOG("[Battle] 「%s」永久成长 +%d（累计 %d）", def->name.c_str(), grow,
                  run.cardBonus[currentCardUid]);
        }
    }

    // DELIVER：其它效果全部结算后，把这张牌交给队友（只在战斗中传递，RunState.deck 不变）
    const CardEffect* deliver = nullptr;
    for (const CardEffect& e : def->effects) {
        if (e.type == EffectType::DELIVER) { deliver = &e; break; }
    }

    if (deliver != nullptr && !finished()) {
        // value = 目标队友下标；-1（或非法/已死/自己）= 随机队友，永远不含自己
        const int raw = (inst.upgraded && deliver->valueUpgraded != -1)
                        ? deliver->valueUpgraded : deliver->value;

        int target = -1;
        if (raw >= 0 && static_cast<std::size_t>(raw) < players.size()
            && static_cast<std::size_t>(raw) != currentPlayer
            && players[static_cast<std::size_t>(raw)].character.alive()) {
            target = raw;
        } else {
            std::vector<std::size_t> mates;
            for (std::size_t i = 0; i < players.size(); ++i)
                if (i != currentPlayer && players[i].character.alive()) mates.push_back(i);
            if (!mates.empty()) target = static_cast<int>(mates[rng.range(0, (int)mates.size() - 1)]);
        }

        if (target >= 0) {
            players[static_cast<std::size_t>(target)].hand.push_back(played);
            CCLOG("[Battle] 传递：%s 把「%s」交给 %s",
                  slot.character.name.c_str(), def->name.c_str(),
                  players[static_cast<std::size_t>(target)].character.name.c_str());
            finishCardPlay(*def);
            return true;
        }

        CCLOG("[Battle] 「%s」没有可传递的队友，按普通牌处理", def->name.c_str());
    }

    // 腐化：技能牌打出后消耗
    const bool corruptionExhaust = (def->type == CardType::SKILL &&
                                    slot.character.power("corruption") > 0);
    if (def->hasKeyword(CardKeyword::EXHAUST, inst.upgraded) || corruptionExhaust) {
        exhaustCard(slot, played);                                      // 无痛 / 黑暗之拥 + 哨卫
    } else {
        slot.discard.push_back(played);
    }

    finishCardPlay(*def);
    return true;
}

void Battle::finishCardPlay(const CardDef& def)
{
    if (!finished()) {
        PlayerSlot& slot = current();
        // 余像 / 千刀万剐：每打出一张牌触发一次
        if (const int v = slot.character.power("after_image")) gainBlock(slot, v);
        if (const int v = slot.character.power("a_thousand_cuts")) damageAllEnemies(v);
    }
    if (!finished()) {
        RelicBattleContext context{*this};
        RelicSystem::onCardPlayed(context, currentPlayer, def);
        syncRunState();
    }
    checkBattleEnd();
}

void Battle::resolveEffect(const CardDef& def, const CardEffect& e, bool upgraded, int targetIndex)
{
    CC_UNUSED_PARAM(def);

    const int v = (upgraded && e.valueUpgraded != -1) ? e.valueUpgraded : e.value;
    Character& me = current().character;

    // 效果条件：不满足就跳过这条效果
    if (!e.condition.empty()) {
        bool ok = true;
        if (e.condition == "TARGET_VULNERABLE") {
            ok = targetIndex >= 0 && targetIndex < (int)enemyList.size()
                 && enemyList[targetIndex].alive() && enemyList[targetIndex].vulnerable > 0;
        } else if (e.condition == "TARGET_KILLED") {
            ok = targetIndex >= 0 && targetIndex < (int)enemyList.size()
                 && !enemyList[targetIndex].alive();
        } else if (e.condition == "TARGET_POISONED") {
            ok = targetIndex >= 0 && targetIndex < (int)enemyList.size()
                 && enemyList[targetIndex].alive() && enemyList[targetIndex].poison > 0;
        } else if (e.condition == "TARGET_WEAK") {
            ok = targetIndex >= 0 && targetIndex < (int)enemyList.size()
                 && enemyList[targetIndex].alive() && enemyList[targetIndex].weak > 0;
        } else if (e.condition == "DISCARDED_THIS_TURN") {
            ok = me.power("discarded_this_turn") > 0;
        } else if (e.condition == "ENEMY_INTENDS_ATTACK") {
            ok = false;
            for (std::size_t i = 0; i < enemyList.size(); ++i) {
                if (!enemyList[i].alive()) continue;
                const EnemyAction* ia = enemyIntent(i);
                if (ia && ia->type == EnemyActionType::ATTACK) { ok = true; break; }
            }
        }
        if (!ok) return;
    }

    switch (e.type)
    {
    case EffectType::DAMAGE:
    {
        // 动态数值来源：
        //   BLOCK     -> 伤害 = 当前格挡（全身撞击）
        //   ENERGY    -> 伤害 = 当前能量
        //   HAND_SIZE -> 伤害 = 手牌数
        // 空则只用 value；value 作为加成一起算。
        const int strengthMult = (upgraded && e.timesUpgraded >= 0)
                                 ? e.timesUpgraded : std::max(1, e.times);
        int base = v;
        if      (e.valueFrom == "BLOCK")       base += current().character.block;
        else if (e.valueFrom == "ENERGY")      base += current().character.energy;
        else if (e.valueFrom == "HAND_SIZE")   base += static_cast<int>(current().hand.size());
        else if (e.valueFrom == "X")           base += currentX;
        else if (e.valueFrom == "STRENGTH_X_TIMES") base += me.totalStrength() * std::max(0, strengthMult - 1);
        else if (e.valueFrom == "CARD_BONUS")  base += run.cardBonus[currentCardUid];
        else if (e.valueFrom == "CARD_BATTLE_BONUS") base += currentCardBattleBonus;
        else if (e.valueFrom == "ATTACKS_THIS_TURN")
            base = v * std::max(0, me.power("attacks_played_this_turn"));
        else if (e.valueFrom == "SKILLS_IN_HAND") {
            int skills = 0;
            for (const auto& card : current().hand) {
                const CardDef* cd = CardDatabase::instance().find(card.defId);
                if (cd && cd->type == CardType::SKILL) ++skills;
            }
            base = v * skills;
        }
        else if (e.valueFrom == "STRIKE_CARDS") {
            // 完美打击：自己牌组（手牌/抽牌堆/弃牌堆/消耗堆）里所有带「打击」的牌
            int count = 0;
            const PlayerSlot& pslot = current();
            const std::vector<CardInstance>* piles[] = { &pslot.hand, &pslot.draw, &pslot.discard, &pslot.exhaust };
            for (const auto* pile : piles) {
                for (const auto& c : *pile) {
                    const CardDef* cd = CardDatabase::instance().find(c.defId);
                    if (cd && cd->name.find("打击") != std::string::npos) ++count;
                }
            }
            if (def.name.find("打击") != std::string::npos) ++count;   // 正在打出的这张
            base += count * (upgraded ? 3 : 2);
        }
        if (def.uid == "shiv") base += me.power("accuracy");

        // 段数：X 费牌取 X；力量倍率牌固定 1 段（times 被当作倍率）；timesUpgraded 可升级段数
        int times = e.timesFromX ? std::max(0, currentX) : std::max(1, e.times);
        if (upgraded && e.timesUpgraded >= 0) times = e.timesUpgraded;
        if (e.valueFrom == "STRENGTH_X_TIMES") times = 1;
        if (e.target == TargetType::ALL_ENEMY) {
            for (auto& enemy : enemyList) {
                if (!enemy.alive()) continue;
                for (int t = 0; t < times; ++t) damageEnemy(enemy, base);
            }
        } else if (e.target == TargetType::RANDOM_ENEMY) {
            for (int t = 0; t < times; ++t) {
                const std::size_t idx = pickTargetEnemy();
                if (idx < enemyList.size()) damageEnemy(enemyList[idx], base);
            }
        } else {
            if (targetIndex < 0 || targetIndex >= (int)enemyList.size()) return;
            for (int t = 0; t < times; ++t) damageEnemy(enemyList[targetIndex], base);
        }
        break;
    }

    case EffectType::BLOCK:
        gainBlock(current(), me.blockGain(v));   // 敏捷 + 主宰触发
        break;

    case EffectType::DRAW:
        drawToHand(v);
        break;

    case EffectType::GAIN_ENERGY:
        me.energy += v;
        break;

    case EffectType::HEAL:
        if (e.valueFrom == "DAMAGE_DEALT_THIS_CARD") {
            // 收割：回复本次出牌实际造成的总掉血
            const int healed = me.heal(damageDealtThisCard);
            if (healed > 0) {
                BattleEvent ev;
                ev.type        = BattleEvent::Type::HEALED;
                ev.playerIndex = playerIndexOf(current());
                ev.amount      = healed;
                _events.push_back(ev);
            }
            CCLOG("[Battle] 收割回复 %d 点生命（本次造成 %d）", healed, damageDealtThisCard);
            syncRunState();
            break;
        }
        if (v < 0) {
            loseHp(current(), -v);          // 负数按"失去生命"结算（触发破裂等）
        } else {
            const int healed = me.heal(v);
            if (healed > 0) {
                BattleEvent ev;
                ev.type        = BattleEvent::Type::HEALED;
                ev.playerIndex = playerIndexOf(current());
                ev.amount      = healed;
                _events.push_back(ev);
            }
        }
        syncRunState();
        break;

    case EffectType::APPLY_STATUS:
            if (e.target == TargetType::SELF) {      // 给自己加状态
                if (e.status == StatusType::STRENGTH && e.duration > 0) {
                    // 临时力量：duration 回合后消失（如「屈伸：本回合 +2 力量」）
                    me.tmpStrength += v;
                    me.tmpStrengthTime = std::max(me.tmpStrengthTime, e.duration);
                } else if (e.status == StatusType::DEXTERITY && e.duration > 0) {
                    me.tmpDexterity += v;
                    me.tmpDexterityTime = std::max(me.tmpDexterityTime, e.duration);
                } else {
                    me.addStatus(e.status, v);           // 永久力量/敏捷 与 易伤/虚弱/中毒
                }
                {
                    BattleEvent ev;
                    ev.type        = BattleEvent::Type::STATUS_APPLIED;
                    ev.playerIndex = playerIndexOf(current());
                    ev.statusName  = statusName(e.status);
                    ev.amount      = v;
                    _events.push_back(ev);
                }
                break;
            }
        {
            auto applyToEnemy = [&](int idx) {
                if (idx < 0 || idx >= (int)enemyList.size()) return;
                if (!enemyList[idx].alive()) return;
                Enemy& target = enemyList[idx];
                if (e.status == StatusType::STRENGTH && e.duration > 0 && v != 0) {
                    target.tmpStrength += v;
                    target.tmpStrengthTime = std::max(target.tmpStrengthTime, e.duration);
                } else {
                    target.addStatus(e.status, v);
                }
                BattleEvent ev;
                ev.type        = BattleEvent::Type::STATUS_APPLIED;
                ev.enemyIndex  = idx;
                ev.statusName  = statusName(e.status);
                ev.amount      = v;
                _events.push_back(ev);
            };
            if (e.target == TargetType::ALL_ENEMY) {
                for (int i = 0; i < (int)enemyList.size(); ++i) applyToEnemy(i);
            } else if (e.target == TargetType::RANDOM_ENEMY) {
                const int times = (upgraded && e.timesUpgraded >= 0)
                    ? e.timesUpgraded : std::max(1, e.times);
                for (int i = 0; i < times; ++i) {
                    const std::size_t idx = pickTargetEnemy();
                    if (idx < enemyList.size()) applyToEnemy((int)idx);
                }
            } else {
                applyToEnemy(targetIndex);
            }
        }
        break;

    case EffectType::DELIVER:
        // 这里不做任何事：传递在 playCard() 里等所有效果结算完再统一处理
        break;

    case EffectType::TRANSFORM:
    {
        // attribute 为空时把 status 当作属性名（方便只写 status 的卡）
        const std::string attr = e.attribute.empty() ? statusName(e.status) : e.attribute;

        if (attr == "HP" && e.valueFrom == "HAND_SIZE") {
            loseHp(current(), static_cast<int>(current().hand.size()));
            syncRunState();
            break;
        }
        if ((e.target == TargetType::SELF || e.target == TargetType::NONE)
            && (attr == "HP") && v < 0) {
            loseHp(current(), -v);              // 失去生命：触发破裂
            syncRunState();
            break;
        }
        if (e.target == TargetType::SELF || e.target == TargetType::NONE) {
            const int oldHp = me.hp;
            applyTransform(me, attr, v);
            recordHpChange(playerIndexOf(current()), me.hp - oldHp);
            if (attr == "STRENGTH" || attr == "DEXTERITY" || attr == "VULNERABLE" || attr == "WEAK" || attr == "POISON")
                recordStatus(playerIndexOf(current()), -1, attr, v);
            syncRunState();                      // 可能改了 hp / maxHp
            CCLOG("[Battle] %s 的 %s %+d（现在 %s）",
                  me.name.c_str(), attr.c_str(), v, describeAttribute(me, attr).c_str());
        } else {
            if (targetIndex < 0 || targetIndex >= (int)enemyList.size()) return;
            Enemy& en = enemyList[targetIndex];
            if (!en.alive()) return;
            if (attr == "STRENGTH" || attr == "WEAK" || attr == "VULNERABLE") recordStatus(-1, targetIndex, attr, v);
            if      (attr == "STRENGTH")   en.strength   += v;
            else if (attr == "VULNERABLE") en.vulnerable  = std::max(0, en.vulnerable + v);
            else if (attr == "WEAK")       en.weak        = std::max(0, en.weak + v);
            else CCLOG("[Battle] TRANSFORM 对敌人暂不支持属性 %s", attr.c_str());
        }
        break;
    }

    case EffectType::GRANT_POWER:
        // 获得持续型能力（能力牌）：attribute = 能力名，value = 层数
        if (e.attribute.empty()) { CCLOG("[Battle] GRANT_POWER 缺少 attribute"); break; }
        me.addPower(e.attribute, v);
        recordStatus(playerIndexOf(current()), -1, e.attribute, v);
        CCLOG("[Battle] %s 获得能力 %s %d 层", me.name.c_str(), e.attribute.c_str(), v);
        break;

    case EffectType::LOCK:
        // 本回合限制：NO_DRAW 不能再抽牌 / NO_PLAY 不能再出牌 / NO_ATTACK 不能再打攻击牌
        if      (e.attribute == "NO_DRAW")   me.noDrawThisTurn   = true;
        else if (e.attribute == "NO_PLAY")   me.noPlayThisTurn   = true;
        else if (e.attribute == "NO_ATTACK") me.noAttackThisTurn = true;
        else CCLOG("[Battle] LOCK 未知限制: %s", e.attribute.c_str());
        break;

    case EffectType::GROW:
        // 实际逻辑在 playCard 末尾统一处理（需要卡实例 uid）
        break;

    case EffectType::DOUBLE:
        // 翻倍：attribute = BLOCK / STRENGTH / DEXTERITY
        if      (e.attribute == "BLOCK")     gainBlock(current(), me.block);
        else if (e.attribute == "STRENGTH")  {
            recordStatus(playerIndexOf(current()), -1, e.attribute, me.strength);
            me.strength *= 2;
        }
        else if (e.attribute == "DEXTERITY") {
            recordStatus(playerIndexOf(current()), -1, e.attribute, me.dexterity);
            me.dexterity *= 2;
        }
        else CCLOG("[Battle] DOUBLE 未知属性 %s", e.attribute.c_str());
        break;

    case EffectType::EXHAUST_HAND:
    {
        // attribute = ALL/ATTACK/NON_ATTACK/SKILL/POWER/RANDOM；value = 最多几张（0 = 全部）
        // valueFrom = BLOCK_PER_CARD / DAMAGE_PER_CARD 时，按消耗张数结算
        PlayerSlot& slot = current();
        // 按张数结算时（BLOCK_PER_CARD / DAMAGE_PER_CARD），value 是「每张的数值」，
        // 张数上限失效（等于 0 = 全部消耗）
        const bool perCard = (e.valueFrom == "BLOCK_PER_CARD" || e.valueFrom == "DAMAGE_PER_CARD");
        const int limit = perCard ? 0 : ((v > 0) ? v : 0);
        int count = 0;
        // 消耗触发的抽牌追加到末尾，不属于本次效果选中的原手牌。
        const auto initialSize = slot.hand.size();
        while (!(limit > 0 && count >= limit)) {
            std::vector<std::size_t> candidates;
            const auto remaining = std::min(slot.hand.size(), initialSize - count);
            for (std::size_t i = 0; i < remaining; ++i) {
                const CardDef* cd = CardDatabase::instance().find(slot.hand[i].defId);
                bool match = true;
                if      (e.attribute == "ATTACK")     match = cd && cd->type == CardType::ATTACK;
                else if (e.attribute == "NON_ATTACK") match = cd && cd->type != CardType::ATTACK;
                else if (e.attribute == "SKILL")      match = cd && cd->type == CardType::SKILL;
                else if (e.attribute == "POWER")      match = cd && cd->type == CardType::POWER;
                if (match) candidates.push_back(i);
            }
            if (candidates.empty()) break;
            const std::size_t pick = (e.attribute == "RANDOM")
                ? candidates[static_cast<std::size_t>(rng.range(0, (int)candidates.size() - 1))]
                : candidates.front();
            const CardInstance card = slot.hand[pick];
            slot.hand.erase(slot.hand.begin() + pick);
            ++count;
            exhaustCard(slot, card);
        }

        if (e.valueFrom == "BLOCK_PER_CARD" && count > 0) {
            gainBlock(current(), v * count);
        } else if (e.valueFrom == "DAMAGE_PER_CARD") {
            for (int k = 0; k < count; ++k) {
                std::size_t t = (targetIndex >= 0 && targetIndex < (int)enemyList.size()
                                 && enemyList[targetIndex].alive())
                                ? (std::size_t)targetIndex : pickTargetEnemy();
                if (t < enemyList.size()) damageEnemy(enemyList[t], v);
            }
        }
        CCLOG("[Battle] %s 消耗了 %d 张手牌", me.name.c_str(), count);
        break;
    }

    case EffectType::ADD_CARD:
    {
        // attribute = 卡牌 id（"$SELF" = 本牌复制）；pile = DRAW / DISCARD / HAND；times = 张数
        PlayerSlot& slot = current();
        std::string cid = (e.attribute.empty() || e.attribute == "$SELF") ? def.uid : e.attribute;
        if (e.attribute == "$RANDOM_ATTACK") {
            std::vector<std::string> attacks;
            for (const auto& id : CardDatabase::instance().idsOfPool(def.pool)) {
                const CardDef* cd = CardDatabase::instance().find(id);
                if (cd && cd->type == CardType::ATTACK) attacks.push_back(id);
            }
            if (attacks.empty()) break;
            cid = attacks[static_cast<std::size_t>(rng.range(0, (int)attacks.size() - 1))];
        }
        if (e.attribute == "$RANDOM_SKILL") {
            std::vector<std::string> skills;
            for (const auto& id : CardDatabase::instance().idsOfPool(def.pool)) {
                const CardDef* cd = CardDatabase::instance().find(id);
                if (cd && cd->type == CardType::SKILL && !cd->hasKeyword(CardKeyword::UNPLAYABLE)) skills.push_back(id);
            }
            if (skills.empty()) break;
            cid = skills[static_cast<std::size_t>(rng.range(0, (int)skills.size() - 1))];
        }
        int cnt = e.value > 0 ? std::max(1, v) : std::max(1, e.times);
        if (e.value == 0 && upgraded && e.timesUpgraded >= 0) cnt = std::max(1, e.timesUpgraded);
        for (int k = 0; k < cnt; ++k) {
            CardInstance ci = CardDatabase::instance().makeInstance(cid);
            if (e.attribute == "$RANDOM_SKILL") {
                const CardDef* cd = CardDatabase::instance().find(cid);
                const int baseCost = cd ? ((ci.upgraded && cd->costUpgraded >= 0) ? cd->costUpgraded : cd->cost) : 0;
                if (baseCost >= 0) ci.turnModifier = std::max(0, baseCost - ci.constModifier);
            }
            if (e.pile == "HAND") {
                slot.hand.push_back(ci);
            } else if (e.pile == "DRAW") {
                const std::size_t pos = slot.draw.empty() ? 0
                    : static_cast<std::size_t>(rng.range(0, (int)slot.draw.size()));
                slot.draw.insert(slot.draw.begin() + std::min(pos, slot.draw.size()), ci);
            } else {
                slot.discard.push_back(ci);
            }
        }
        CCLOG("[Battle] %s 生成 %d 张「%s」到 %s", me.name.c_str(), cnt, cid.c_str(),
              e.pile.empty() ? "弃牌堆" : e.pile.c_str());
        break;
    }

    case EffectType::UPGRADE_HAND:
    {
        PlayerSlot& slot = current();
        const int limit = (v > 0) ? v : 0;   // 0 = 全部
        int upgradedCount = 0;
        while (limit == 0 || upgradedCount < limit) {
            std::vector<std::size_t> candidates;
            for (std::size_t i = 0; i < slot.hand.size(); ++i) {
                const CardDef* cd = CardDatabase::instance().find(slot.hand[i].defId);
                if (cd && cd->canUpgrade && !slot.hand[i].upgraded) candidates.push_back(i);
            }
            if (candidates.empty()) break;
            const std::size_t pick = candidates[static_cast<std::size_t>(rng.range(0, (int)candidates.size() - 1))];
            slot.hand[pick].upgraded = true;
            ++upgradedCount;
            CCLOG("[Battle] 武装升级了一张手牌");
        }
        CCLOG("[Battle] %s 升级了 %d 张手牌", me.name.c_str(), upgradedCount);
        break;
    }

    case EffectType::PLAY_TOP:
    {
        PlayerSlot& slot = current();
        if (slot.draw.empty()) {
            if (slot.discard.empty()) break;
            moveCards(slot.discard, slot.draw);
            rng.shuffle(slot.draw);
        }
        CardInstance top = slot.draw.front();
        slot.draw.erase(slot.draw.begin());
        const CardDef* td = CardDatabase::instance().find(top.defId);
        if (!td || td->type == CardType::STATUS || td->type == CardType::CURSE) {
            CCLOG("[Battle] 浩劫翻出「%s」，无法打出，直接消耗", td ? td->name.c_str() : top.defId.c_str());
            exhaustCard(slot, top);
            break;
        }
        int ti = -1;
        if (td->target == TargetType::SINGLE_ENEMY) {
            std::size_t pick = pickTargetEnemy();
            if (pick >= enemyList.size()) { exhaustCard(slot, top); break; }
            ti = static_cast<int>(pick);
        }
        CCLOG("[Battle] 浩劫打出抽牌堆顶的「%s」", td->name.c_str());
        const int savedX = currentX;
        currentX = 0;
        for (const CardEffect& te : td->effects) {
            resolveEffect(*td, te, top.upgraded, ti);
            if (finished()) break;
        }
        currentX = savedX;
        exhaustCard(slot, top);
        break;
    }

    case EffectType::RETURN_DISCARD_TOP:
    {
        PlayerSlot& slot = current();
        const int count = std::max(1, v);
        for (int k = 0; k < count && !slot.discard.empty(); ++k) {
            const int pick = rng.range(0, (int)slot.discard.size() - 1);
            CardInstance card = slot.discard[static_cast<std::size_t>(pick)];
            slot.discard.erase(slot.discard.begin() + pick);
            slot.draw.insert(slot.draw.begin(), card);
        }
        break;
    }

    case EffectType::PUT_BACK:
    {
        PlayerSlot& slot = current();
        const int count = std::max(1, v);
        for (int k = 0; k < count && !slot.hand.empty(); ++k) {
            const int pick = rng.range(0, (int)slot.hand.size() - 1);
            CardInstance card = slot.hand[static_cast<std::size_t>(pick)];
            slot.hand.erase(slot.hand.begin() + pick);
            slot.draw.insert(slot.draw.begin(), card);
        }
        break;
    }

    case EffectType::EXHUME:
    {
        PlayerSlot& slot = current();
        if (slot.exhaust.empty()) break;
        const int pick = rng.range(0, (int)slot.exhaust.size() - 1);
        CardInstance card = slot.exhaust[static_cast<std::size_t>(pick)];
        slot.exhaust.erase(slot.exhaust.begin() + pick);
        if (slot.hand.size() < 10) slot.hand.push_back(card);
        else slot.discard.push_back(card);
        const CardDef* cd = CardDatabase::instance().find(card.defId);
        CCLOG("[Battle] 掘墓拿回「%s」", cd ? cd->name.c_str() : card.defId.c_str());
        break;
    }

    case EffectType::COPY_HAND_CARD:
    {
        PlayerSlot& slot = current();
        std::vector<std::size_t> candidates;
        for (std::size_t i = 0; i < slot.hand.size(); ++i) {
            const CardDef* cd = CardDatabase::instance().find(slot.hand[i].defId);
            if (cd && (cd->type == CardType::ATTACK || cd->type == CardType::POWER)) candidates.push_back(i);
        }
        if (candidates.empty()) break;
        const std::size_t pick = candidates[static_cast<std::size_t>(rng.range(0, (int)candidates.size() - 1))];
        const CardInstance source = slot.hand[pick];
        const int copies = std::max(1, v);
        for (int k = 0; k < copies && slot.hand.size() < 10; ++k) slot.hand.push_back(source);
        CCLOG("[Battle] 二刀流复制了「%s」%d 张", source.defId.c_str(), copies);
        break;
    }

    case EffectType::THORNS:
        me.addPower("thorns", v);
        recordStatus(playerIndexOf(current()), -1, "thorns", v);
        CCLOG("[Battle] %s 获得荆棘 %d（本回合）", me.name.c_str(), v);
        break;

    // ---------------- 静默猎手（Silent）机制 ----------------
    case EffectType::DISCARD:
        discardCards(current(), v, e.attribute);
        break;

    case EffectType::DISCARD_DRAW:
    {
        PlayerSlot& slot = current();
        const int count = static_cast<int>(slot.hand.size());
        discardCards(slot, 0, "");
        if (count > 0) drawCards(slot, count);
        break;
    }

    case EffectType::DRAW_TO_HAND_SIZE:
    {
        const int need = std::max(0, v - static_cast<int>(current().hand.size()));
        if (need > 0) drawToHand(need);
        break;
    }

    case EffectType::NEXT_TURN:
        if (e.attribute == "BLOCK")       me.addPower("next_turn_block", v);
        else if (e.attribute == "ENERGY") me.addPower("next_turn_energy", v);
        else if (e.attribute == "DRAW")  me.addPower("next_turn_draw", v);
        break;

    case EffectType::MULTIPLY_POISON:
        if (targetIndex >= 0 && targetIndex < (int)enemyList.size() && enemyList[targetIndex].alive()) {
            const int oldPoison = enemyList[targetIndex].poison;
            enemyList[targetIndex].poison *= std::max(0, v);
            recordStatus(-1, targetIndex, "POISON", enemyList[targetIndex].poison - oldPoison);
            CCLOG("[Battle] 催化剂：%s 中毒变为 %d", enemyList[targetIndex].name.c_str(), enemyList[targetIndex].poison);
        }
        break;

    case EffectType::CHOKE:
        if (targetIndex >= 0 && targetIndex < (int)enemyList.size() && enemyList[targetIndex].alive()) {
            enemyList[targetIndex].choke += v;
            recordStatus(-1, targetIndex, "CHOKE", v);
        }
        break;

    case EffectType::CORPSE_EXPLOSION:
        if (targetIndex >= 0 && targetIndex < (int)enemyList.size() && enemyList[targetIndex].alive()) {
            if (!enemyList[targetIndex].corpseExplosion) recordStatus(-1, targetIndex, "CORPSE_EXPLOSION", 1);
            enemyList[targetIndex].corpseExplosion = true;
        }
        break;

    case EffectType::ESCAPE_PLAN:
    {
        PlayerSlot& slot = current();
        const std::size_t before = slot.hand.size();
        drawCards(slot, 1);
        if (slot.hand.size() > before) {
            const CardDef* drawn = CardDatabase::instance().find(slot.hand.back().defId);
            if (drawn && drawn->type == CardType::SKILL) gainBlock(slot, v);
        }
        break;
    }

    case EffectType::STORM_OF_STEEL:
    {
        PlayerSlot& slot = current();
        const int count = static_cast<int>(slot.hand.size());
        discardCards(slot, 0, "");
        for (int k = 0; k < count; ++k) {
            CardInstance shiv = CardDatabase::instance().makeInstance("shiv", upgraded);
            if (slot.hand.size() < 10) slot.hand.push_back(shiv);
            else slot.discard.push_back(shiv);
        }
        break;
    }

    case EffectType::MALAISE:
        if (targetIndex >= 0 && targetIndex < (int)enemyList.size() && enemyList[targetIndex].alive()) {
            const int amount = std::max(0, currentX) + (upgraded ? 1 : 0);
            enemyList[targetIndex].strength -= amount;
            enemyList[targetIndex].weak += amount;
            recordStatus(-1, targetIndex, "WEAK", amount);
        }
        break;

    case EffectType::BULLET_TIME:
    {
        PlayerSlot& slot = current();
        me.noDrawThisTurn = true;
        for (auto& card : slot.hand) {
            const CardDef* cd = CardDatabase::instance().find(card.defId);
            if (!cd || cd->hasKeyword(CardKeyword::XCOST, card.upgraded)) continue;
            const int baseCost = (card.upgraded && cd->costUpgraded >= 0) ? cd->costUpgraded : cd->cost;
            card.turnModifier = std::max(card.turnModifier, baseCost - card.constModifier);
        }
        break;
    }

    case EffectType::SETUP:
    {
        PlayerSlot& slot = current();
        if (slot.hand.empty()) break;
        const int pick = rng.range(0, static_cast<int>(slot.hand.size()) - 1);
        CardInstance card = slot.hand[static_cast<std::size_t>(pick)];
        slot.hand.erase(slot.hand.begin() + pick);
        card.freeUntilPlayed = true;
        card.turnModifier = 0;
        slot.draw.insert(slot.draw.begin(), card);
        break;
    }

    case EffectType::NIGHTMARE:
    {
        PlayerSlot& slot = current();
        if (slot.hand.empty()) break;
        const int pick = rng.range(0, static_cast<int>(slot.hand.size()) - 1);
        const CardInstance& chosen = slot.hand[static_cast<std::size_t>(pick)];
        me.nightmareCardId = chosen.defId;
        me.nightmareUpgraded = chosen.upgraded;
        me.nightmareCount = std::max(1, v);
        break;
    }

    case EffectType::DOPPELGANGER:
    {
        const int amount = std::max(0, currentX) + std::max(0, v);
        me.addPower("next_turn_draw", amount);
        me.addPower("next_turn_energy", amount);
        break;
    }

    case EffectType::NEXT_TURN_DOUBLE_DAMAGE:
        me.addPower("next_turn_double_damage", std::max(1, v));
        break;

    case EffectType::ALCHEMIZE:
    {
        const int pick = rng.range(0, 2);
        if (pick == 0) {
            const int healed = me.heal(5);
            if (healed > 0) {
                BattleEvent ev;
                ev.type = BattleEvent::Type::HEALED;
                ev.playerIndex = playerIndexOf(current());
                ev.amount = healed;
                _events.push_back(ev);
            }
            syncRunState();
        } else if (pick == 1) {
            me.energy += 2;
        } else {
            drawToHand(2);
        }
        break;
    }
    }
}

// 当前玩家 -> 敌人
void Battle::damageEnemy(Enemy& enemy, int base)
{
    const bool wasAlive = enemy.alive();
    if (!wasAlive) return;

    const Character& me = current().character;
    int dmg = me.outgoingDamage(base);          // 玩家力量/虚弱
    if (me.power("double_damage_turn") > 0) dmg *= 2; // 幻影杀手：下回合攻击伤害翻倍
    const int hpBefore = enemy.hp;
    const int lost = enemy.takeDamage(dmg);     // 敌人易伤/格挡
    recordEnemyHit(enemy, hpBefore - enemy.hp, wasAlive, currentPlayer);
    damageDealtThisCard += lost;                // 收割：累计本次出牌的总掉血
    if (lost > 0 && enemy.alive()) {
        if (const int envenom = me.power("envenom")) {
            enemy.addStatus(StatusType::POISON, envenom);
            recordStatus(-1, static_cast<int>(&enemy - enemyList.data()), StatusType::POISON, envenom);
        }
    }

    CCLOG("[Battle] %s 对 %s 造成 %d（掉血 %d），剩 %d",
          me.name.c_str(), enemy.name.c_str(), dmg, lost, enemy.hp);
}

void Battle::damageEnemyFixed(Enemy& enemy, int amount, std::size_t killerPlayerIndex)
{
    const bool wasAlive = enemy.alive();
    if (!wasAlive || amount <= 0) return;

    const int absorbed = std::min(enemy.block, amount);
    enemy.block -= absorbed;
    const int lost = std::min(enemy.hp, amount - absorbed);
    enemy.hp -= lost;
    recordEnemyHit(enemy, lost, wasAlive, killerPlayerIndex);
}

void Battle::recordHpChange(int player, int delta)
{
    if (!delta) return;
    BattleEvent ev;
    ev.type = delta > 0 ? BattleEvent::Type::HEALED : BattleEvent::Type::PLAYER_HP_LOSS;
    ev.playerIndex = player;
    ev.amount = std::abs(delta);
    _events.push_back(ev);
}

void Battle::recordStatus(int player, int enemy, StatusType status, int amount)
{
    recordStatus(player, enemy, statusName(status), amount);
}

void Battle::recordStatus(int player, int enemy, const std::string& name, int amount)
{
    if (!amount) return;
    BattleEvent ev;
    ev.type = BattleEvent::Type::STATUS_APPLIED;
    ev.playerIndex = player;
    ev.enemyIndex = enemy;
    ev.statusName = name;
    ev.amount = amount;
    _events.push_back(ev);
}

void Battle::recordEnemyHit(Enemy& enemy, int lost, bool wasAlive, std::size_t killerPlayerIndex)
{
    const auto enemyIndex = static_cast<std::size_t>(&enemy - enemyList.data());
    BattleEvent event;
    event.type = BattleEvent::Type::ENEMY_HIT;
    event.enemyIndex = static_cast<int>(enemyIndex);
    event.amount = lost;
    _events.push_back(event);

    if (wasAlive && !enemy.alive()) {
        RelicBattleContext context{*this};
        RelicSystem::onEnemyKilled(context, killerPlayerIndex, enemyIndex);
        // 尸爆：目标死亡时，对其他存活敌人造成等于其最大生命的伤害
        if (enemy.corpseExplosion) {
            const int blast = enemy.maxHp;
            for (std::size_t i = 0; i < enemyList.size(); ++i) {
                if (i != enemyIndex && enemyList[i].alive()) {
                    damageEnemyFixed(enemyList[i], blast, killerPlayerIndex);
                }
            }
        }
    }
}

// 敌人 -> 指定玩家
void Battle::enemyAttack(Enemy& enemy, std::size_t target, int base)
{
    if (target >= players.size() || !enemy.alive()) return;
    Character& c = players[target].character;

    const int dmg  = enemy.outgoingDamage(base);  // 敌人力量/虚弱
    const int hpBefore = c.hp, blockBefore = c.block;
    const int lost = c.takeDamage(dmg);           // 玩家易伤/格挡

    BattleEvent ev;
    ev.type = BattleEvent::Type::PLAYER_HIT;
    ev.enemyIndex = static_cast<int>(&enemy - enemyList.data());
    ev.playerIndex = static_cast<int>(target);
    ev.amount = hpBefore - c.hp;
    ev.blocked = blockBefore - c.block;   // 被护甲吃掉的部分，UI 用来逐次扣护甲
    _events.push_back(ev);

    CCLOG("[Battle] %s 攻击 %s(#%u) %d（掉血 %d），HP %d/%d",
          enemy.name.c_str(), c.name.c_str(), c.uid, dmg, lost, c.hp, c.maxHp);

    if (lost > 0) {
        RelicBattleContext context{*this};
        RelicSystem::onPlayerHpLoss(context, target, static_cast<std::size_t>(ev.enemyIndex), lost);
        discountBloodForBlood(players[target]);              // 血债血偿：本场每失去一次生命，费用 -1
    }
    // 火焰屏障：本回合受到攻击时对攻击者造成伤害
    if (enemy.alive() && c.power("thorns") > 0) {
        const int back = c.power("thorns");
        damageEnemyFixed(enemy, back, target);
        CCLOG("[Battle] 荆棘反伤 %s %d（剩 %d）", enemy.name.c_str(), back, enemy.hp);
    }
    // 铁蒺藜：每次被攻击对攻击者造成伤害（持续整场）
    if (enemy.alive() && c.power("caltrops") > 0) {
        const int back = c.power("caltrops");
        damageEnemyFixed(enemy, back, target);
        CCLOG("[Battle] 铁蒺藜反伤 %s %d（剩 %d）", enemy.name.c_str(), back, enemy.hp);
    }
}

void Battle::checkBattleEnd()
{
    if (finished()) return;
    if (allPlayersDown()) {
        phase = Phase::DEFEAT;
        syncRunState();
        return;
    }

    for (const auto& enemy : enemyList) {
        if (enemy.alive()) return;
    }
    phase = Phase::VICTORY;

    // 胜利结算：倒下的玩家救回 1 点血（全员倒下走的是上面的 DEFEAT 分支）
    for (auto& slot : players) {
        Character& c = slot.character;
        if (!c.alive()) {
            c.hp = 1;
            CCLOG("[Battle] 胜利：%s(#%u) 被救回 1 点血", c.name.c_str(), c.uid);
        }
    }
    RelicBattleContext context{*this};
    RelicSystem::onBattleVictory(context);
    syncRunState();
}

// ---------------- 敌人意图（几动一循环）----------------

const EnemyAction* Battle::enemyIntent(std::size_t enemyIndex) const {
    if (enemyIndex >= enemyList.size()) return nullptr;
    const Enemy& e = enemyList[enemyIndex];
    return EnemyDatabase::instance().actionAt(e.defId, actionIndexForRound(turn, e.defId));
}

std::size_t Battle::pickTargetPlayer() {
    std::vector<std::size_t> alive;
    for (std::size_t i = 0; i < players.size(); ++i)
        if (players[i].character.alive()) alive.push_back(i);
    if (alive.empty()) return players.size();          // 没人活着
    return alive[rng.range(0, (int)alive.size() - 1)];
}

void Battle::executeEnemyAction(Enemy& enemy) {
    const EnemyAction* a = EnemyDatabase::instance().actionAt(enemy.defId, actionIndexForRound(turn, enemy.defId));

    if (!a) {                                          // 没有模板（调试用的裸 Enemy）：兜底固定攻击
        const std::size_t t = pickTargetPlayer();
        if (t < players.size()) enemyAttack(enemy, t, 6);
        return;
    }

    switch (a->type) {
    case EnemyActionType::ATTACK:
    {
        const int times = std::max(1, a->times);
        for (int i = 0; i < times; ++i) {
            if (!enemy.alive() || allPlayersDown()) return;

            switch (a->attackType) {
            case EnemyAttackType::ALL:                       // 打所有人
                for (std::size_t t = 0; t < players.size() && enemy.alive(); ++t) {
                    if (players[t].character.alive()) enemyAttack(enemy, t, a->value);
                }
                break;

            case EnemyAttackType::PARTICULAR:                // 打指定下标；目标死了就改随机
            {
                std::size_t t = players.size();
                if (a->target >= 0 && a->target < (int)players.size()) {
                    t = static_cast<std::size_t>(a->target);
                }
                if (t >= players.size() || !players[t].character.alive()) {
                    t = pickTargetPlayer();
                }
                if (t < players.size()) enemyAttack(enemy, t, a->value);
                break;
            }

            case EnemyAttackType::RANDOM:
            default:
            {
                const std::size_t t = pickTargetPlayer();
                if (t < players.size()) enemyAttack(enemy, t, a->value);
                break;
            }
            }
        }
        break;
    }

    case EnemyActionType::BLOCK:
        enemy.block += a->value;
        CCLOG("[Battle] %s 获得 %d 点格挡（共 %d）", enemy.name.c_str(), a->value, enemy.block);
        break;

    case EnemyActionType::BUFF:
        enemy.addStatus(a->status, a->value);
        recordStatus(-1, static_cast<int>(&enemy - enemyList.data()), a->status, a->value);
        CCLOG("[Battle] %s 获得状态 %d 层", enemy.name.c_str(), a->value);
        break;

    case EnemyActionType::ADD_CARD:
    {
        const CardDef* cardDef = CardDatabase::instance().find(a->cardId);
        if (!cardDef) {
            CCLOG("[Battle] 敌人 ADD_CARD 引用了未知卡牌: %s", a->cardId.c_str());
            break;
        }
        auto addOne = [&](PlayerSlot& target) {
            CardInstance card = CardDatabase::instance().makeInstance(a->cardId);
            if (a->pile == "HAND") {
                target.hand.push_back(card);
            } else if (a->pile == "DRAW") {
                const std::size_t pos = target.draw.empty() ? 0
                    : static_cast<std::size_t>(rng.range(0, static_cast<int>(target.draw.size())));
                target.draw.insert(target.draw.begin() + std::min(pos, target.draw.size()), card);
            } else {
                target.discard.push_back(card);
            }
        };
        const int count = std::max(1, a->times);
        if (a->attackType == EnemyAttackType::ALL) {
            for (auto& target : players) if (target.character.alive()) {
                for (int k = 0; k < count; ++k) addOne(target);
            }
        } else if (a->attackType == EnemyAttackType::PARTICULAR) {
            if (a->target >= 0 && a->target < static_cast<int>(players.size())
                && players[static_cast<std::size_t>(a->target)].character.alive()) {
                for (int k = 0; k < count; ++k) addOne(players[static_cast<std::size_t>(a->target)]);
            }
        } else {
            for (int k = 0; k < count; ++k) {
                const std::size_t t = pickTargetPlayer();
                if (t < players.size()) addOne(players[t]);
            }
        }
        CCLOG("[Battle] %s 向玩家牌堆加入 %d 张「%s」(%s)", enemy.name.c_str(), count,
              cardDef->name.c_str(), a->pile.c_str());
        break;
    }
    }
}

// 敌人第 round 回合该执行 actions 里的第几步：纯函数，不依赖敌人内部状态
int Battle::actionIndexForRound(int round, const std::string& defId) const {
    const EnemyDef* def = EnemyDatabase::instance().find(defId);
    if (!def || def->actions.empty()) return 0;
    const int n = static_cast<int>(def->actions.size());
    int idx = (round - 1) % n;
    if (idx < 0) idx += n;
    return idx;
}

// 从整局数据建战斗角色：关键点是 hp 从 run.players[i].hp 带进来
void Battle::addPlayerFromRun(std::size_t runIndex)
{
    if (runIndex >= run.players.size()) {
        CCLOG("[Battle] addPlayerFromRun: 下标越界 %zu（RunState 里只有 %zu 人）",
              runIndex, run.players.size());
        return;
    }

    const PlayerRunState& pr = run.players[runIndex];
    const auto* def = CharacterDatabase::instance().find(pr.characterId);

    Character c;
    c.uid       = pr.uid;
    c.id        = pr.characterId;
    c.name      = def ? def->name : pr.characterId;
    c.maxHp     = pr.maxHp;
    c.hp        = pr.hp;              // 战斗初始血量
    c.maxEnergy = (def ? def->energy : 3) + RelicSystem::computeMaxEnergyBonus(pr.relics);

    addPlayer(c, pr.deck);
    auto& slot = players.back();
    slot.relics = pr.relics;
    slot.bonusDrawPerTurn = RelicSystem::computeDrawBonus(pr.relics);
}

void Battle::addPlayersFromRun()
{
    for (std::size_t i = 0; i < run.players.size(); ++i) {
        addPlayerFromRun(i);
    }
}


// ---------------- TRANSFORM：修改自身属性 ----------------

void Battle::applyTransform(Character& c, const std::string& attr, int delta)
{
    // 状态/战斗属性
    if      (attr == "STRENGTH")   { c.strength   += delta; return; }
    if      (attr == "DEXTERITY")  { c.dexterity  += delta; return; }
    if      (attr == "VULNERABLE") { c.vulnerable  = std::max(0, c.vulnerable + delta); return; }
    if      (attr == "WEAK")       { c.weak        = std::max(0, c.weak + delta); return; }
    if      (attr == "POISON")     { c.poison      = std::max(0, c.poison + delta); return; }

    // 固有属性
    if      (attr == "MAX_HP" || attr == "MAX_HEALTH") {
        c.maxHp = std::max(1, c.maxHp + delta);
        c.hp    = std::min(c.hp, c.maxHp);
        return;
    }
    if      (attr == "HP") {
        c.hp = std::max(0, std::min(c.maxHp, c.hp + delta));
        return;
    }
    if      (attr == "MAX_ENERGY") {
        c.maxEnergy = std::max(0, c.maxEnergy + delta);
        c.energy    = std::min(c.energy, c.maxEnergy);
        return;
    }
    if      (attr == "ENERGY") { c.energy = std::max(0, c.energy + delta); return; }
    if      (attr == "BLOCK")  { c.block  = std::max(0, c.block  + delta); return; }

    CCLOG("[Battle] TRANSFORM 未知属性: %s", attr.c_str());
}

// ---------------- 伤害预览（只读）----------------
Battle::DamagePreview Battle::previewAttack(const CardInstance& inst, std::size_t enemyIndex) const
{
    DamagePreview result;
    const auto* def = CardDatabase::instance().find(inst.defId);
    if (!def || enemyIndex >= enemyList.size()) return result;

    // Simulate hits on a copy so block is spent only once, even across repeats.
    Enemy target = enemyList[enemyIndex];
    const auto& me = activeCharacter();
    const int repeats = def->type == CardType::ATTACK && me.power("double_tap") > 0 ? 2 : 1;
    const bool doubleDamage = me.power("double_damage_turn") > 0;
    const int x = def->hasKeyword(CardKeyword::XCOST, inst.upgraded) ? me.energy : 0;
    int remainingHand = std::max(0, static_cast<int>(hand().size()) - 1);
    for (int r = 0; r < repeats && target.alive(); ++r) {
        for (const auto& e : def->effects) {
            if (!target.alive()) break;
            if (e.condition == "TARGET_VULNERABLE" && target.vulnerable <= 0) continue;
            if (e.condition == "TARGET_KILLED") continue;
            if (e.condition == "TARGET_POISONED" && target.poison <= 0) continue;
            if (e.condition == "TARGET_WEAK" && target.weak <= 0) continue;
            if (e.condition == "DISCARDED_THIS_TURN" && me.power("discarded_this_turn") <= 0) continue;
            const int value = inst.upgraded && e.valueUpgraded != -1 ? e.valueUpgraded : e.value;
            if (e.type == EffectType::APPLY_STATUS && e.target != TargetType::SELF &&
                e.status == StatusType::VULNERABLE) {
                target.addStatus(e.status, value);
            }
            if (!e.dealsDamage()) continue;

            int base = value;
            int times = e.timesFromX ? x : std::max(1, e.times);
            if (inst.upgraded && e.timesUpgraded >= 0) times = e.timesUpgraded;
            if (e.type == EffectType::EXHAUST_HAND) {
                times = remainingHand;
                const int draws = me.noDrawThisTurn ? 0 : times * me.power("dark_embrace");
                remainingHand = std::min(10, std::min(draws, static_cast<int>(current().draw.size() + current().discard.size())));
            } else if (e.valueFrom == "CARD_BONUS") {
                const auto bonus = run.cardBonus.find(inst.uid);
                if (bonus != run.cardBonus.end()) base += bonus->second;
            } else if (e.valueFrom == "BLOCK") base += me.block + (def->type == CardType::ATTACK ? std::max(0, me.power("rage")) : 0);
            else if (e.valueFrom == "X") base += x;
            else if (e.valueFrom == "ENERGY") base += me.energy - x;
            else if (e.valueFrom == "HAND_SIZE") base += std::max(0, static_cast<int>(hand().size()) - 1);
            else if (e.valueFrom == "STRENGTH_X_TIMES") {
                base += me.totalStrength() * std::max(0, times - 1);
                times = 1;
            } else if (e.valueFrom == "STRIKE_CARDS") {
                // The selected card is still in hand during preview.
                const auto& slot = current();
                for (const auto* pile : {&slot.hand, &slot.draw, &slot.discard, &slot.exhaust})
                    for (const auto& card : *pile) {
                        const auto* cd = CardDatabase::instance().find(card.defId);
                        if (cd && cd->name.find("打击") != std::string::npos)
                            base += inst.upgraded ? 3 : 2;
                    }
            }
            else if (e.valueFrom == "CARD_BATTLE_BONUS") base += inst.battleDamageModifier;
            else if (e.valueFrom == "ATTACKS_THIS_TURN")
                base = value * std::max(0, me.power("attacks_played_this_turn")
                                          + (def->type == CardType::ATTACK ? 1 : 0));
            else if (e.valueFrom == "SKILLS_IN_HAND") {
                int skills = 0;
                for (const auto& card : hand()) {
                    const CardDef* cd = CardDatabase::instance().find(card.defId);
                    if (cd && cd->type == CardType::SKILL) ++skills;
                }
                if (def->type == CardType::SKILL) --skills; // 预览时本牌仍在手牌中
                base = value * std::max(0, skills);
            }
            if (def->uid == "shiv") base += me.power("accuracy");
            for (int hit = 0; hit < times && target.alive(); ++hit) {
                const int block = target.block;
                const int rawLoss = target.takeDamage(me.outgoingDamage(base) * (doubleDamage ? 2 : 1));
                result.blocked += block - target.block;
                result.damage += rawLoss + block - target.block;
            }
        }
    }
    result.hpLoss = enemyList[enemyIndex].hp - target.hp;
    return result;
}

int Battle::previewDamage(const CardInstance& inst, std::size_t enemyIndex) const
{
    return previewAttack(inst, enemyIndex).hpLoss;
}

int Battle::previewDamage(std::size_t handIndex, std::size_t enemyIndex) const
{
    const auto& h = hand();
    if (handIndex >= h.size()) return 0;
    return previewDamage(h[handIndex], enemyIndex);
}

// ---------------- 新增机制：能力 / 消耗 / 生成 / X 费 / 翻倍 ----------------

std::size_t Battle::pickTargetEnemy() {
    std::vector<std::size_t> alive;
    for (std::size_t i = 0; i < enemyList.size(); ++i)
        if (enemyList[i].alive()) alive.push_back(i);
    if (alive.empty()) return enemyList.size();
    return alive[rng.range(0, (int)alive.size() - 1)];
}

void Battle::gainBlock(PlayerSlot& slot, int amount) {
    if (amount <= 0) return;
    slot.character.block += amount;

    BattleEvent ev;
    ev.type        = BattleEvent::Type::BLOCK_GAINED;
    ev.playerIndex = playerIndexOf(slot);
    ev.amount      = amount;
    _events.push_back(ev);

    PowerHooks::instance().onGainBlock(*this, slot, amount);   // 主宰等能力
}

// 失去生命（唯一入口）：中毒、自伤、诅咒、献祭类效果都走这里
// 注意：不经过格挡，且会触发 Rules 里的 onLoseHp（破裂等）
void Battle::loseHp(PlayerSlot& slot, int amount) {
    if (amount <= 0) return;
    if (slot.character.power("intangible") > 0) amount = std::min(amount, 1);

    const int before = slot.character.hp;
    slot.character.hp = std::max(0, slot.character.hp - amount);
    const int lost = before - slot.character.hp;
    if (lost <= 0) return;

    CCLOG("[Battle] %s 失去 %d 点生命（HP %d/%d）",
          slot.character.name.c_str(), lost, slot.character.hp, slot.character.maxHp);

    BattleEvent ev;
    ev.type        = BattleEvent::Type::PLAYER_HP_LOSS;
    ev.playerIndex = playerIndexOf(slot);
    ev.amount      = lost;
    _events.push_back(ev);

    discountBloodForBlood(slot);                                 // 血债血偿：本场每失去一次生命，费用 -1
    PowerHooks::instance().onLoseHp(*this, slot, lost);        // 破裂等能力
    syncRunState();                                            // 立刻写回整局数据
}

// 血债血偿（原版：本场每失去 1 次生命，费用 -1）。费用减免记录在该玩家所有副本的 constModifier 上。
void Battle::discountBloodForBlood(PlayerSlot& slot) {
    bool changed = false;
    auto lower = [&](std::vector<CardInstance>& pile) {
        for (auto& c : pile) {
            if (c.defId == "ic_blood_for_blood") { ++c.constModifier; changed = true; }
            if (c.defId == "masterful_stab") { --c.constModifier; changed = true; }
        }
    };
    lower(slot.hand); lower(slot.draw); lower(slot.discard); lower(slot.exhaust);
    if (changed) {
        CCLOG("[Battle] %s 失去生命 → 血债血偿费用 -1 / 精巧刺击费用 +1", slot.character.name.c_str());
    }
}

// 弃一张已在手牌中被移除的牌：统一触发“被弃时”效果（战术家 / 反射）。
void Battle::discardCard(PlayerSlot& slot, const CardInstance& card) {
    slot.discard.push_back(card);
    const CardDef* d = CardDatabase::instance().find(card.defId);
    if (!d) return;
    if (d->uid == "tactician") {
        slot.character.energy += card.upgraded ? 2 : 1;
        CCLOG("[Battle] 战术家被弃：获得能量");
    } else if (d->uid == "reflex") {
        drawCards(slot, card.upgraded ? 3 : 2);
        CCLOG("[Battle] 反射被弃：抽牌");
    }
}

// 从手牌随机弃掉 count 张（count <= 0 表示全部）；filter = NON_ATTACK 时跳过攻击牌。
int Battle::discardCards(PlayerSlot& slot, int count, const std::string& filter) {
    std::vector<std::size_t> candidates;
    for (std::size_t i = 0; i < slot.hand.size(); ++i) {
        const CardDef* cd = CardDatabase::instance().find(slot.hand[i].defId);
        if (filter == "NON_ATTACK" && cd && cd->type == CardType::ATTACK) continue;
        candidates.push_back(i);
    }
    if (candidates.empty()) return 0;
    const int want = count <= 0 ? static_cast<int>(candidates.size())
                                : std::min(count, static_cast<int>(candidates.size()));
    std::vector<std::size_t> selected;
    for (int k = 0; k < want; ++k) {
        const int pick = rng.range(0, static_cast<int>(candidates.size()) - 1);
        selected.push_back(candidates[static_cast<std::size_t>(pick)]);
        candidates.erase(candidates.begin() + pick);
    }
    std::sort(selected.begin(), selected.end(), std::greater<std::size_t>());
    std::vector<CardInstance> discarded;
    for (const std::size_t idx : selected) {
        discarded.push_back(slot.hand[idx]);
        slot.hand.erase(slot.hand.begin() + idx);
    }
    for (const auto& card : discarded) discardCard(slot, card);
    if (!discarded.empty()) {
        slot.character.addPower("discarded_this_turn", static_cast<int>(discarded.size()));
        // 内脏切除：本回合每弃一张牌，费用 -1（只影响本回合）
        auto reduce = [&](std::vector<CardInstance>& pile) {
            for (auto& c : pile) if (c.defId == "eviscerate") c.turnModifier += static_cast<int>(discarded.size());
        };
        reduce(slot.hand); reduce(slot.draw); reduce(slot.discard); reduce(slot.exhaust);
    }
    return static_cast<int>(discarded.size());
}

void Battle::resetTurnCardModifiers(PlayerSlot& slot) {
    auto clear = [](std::vector<CardInstance>& pile) {
        for (auto& card : pile) card.turnModifier = 0;
    };
    clear(slot.hand); clear(slot.draw); clear(slot.discard); clear(slot.exhaust);
}

void Battle::addCardToHand(PlayerSlot& slot, const std::string& cardId, int count, bool upgraded) {
    for (int i = 0; i < std::max(0, count); ++i) {
        CardInstance card = CardDatabase::instance().makeInstance(cardId, upgraded);
        if (slot.hand.size() < 10) slot.hand.push_back(card);
        else slot.discard.push_back(card);
    }
}

void Battle::applyStatusToAllEnemies(StatusType status, int stacks) {
    for (std::size_t i = 0; i < enemyList.size(); ++i) {
        if (!enemyList[i].alive()) continue;
        enemyList[i].addStatus(status, stacks);
        BattleEvent ev;
        ev.type = BattleEvent::Type::STATUS_APPLIED;
        ev.enemyIndex = static_cast<int>(i);
        ev.statusName = statusName(status);
        ev.amount = stacks;
        _events.push_back(ev);
    }
}

int Battle::playerIndexOf(const PlayerSlot& slot) const {
    for (std::size_t i = 0; i < players.size(); ++i) {
        if (&players[i] == &slot) return static_cast<int>(i);
    }
    return -1;
}

// 玩家回合开始：中毒结算（无视格挡；结算后层数 -1）
void Battle::applyPlayerPoison(PlayerSlot& slot) {
    const int stacks = slot.character.poison;
    if (stacks <= 0) return;

    loseHp(slot, stacks);                                      // 走统一入口，触发破裂
    slot.character.poison = std::max(0, stacks - 1);
    CCLOG("[Battle] %s 中毒结算 %d 点（剩余 %d 层）",
          slot.character.name.c_str(), stacks, slot.character.poison);
}

// 敌人回合开始：中毒结算（无视格挡；结算后层数 -1）
void Battle::applyEnemyPoison(Enemy& enemy) {
    const int stacks = enemy.poison;
    if (stacks <= 0 || !enemy.alive()) return;

    const bool wasAlive = enemy.alive();
    const int lost = std::min(enemy.hp, stacks);
    enemy.hp -= lost;
    enemy.poison = std::max(0, stacks - 1);

    CCLOG("[Battle] %s 中毒结算 %d 点（剩余 %d 层），剩 %d",
          enemy.name.c_str(), stacks, enemy.poison, enemy.hp);

    recordEnemyHit(enemy, lost, wasAlive, currentPlayer);      // 事件 + 击杀遗物
}

bool Battle::damageRandomEnemy(int amount) {
    const std::size_t t = pickTargetEnemy();
    if (t >= enemyList.size()) return false;
    damageEnemy(enemyList[t], amount);
    return true;
}

bool Battle::damageAllEnemies(int amount) {
    bool hit = false;
    for (auto& en : enemyList) {
        if (!en.alive()) continue;
        damageEnemy(en, amount);
        hit = true;
    }
    return hit;
}
void Battle::applyHandCurses(PlayerSlot& slot) {
    // 诅咒 / 状态牌（如灼烧）的 end-of-turn 效果写在 effects 里，只在回合结束仍留在手牌时结算一次
    for (const auto& c : slot.hand) {
        const CardDef* d = CardDatabase::instance().find(c.defId);
        if (!d || (d->type != CardType::CURSE && d->type != CardType::STATUS)) continue;
        for (const CardEffect& e : d->effects) {
            resolveEffect(*d, e, c.upgraded, -1);
            if (allPlayersDown()) return;
        }
        CCLOG("[Battle] 回合结束手牌「%s」生效", d->name.c_str());
    }
}

// ---------------- 敌方伤害预览（只读）----------------

namespace {
// 单次意图对某玩家的掉血模拟；blockLeft 会被逐段消耗（多段攻击第二下吃不到第一下用掉的格挡）
int simulateAction(const Enemy& enemy, const EnemyAction& action,
                   const Character& player, int& blockLeft)
{
    if (action.type != EnemyActionType::ATTACK) return 0;

    const int perHit = enemy.outgoingDamage(action.value);   // 敌人力量 / 虚弱
    const int times  = std::max(1, action.times);
    int lostTotal = 0;

    for (int t = 0; t < times; ++t) {
        const int dmg = player.incomingDamage(perHit);       // 玩家易伤
        const int absorbed = std::min(blockLeft, dmg);
        blockLeft -= absorbed;
        lostTotal += dmg - absorbed;
    }
    return lostTotal;
}

// 这个意图是否会打到指定玩家
bool actionHitsPlayer(const EnemyAction& action, std::size_t playerIndex)
{
    switch (action.attackType) {
    case EnemyAttackType::ALL:        return true;
    case EnemyAttackType::PARTICULAR: return action.target == static_cast<int>(playerIndex);
    case EnemyAttackType::RANDOM:
    default:                          return true;
    }
}
} // namespace

int Battle::previewEnemyDamage(std::size_t enemyIndex, std::size_t playerIndex) const
{
    if (enemyIndex >= enemyList.size() || playerIndex >= players.size()) return 0;

    const Enemy& enemy = enemyList[enemyIndex];
    if (!enemy.alive()) return 0;

    const EnemyAction* action = EnemyDatabase::instance().actionAt(
        enemy.defId, actionIndexForRound(turn, enemy.defId));
    if (action == nullptr) return 0;
    if (!actionHitsPlayer(*action, playerIndex)) return 0;

    const Character& player = players[playerIndex].character;
    if (!player.alive()) return 0;

    int blockLeft = player.block;
    return simulateAction(enemy, *action, player, blockLeft);
}

int Battle::previewTotalIncomingDamage(std::size_t playerIndex) const
{
    if (playerIndex >= players.size()) return 0;

    const Character& player = players[playerIndex].character;
    if (!player.alive()) return 0;

    int blockLeft = player.block;
    int lostTotal = 0;

    for (const Enemy& enemy : enemyList) {
        if (!enemy.alive()) continue;
        const EnemyAction* action = EnemyDatabase::instance().actionAt(
            enemy.defId, actionIndexForRound(turn, enemy.defId));
        if (action == nullptr) continue;
        if (!actionHitsPlayer(*action, playerIndex)) continue;
        lostTotal += simulateAction(enemy, *action, player, blockLeft);
    }
    return lostTotal;
}
