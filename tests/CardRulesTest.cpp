#include "Battle/Battle.h"
#include "Card/CardDatabase.h"
#include "platform/CCFileUtils.h"
#include <iostream>

int main(int argc, char** argv)
{
    if (argc > 1) cocos2d::FileUtils::getInstance()->addSearchPath(argv[1], true);
    auto& cards = CardDatabase::instance();
    if (!cards.load("data/cards/index.json")) return 1;
    int count = 0;
    for (const auto& id : cards.allIds())
    for (bool upgraded : {false, true})
    {
        const auto* def = cards.find(id);
        if (!def || (upgraded && !def->canUpgrade)) continue;
        RunState run;
        run.reset("ironclad", 80, 17);
        run.local().deck.push_back(cards.makeInstance(id, upgraded));
        Battle battle(run, run.seed);
        battle.addPlayersFromRun();
        Enemy target;
        target.hp = target.maxHp = 100;
        battle.addEnemy(target);
        battle.start();
        if (battle.hand().empty()) return 2;
        auto& me = const_cast<Character&>(battle.activeCharacter());
        me.energy = 5;
        const auto card = battle.hand().front();
        const bool blocked = def->hasKeyword(CardKeyword::UNPLAYABLE, upgraded);
        if (def->description.empty() && !blocked) return 3;
        if (id == "calculated_gamble" && def->hasKeyword(CardKeyword::EXHAUST, upgraded) == upgraded) return 4;
        if ((id == "after_image" || id == "infinite_blades") &&
            def->hasKeyword(CardKeyword::INNATE, upgraded) != upgraded) return 5;
        if (def->type == CardType::SKILL && !def->hasKeyword(CardKeyword::XCOST, upgraded) && !blocked) {
            me.addPower("corruption", 1);
            me.energy = 0;
            if (def->effectiveCost(card, true) != 0) return 6;
        }
        const bool played = battle.playCard(0, 0);
        if ((blocked && played) || (!played && id == "defend") || me.energy < 0 || target.hp < 0) {
            std::cerr << "Invalid play: " << id << std::endl;
            return 7;
        }
        if (played && id == "defend" && battle.exhaustCountOf(0) != 1) return 8;
        if (!battle.finished()) battle.endTurn();
        ++count;
    }
    std::cout << count << " card variants checked.\n";
}
