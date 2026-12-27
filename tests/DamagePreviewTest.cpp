#include "Battle/Battle.h"
#include "Card/CardDatabase.h"
#include "platform/CCFileUtils.h"
#include <iostream>

int main(int argc, char** argv)
{
    if (argc > 1) cocos2d::FileUtils::getInstance()->addSearchPath(argv[1], true);
    auto& cards = CardDatabase::instance();
    if (!cards.load("data/cards/index.json")) return 1;
    int cases = 0;
    for (const auto id : {"bash", "twin_strike", "ic_heavy_blade", "ic_perfected_strike", "ic_pummel"})
    for (int hp : {15, 100})
    for (int armor : {0, 5, 30})
    for (int vulnerable : {0, 2})
    for (bool twice : {false, true})
    {
        RunState run;
        run.reset("ironclad", 80, 17);
        run.players.front().deck.push_back(cards.makeInstance(id, true));
        Battle battle(run, run.seed);
        battle.addPlayersFromRun();
        Enemy enemy;
        enemy.hp = enemy.maxHp = hp;
        enemy.block = armor;
        enemy.vulnerable = vulnerable;
        battle.addEnemy(enemy);
        battle.start();
        auto& me = const_cast<Character&>(battle.activeCharacter());
        me.strength = 3;
        if (twice) me.addPower("double_tap", 1);
        if (battle.hand().empty()) return 2;
        const auto result = battle.previewAttack(battle.hand().front(), 0);
        const auto& target = battle.enemies().front();
        if (target.hp != hp || target.block != armor || target.vulnerable != vulnerable) return 3;
        if (std::string(id) == "bash" && hp == 15 && armor == 5 && vulnerable && !twice &&
            (result.damage != 19 || result.blocked != 5 || result.hpLoss != 14)) return 4;
        if (!battle.playCard(0, 0)) return 5;
        if (result.hpLoss != hp - target.hp || result.blocked != armor - target.block) {
            std::cerr << id << " preview mismatch " << result.hpLoss << " vs " << hp - target.hp;
            return 6;
        }
        ++cases;
    }
    for (bool upgraded : {false, true})
    {
        RunState run;
        run.reset("ironclad", 80, 17);
        run.local().deck.push_back(cards.makeInstance("ic_rampage", upgraded));
        const int base = upgraded ? 10 : 8;
        const int grow = upgraded ? 8 : 5;
        for (int fight = 0; fight < 2; ++fight)
        {
            Battle battle(run, run.seed);
            battle.addPlayersFromRun();
            Enemy enemy;
            enemy.hp = enemy.maxHp = 100;
            battle.addEnemy(enemy);
            battle.start();
            for (int turn = 0; turn < 3; ++turn)
            {
                const int expected = base + turn * grow;
                if (battle.hand().empty() || battle.previewDamage(battle.hand().front(), 0) != expected)
                    return 7;
                const int hp = battle.enemies().front().hp;
                if (!battle.playCard(0, 0) || hp - battle.enemies().front().hp != expected ||
                    !run.cardBonus.empty() || run.local().deck.front().battleDamageModifier != 0)
                    return 8;
                battle.endTurn();
            }
        }
    }
    for (bool upgraded : {false, true})
    for (bool drawOnExhaust : {false, true})
    for (bool twice : {false, true})
    {
        RunState run;
        run.reset("ironclad", 80, 17);
        for (int i = 0; i < 9; ++i) run.local().deck.push_back(cards.makeInstance("ic_fiend_fire", upgraded));
        Battle battle(run, run.seed);
        battle.addPlayersFromRun();
        Enemy enemy;
        enemy.hp = enemy.maxHp = 200;
        enemy.block = 3;
        enemy.vulnerable = 2;
        battle.addEnemy(enemy);
        battle.start();
        auto& me = const_cast<Character&>(battle.activeCharacter());
        me.strength = 2;
        if (drawOnExhaust) me.addPower("dark_embrace", 1);
        if (twice) me.addPower("double_tap", 1);
        const int expected = (drawOnExhaust && twice ? 8 : 4) * (upgraded ? 18 : 13) - 3;
        if (battle.previewDamage(battle.hand().front(), 0) != expected ||
            !battle.playCard(0, 0) || battle.enemies().front().hp != 200 - expected ||
            battle.hand().size() != (drawOnExhaust && !twice ? 4u : 0u)) return 9;
    }
    std::cout << "Rampage growth resets between fights.\n";
    std::cout << cases << " damage previews matched combat.\n";
}
