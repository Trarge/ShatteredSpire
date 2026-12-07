#include "Battle.h"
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
        p.character.resetForBattle();
    }

    currentPlayer = 0;
    localPlayer   = (localPlayer < players.size()) ? localPlayer : 0;
    playersEnded  = 0;
    turn          = 1;
    phase         = Phase::PLAYER;

    players[currentPlayer].character.startTurn();
    drawToHand(cardPerTurn);
    syncRunState();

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
        }
    }
}

// ---------------- 回合流程 ----------------

void Battle::endTurn() {
    if(phase != Phase::PLAYER)  return;

    PlayerSlot& slot = current();
    moveCards(slot.hand, slot.discard);       // 手牌进弃牌堆
    slot.character.endTurn(turn);              // 清护甲、状态递减、清理到期的临时力量/敏捷
    ++playersEnded;

    // 还有玩家没行动 -> 下一个
    if (playersEnded < (int)players.size()) {
        ++currentPlayer;
        players[currentPlayer].character.startTurn();
        drawToHand(cardPerTurn);
        syncRunState();
        return;
    }

    // 全员结束 -> 敌人行动
    phase = Phase::ENEMY;
    for (auto& enemy : enemyList) enemy.startTurn();   // 敌人回合开始：清护甲

    for (auto& enemy : enemyList) {
        if (!enemy.alive()) continue;

        executeEnemyAction(enemy);            // 按 def.actions 循环执行（几动一循环）
        enemy.endTurn();                      // 回合类状态递减（护甲保留到玩家回合）

        if (allPlayersDown()) { phase = Phase::DEFEAT; syncRunState(); return; }
    }

    // 新一轮
    playersEnded  = 0;
    currentPlayer = 0;
    ++turn;
    players[currentPlayer].character.startTurn();
    phase = Phase::PLAYER;
    drawToHand(cardPerTurn);
    syncRunState();

    checkBattleEnd();
}

