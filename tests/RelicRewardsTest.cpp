#include "Core/RunState.h"
#include "Relic/RelicDatabase.h"

#include <cstdlib>
#include <iostream>

namespace
{
    const RelicId badgeId = "journey_badge";

    void expect(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void testRelicDefinition()
    {
        const auto* badge = RelicDatabase::instance().find(badgeId);
        expect(badge != nullptr, "The Journey Badge definition should exist");
        expect(badge->trigger == RelicTrigger::ON_BATTLE_START, "The badge should trigger at battle start");
        expect(badge->effects.size() == 1, "The badge should define a single effect");
        const auto& effect = badge->effects.front();
        expect(effect.type == RelicEffectType::BLOCK && effect.scope == RelicTargetScope::SELF && effect.value == 2,
            "The badge should grant two block to its owner");
        expect(findRelicDef("missing") == nullptr, "An unknown relic should have no definition");
    }

    void testBatchRejection()
    {
        RunState run;
        run.resetPlayers({ "ironclad", "ironclad" }, 80, 123);
        const auto first = run.players[0].uid;
        const auto second = run.players[1].uid;

        expect(run.grantRelicRewards({ { first, badgeId },{ second, badgeId } }) ==
            RelicRewardResult::DUPLICATE_IN_BATCH,
            "Two players should not receive the same relic in one batch");
        expect(run.grantRelicRewards({ { first, badgeId },{ first, badgeId } }) ==
            RelicRewardResult::DUPLICATE_IN_BATCH,
            "A batch should reject repeated entries for one player");
        expect(run.grantRelicRewards({ { first, badgeId },{ second, "missing" } }) ==
            RelicRewardResult::UNKNOWN_RELIC,
            "An unknown relic should reject the batch");
        expect(run.grantRelicRewards({ { first, badgeId },{ 999, badgeId } }) ==
            RelicRewardResult::UNKNOWN_PLAYER,
            "An unknown player should reject the batch");
        expect(run.players[0].relics.empty() && run.players[1].relics.empty(),
            "A rejected batch should not grant any relics");
    }

    void testIndependentOwnership()
    {
        RunState run;
        run.resetPlayers({ "ironclad", "ironclad" }, 80, 123);
        const auto first = run.players[0].uid;
        const auto second = run.players[1].uid;
        std::swap(run.players[0], run.players[1]);

        expect(run.grantRelicRewards({ { first, badgeId } }) == RelicRewardResult::GRANTED,
            "A known relic should be granted to a known player");
        expect(run.players[1].hasRelic(badgeId) && run.players[0].relics.empty(),
            "The player UID should determine who receives the reward");
        expect(run.grantRelicRewards({ { first, badgeId } }) == RelicRewardResult::ALREADY_OWNED,
            "A player should not receive a second copy in a later batch");
        expect(run.grantRelicRewards({ { second, badgeId } }) == RelicRewardResult::GRANTED,
            "A second player should be able to receive the same relic in another batch");

        const auto& firstInventory = run.players[1].relics;
        const auto& secondInventory = run.players[0].relics;
        expect(firstInventory.size() == 1 && secondInventory.size() == 1,
            "Each player should own exactly one copy");
        expect(firstInventory.front().counter == 0 && !firstInventory.front().used &&
            secondInventory.front().counter == 0 && !secondInventory.front().used,
            "New relics should start with zero count and an unused trigger");
        expect(findRelicDef(firstInventory.front().defId) == findRelicDef(secondInventory.front().defId),
            "Both copies should resolve to the same definition");
        run.players[1].relics.clear();
        expect(run.players[0].hasRelic(badgeId), "Removing one copy should not affect the other player");

        run.reset("ironclad", 80, 123);
        expect(run.players.front().relics.empty(), "A new run should start with an empty relic inventory");
        expect(run.grantRelicRewards({ { run.players.front().uid, badgeId } }) == RelicRewardResult::GRANTED,
            "The same grant API should work in single player");
    }
}

int main()
{
    testRelicDefinition();
    testBatchRejection();
    testIndependentOwnership();
    std::cout << "Relic reward tests passed\n";
}
