#include "Battle.h"

#include <cstddef>

Battle::Battle(RunState& runState, std::uint32_t seed)
    :   run(runState), rng(seed){}

void Battle::start(){
    // 拷贝牌组，抽牌，洗牌
    handCards.clear();
    drawCards.clear();
    discardCards.clear();
    exhaustCards.clear();

    // TODO: 拷贝牌组
    rng.shuffle(drawCards);

    maxEnergy = 3;
    energy = 3;
    turn = 1;
    cardPerTurn = 5;
    cardSum = handCards.size() + drawCards.size() + discardCards.size();
    phase = Phase::PLAYER;
}

void Battle::addEnemy(const Enemy& enemy) {
    enemyList.push_back(enemy);
}

bool Battle::finished() const {
    return (phase == Phase::VICTORY || phase == Phase::DEFEAT);
}

BattleResult Battle::result() const {
    BattleResult r;
    r.hpLeft = run.hp;
    r.victory = (phase == Phase::VICTORY);
    return r;
}

int Battle::getEnergy() const{ return energy; }
int Battle::getPlayerBlock() const { return playBlock; }
Phase Battle::getPhase() const { return phase; }

void Battle::endTurn() {
    if(phase != Phase::PLAYER)  return;

    // 结算手牌堆里面的负面效果牌
    if(run.hp <= 0) {
        phase = Phase::DEFEAT;
        return;
    }

    moveCards(handCards, discardCards);

    phase = Phase::ENEMY;
    // TODO: enemy动，对玩家造成效果
    if(run.hp <= 0){
        phase = Phase::DEFEAT;
        return;
    }

    phase = Phase::PLAYER;
    energy = maxEnergy;     // 能量回满
    playBlock = 0;          // 清除护甲
    ++turn;
    drawToHand(cardPerTurn);
}

void Battle::drawToHand(int n){
    for (int i = 0; i < n; ++i){
        if (handCards.size() >= 10) break;   // 手牌上限
        if (drawCards.empty()){
            if (discardCards.empty()) break; // 没牌可抽了

            moveCards(discardCards, drawCards); // 弃牌堆全部移回抽牌堆
            rng.shuffle(drawCards);             // 洗弃牌堆
        }
        moveCards(drawCards, handCards, 1);
    }
}

void Battle::moveCards(std::vector<CardInstance>& v1,
    std::vector<CardInstance>& v2,
    int n){

    if(n < 0)  return;

    const std::size_t count =
        (n == 0 || static_cast<std::size_t>(n) > v1.size())
            ? v1.size()
            : static_cast<std::size_t>(n);

    for(std::size_t i = 0; i < count; ++i){
        v2.push_back(v1[i]);
    }
    v1.erase(v1.begin(),
             v1.begin() + static_cast<std::ptrdiff_t>(count));
}

// 出牌操作，handIndex为牌在手牌堆中的序号，targetIndex为敌人的序号，-1为对自己释放(头文件设置了默认)
bool Battle::playCard(std::size_t handIndex, int targetIndex){
    if(phase != Phase::PLAYER)  return false;
    if(handIndex >= handCards.size())   return false;

    // 1）获取卡的信息
    // 2）扣费
    // 3）卡牌效果结算
    // 4）移动卡牌至其他堆
    // 5）判断是否判出胜负

    return true;
}