void Battle::drawToHand(int n){
    PlayerSlot& slot = current();
    for (int i = 0; i < n; ++i){
        if (slot.hand.size() >= 10) break;        // 手牌上限
        if (slot.draw.empty()){
            if (slot.discard.empty()) break;      // 这套牌抽干了
            moveCards(slot.discard, slot.draw);   // 弃牌堆洗回抽牌堆
            rng.shuffle(slot.draw);
        }
        moveCards(slot.draw, slot.hand, 1);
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

// 出牌：handIndex 为当前玩家手牌序号，targetIndex 为敌人序号（-1 = 无目标/自己）
bool Battle::playCard(std::size_t handIndex, int targetIndex){
    if(phase != Phase::PLAYER)  return false;

    PlayerSlot& slot = current();
    if(handIndex >= slot.hand.size())   return false;

    const CardInstance inst = slot.hand[handIndex];
    const CardDef* def = CardDatabase::instance().find(inst.defId);
    if(!def){
        CCLOG("未知卡牌 id：%s", inst.defId.c_str());
        return false;
    }

    if(def->target == TargetType::SINGLE_ENEMY){
        if(targetIndex < 0 || targetIndex >= (int)enemyList.size()) return false;
        if(!enemyList[targetIndex].alive()) return false;
    }

    // 费用：constModifier 为「减费量」
    const int baseCost = (inst.upgraded && def->costUpgraded >= 0) ? def->costUpgraded : def->cost;
    const int cost = std::max(0, baseCost - inst.constModifier);
    if(slot.character.energy < cost)    return false;
    slot.character.energy -= cost;

    for(const CardEffect& e : def->effects){
        resolveEffect(*def, e, inst.upgraded, targetIndex);
        if(finished())  break;
    }

    // DELIVER：其它效果全部结算后，把这张牌交给队友（只在战斗中传递，RunState.deck 不变）
    const CardEffect* deliver = nullptr;
    for (const CardEffect& e : def->effects) {
        if (e.type == EffectType::DELIVER) { deliver = &e; break; }
    }

    const CardInstance played = slot.hand[handIndex];
    slot.hand.erase(slot.hand.begin() + handIndex);

    if (deliver != nullptr && !finished()) {
        // value = 目标队友下标；-1（或非法/已死/自己）= 随机队友，永远不含自己
        const int raw = (inst.upgraded && deliver->valueUpgraded >= 0)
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
            checkBattleEnd();
            return true;
        }

        CCLOG("[Battle] 「%s」没有可传递的队友，按普通牌处理", def->name.c_str());
    }

    if(def->exhaust)    slot.exhaust.push_back(played);
    else                slot.discard.push_back(played);

    checkBattleEnd();
    return true;
}

void Battle::resolveEffect(const CardDef& def, const CardEffect& e, bool upgraded, int targetIndex)
{
    CC_UNUSED_PARAM(def);

    const int v = (upgraded && e.valueUpgraded >= 0) ? e.valueUpgraded : e.value;
    Character& me = current().character;

    switch (e.type)
    {
    case EffectType::DAMAGE:
    {
        // 动态数值来源：
        //   BLOCK     -> 伤害 = 当前格挡（全身撞击）
        //   ENERGY    -> 伤害 = 当前能量
        //   HAND_SIZE -> 伤害 = 手牌数
        // 空则只用 value；value 作为加成一起算。
        int base = v;
        if      (e.valueFrom == "BLOCK")     base += current().character.block;
        else if (e.valueFrom == "ENERGY")    base += current().character.energy;
        else if (e.valueFrom == "HAND_SIZE") base += static_cast<int>(current().hand.size());

        const int times = std::max(1, e.times);
        if (e.target == TargetType::ALL_ENEMY) {
            for (auto& enemy : enemyList) {
                if (!enemy.alive()) continue;
                for (int t = 0; t < times; ++t) damageEnemy(enemy, base);
            }
        } else {
            if (targetIndex < 0 || targetIndex >= (int)enemyList.size()) return;
            for (int t = 0; t < times; ++t) damageEnemy(enemyList[targetIndex], base);
        }
        break;
    }

    case EffectType::BLOCK:
        me.block += me.blockGain(v);            // 敏捷在这里生效
        break;

    case EffectType::DRAW:
        drawToHand(v);
        break;

    case EffectType::GAIN_ENERGY:
        me.energy += v;
        break;

    case EffectType::HEAL:
        me.heal(v);
        syncRunState();
        break;

    case EffectType::APPLY_STATUS:
            if (e.target == TargetType::SELF) {      // 给自己加状态
                if (e.status == StatusType::STRENGTH && e.duration > 0) {
                    // 临时力量：duration 回合后消失（如「屈伸：本回合 +2 力量」）
                    me.tmpStrength += v;
                    const int expire = turn + e.duration - 1;
                    if (expire > me.tmpStrengthTime) me.tmpStrengthTime = expire;
                    CCLOG("[Battle] %s 获得临时力量 %d（到第 %d 回合）",
                          me.name.c_str(), v, me.tmpStrengthTime);
                } else if (e.status == StatusType::DEXTERITY && e.duration > 0) {
                    me.tmpDexterity += v;
                    const int expire = turn + e.duration - 1;
                    if (expire > me.tmpDexterityTime) me.tmpDexterityTime = expire;
                    CCLOG("[Battle] %s 获得临时敏捷 %d（到第 %d 回合）",
                          me.name.c_str(), v, me.tmpDexterityTime);
                } else {
                    me.addStatus(e.status, v);           // 永久力量/敏捷 与 易伤/虚弱/中毒
                }
                break;
            }
        if (targetIndex < 0 || targetIndex >= (int)enemyList.size()) return;
        if (!enemyList[targetIndex].alive()) return;
        enemyList[targetIndex].addStatus(e.status, v);
        break;

    case EffectType::DELIVER:
        // 这里不做任何事：传递在 playCard() 里等所有效果结算完再统一处理
        break;

    case EffectType::TRANSFORM:
    {
        // attribute 为空时把 status 当作属性名（方便只写 status 的卡）
        const std::string attr = e.attribute.empty() ? statusName(e.status) : e.attribute;

        if (e.target == TargetType::SELF || e.target == TargetType::NONE) {
            applyTransform(me, attr, v);
            syncRunState();                      // 可能改了 hp / maxHp
            CCLOG("[Battle] %s 的 %s %+d（现在 %s）",
                  me.name.c_str(), attr.c_str(), v, describeAttribute(me, attr).c_str());
        } else {
            if (targetIndex < 0 || targetIndex >= (int)enemyList.size()) return;
            Enemy& en = enemyList[targetIndex];
            if (!en.alive()) return;
            if      (attr == "STRENGTH")   en.strength   += v;
            else if (attr == "VULNERABLE") en.vulnerable  = std::max(0, en.vulnerable + v);
            else if (attr == "WEAK")       en.weak        = std::max(0, en.weak + v);
            else CCLOG("[Battle] TRANSFORM 对敌人暂不支持属性 %s", attr.c_str());
        }
        break;
    }
    }
}

// 当前玩家 -> 敌人
void Battle::damageEnemy(Enemy& enemy, int base)
{
    if (!enemy.alive()) return;

    const Character& me = current().character;
    const int dmg  = me.outgoingDamage(base);   // 玩家力量/虚弱
    const int lost = enemy.takeDamage(dmg);     // 敌人易伤/格挡

    BattleEvent ev;
    ev.type = BattleEvent::Type::ENEMY_HIT;
    ev.enemyIndex = static_cast<int>(&enemy - enemyList.data());
    ev.amount = lost;
    _events.push_back(ev);

    CCLOG("[Battle] %s 对 %s 造成 %d（掉血 %d），剩 %d",
          me.name.c_str(), enemy.name.c_str(), dmg, lost, enemy.hp);
}

// 敌人 -> 指定玩家
void Battle::enemyAttack(Enemy& enemy, std::size_t target, int base)
{
    if (target >= players.size() || target < 0) return;
    Character& c = players[target].character;

    const int dmg  = enemy.outgoingDamage(base);  // 敌人力量/虚弱
    const int lost = c.takeDamage(dmg);           // 玩家易伤/格挡

    BattleEvent ev;
    ev.type = BattleEvent::Type::PLAYER_HIT;
    ev.enemyIndex = static_cast<int>(&enemy - enemyList.data());
    ev.playerIndex = static_cast<int>(target);
    ev.amount = lost;
    _events.push_back(ev);

    CCLOG("[Battle] %s 攻击 %s(#%u) %d（掉血 %d），HP %d/%d",
          enemy.name.c_str(), c.name.c_str(), c.uid, dmg, lost, c.hp, c.maxHp);
}

void Battle::checkBattleEnd()
{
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
            if (allPlayersDown()) return;

            switch (a->attackType) {
            case EnemyAttackType::ALL:                       // 打所有人
                for (std::size_t t = 0; t < players.size(); ++t) {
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
        CCLOG("[Battle] %s 获得状态 %d 层", enemy.name.c_str(), a->value);
        break;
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

// 从整局数据建战斗角色：关键点是 hp 从 run.players[i].hp 带进来，
// 这样上一场打剩的血、商店回的血都会延续，而不是每场都从 80 开始。
void Battle::addPlayerFromRun(std::size_t runIndex)
{
    if (runIndex >= run.players.size()) {
        CCLOG("[Battle] addPlayerFromRun: 下标越界 %zu（RunState 里只有 %zu 人）",
              runIndex, run.players.size());
        return;
    }

    const PlayerRunState& pr = run.players[runIndex];

    Character c;
    c.uid       = pr.uid;
    c.id        = pr.characterId;
    c.name      = pr.characterId;     // TODO: 以后从角色表取中文名
    c.maxHp     = pr.maxHp;
    c.hp        = pr.hp;              // 战斗初始血量
    c.maxEnergy = 3;                  // TODO: 以后从角色/遗物算

    addPlayer(c, pr.deck);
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
int Battle::previewDamage(const CardInstance& inst, std::size_t enemyIndex) const
{
    if (enemyIndex >= enemyList.size()) return 0;

    const CardDef* def = CardDatabase::instance().find(inst.defId);
    if (!def) return 0;

    const Enemy& enemy = enemyList[enemyIndex];
    const Character& me = activeCharacter();

    int total = 0;
    for (const CardEffect& e : def->effects) {
        if (e.type != EffectType::DAMAGE) continue;

        int base = (inst.upgraded && e.valueUpgraded >= 0) ? e.valueUpgraded : e.value;

        if      (e.valueFrom == "BLOCK")     base += me.block;
        else if (e.valueFrom == "ENERGY")    base += me.energy;
        else if (e.valueFrom == "HAND_SIZE") base += static_cast<int>(hand().size());

        base = me.outgoingDamage(base);              // 力量 + 临时力量，虚弱打折
        if (enemy.vulnerable > 0) base = base * 3 / 2;   // 敌人易伤
        base -= enemy.block;                         // 预估“实际掉血”
        if (base < 0) base = 0;

        total += base * std::max(1, e.times);
    }
    return total;
}

int Battle::previewDamage(std::size_t handIndex, std::size_t enemyIndex) const
{
    const auto& h = hand();
    if (handIndex >= h.size()) return 0;
    return previewDamage(h[handIndex], enemyIndex);
}