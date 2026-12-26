#include "Battle/Battle.h"
#include "Core/GameManager.h"
#include "Enemy/EnemyDatabase.h"
#include "Relic/RelicDatabase.h"
#include "platform/CCFileUtils.h"
#include "json/document.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <initializer_list>
#include <iostream>

namespace {

void expect(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void setDeck(PlayerRunState& player, std::initializer_list<const char*> ids)
{
    player.deck.clear();
    for (const auto* id : ids) {
        auto& cards = CardDatabase::instance();
        expect(cards.find(id) != nullptr, "Test card must exist");
        player.deck.push_back(cards.makeInstance(id));
    }
}

void play(Battle& battle, const CardId& id, int target = -1)
{
    const auto& hand = battle.hand();
    const auto position = std::find_if(hand.begin(), hand.end(), [&id](const CardInstance& card) {
        return card.defId == id;
    });
    expect(position != hand.end(), "Expected card in the active hand");
    expect(battle.playCard(static_cast<std::size_t>(position - hand.begin()), target),
           "Expected card to play successfully");
}

Enemy enemyWithHp(const char* id, int hp)
{
    auto enemy = EnemyDatabase::instance().spawn(id);
    expect(enemy.alive(), "Test enemy must exist");
    enemy.hp = hp;
    return enemy;
}

std::size_t relicEvents(const Battle& battle, const RelicId& id, int owner)
{
    return std::count_if(battle.events().begin(), battle.events().end(), [&](const BattleEvent& event) {
        return event.type == BattleEvent::Type::RELIC_TRIGGERED && event.relicId == id && event.playerIndex == owner;
    });
}

void testDatabase()
{
    const auto& database = RelicDatabase::instance();
    const RelicEffect effect;
    expect(effect.type == RelicEffectType::BLOCK && effect.scope == RelicTargetScope::SELF &&
           effect.value == 0 && effect.status == StatusType::STRENGTH,
           "Relic effects should have safe default values");
    expect(database.starterForCharacter("ironclad") == "ember_amulet" &&
           database.starterForCharacter("silent") == "shadow_watch" &&
           database.starterForCharacter("unknown").empty(), "Starter lookup should use the character ID");
    expect(database.find("missing") == nullptr, "An unknown relic should have no definition");

    const auto instance = database.makeInstance("fire_lantern");
    expect(instance.defId == "fire_lantern" && instance.counter == 0 && !instance.used,
           "A new relic should have zero count and an unused trigger");

    // 根据正式配置的顺序核对随机抽取，逐个排除直到奖池为空。
    const auto json = cocos2d::FileUtils::getInstance()->getStringFromFile("data/relics/ch1_relics.json");
    rapidjson::Document entries;
    entries.Parse(json.c_str());
    expect(entries.IsArray() && entries.Size() == 16, "Expected sixteen official relic definitions");
    Rng actual(123);
    Rng expected(123);
    auto checkPool = [&](RelicRarity rarity, std::size_t count) {
        std::vector<RelicId> remaining;
        for (const auto& entry : entries.GetArray()) {
            const auto* def = database.find(entry["id"].GetString());
            expect(def != nullptr, "Missing relic definition");
            if (def->rarity == rarity) remaining.push_back(def->id);
        }
        expect(remaining.size() == count, "Wrong number of relics in pool");
        std::vector<RelicId> excluded;
        while (!remaining.empty()) {
            const int index = expected.range(0, static_cast<int>(remaining.size()) - 1);
            const auto id = database.rollRelic(actual, excluded, rarity);
            expect(id == remaining[index], "Seeded drops must follow JSON order and exclude previous rewards");
            excluded.push_back(id);
            remaining.erase(remaining.begin() + index);
        }
        expect(database.rollRelic(actual, excluded, rarity).empty(), "Exhausted pool should be empty");
    };
    checkPool(RelicRarity::COMMON, 5);
    checkPool(RelicRarity::UNCOMMON, 5);
    checkPool(RelicRarity::RARE, 3);
    checkPool(RelicRarity::BOSS, 1);
    expect(database.rollRelic(actual, {}, RelicRarity::STARTER).empty() &&
           database.rollRelic(actual, {}, RelicRarity::STARTER, "silent") == "shadow_watch",
           "Character-only pools should require the matching character");
}

void testInvalidDefinitions()
{
    auto& database = RelicDatabase::instance();
    auto* files = cocos2d::FileUtils::getInstance();
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto root = files->getWritablePath();
    expect(!root.empty() && files->isAbsolutePath(root), "Missing writable directory");
    if (root.back() != '/' && root.back() != '\\') root += '/';
    const auto dir = root + "RelicTest_" + std::to_string(stamp) + "/";
    expect(!files->isDirectoryExist(dir) && files->createDirectory(dir), "Cannot create test directory");
    const auto index = dir + "index.json";
    if (!files->writeStringToFile(R"({"files":["bad.json"]})", index)) {
        files->removeDirectory(dir);
        expect(false, "Cannot write test index");
    }

    // 每次只改变一个配置，失败后仍应能查询原数据库。
    const char* invalid[] = {
        R"("trigger":"ON_PLAYER_HP_LOSS","hpPercentAtMost":101)",
        R"("trigger":"ON_PLAYER_HP_LOSS","hpPercentAtMost":-1)",
        R"("trigger":"ON_BATTLE_START","threshold":2)",
        R"("trigger":"ON_TURN_END","cardFilter":"ATTACK")",
        R"("trigger":"ON_TURN_START","effects":[{"type":"FIXED_DAMAGE","scope":"SELF","value":1}])",
        R"("trigger":"ON_TURN_START","effects":[{"type":"HEAL","scope":"ALL_ENEMIES","value":1}])",
        R"("trigger":"ON_PICKUP","effects":[{"type":"DRAW","scope":"SELF","value":1}])",
        R"("trigger":"ON_PICKUP","hpPercentAtMost":50)",
        R"("trigger":"ON_BATTLE_START","effects":[{"type":"APPLY_STATUS","scope":"ALL_ENEMIES","status":"DEXTERITY","value":1}])"
    };
    for (const auto* fields : invalid) {
        const auto json = std::string(R"([{"id":"invalid","rarity":"COMMON",)") + fields + "}]";
        const bool written = files->writeStringToFile(json, dir + "bad.json");
        if (!written || database.load(index) || !database.find("ember_amulet") || database.find("invalid")) {
            files->removeDirectory(dir);
            expect(false, fields);
        }
    }
    expect(files->removeDirectory(dir), "Cannot remove temporary relic definitions");
}

void testPulseGear()
{
    RunState run;
    run.resetPlayers({"ironclad", "silent"}, 80, 123);
    expect(run.grantRelicRewards({{run.local().uid, "pulse_gear"}}) == RelicRewardResult::GRANTED,
           "Cannot grant Pulse Gear");
    const auto& relics = run.local().relics;
    Battle first(run, run.seed);
    first.addPlayersFromRun();
    first.addEnemy(enemyWithHp("cultist", 48));
    first.start();
    expect(relics.front().counter == 1 && first.getEnergy() == 3, "First turn must only charge the gear");
    first.endTurn();
    expect(relics.front().counter == 1 && first.getEnergy() == 3, "Teammate turns must not charge the gear");
    first.endTurn();
    expect(relics.front().counter == 2 && first.getEnergy() == 3, "Second turn must only charge the gear");

    Battle next(run, run.seed);
    next.addPlayersFromRun();
    next.addEnemy(enemyWithHp("cultist", 48));
    next.start();
    expect(relics.front().counter == 0 && next.getEnergy() == 4 && relicEvents(next, "pulse_gear", 0) == 1,
           "Third personal turn should release the charge, even across battles");
    next.endTurn();
    next.endTurn();
    expect(relics.front().counter == 1 && next.getEnergy() == 3, "Bonus should expire after one turn");
}

void testBloodPendant()
{
    // 邪教徒首击 6 点。奇数上限时不能把略高于半血的比例截断为 50%。
    for (int maxHp : {79, 80}) {
        RunState run;
        run.reset("ironclad", maxHp, 123);
        run.local().hp = 46;
        expect(run.grantRelicRewards({{run.local().uid, "blood_pendant"}}) == RelicRewardResult::GRANTED,
               "Cannot grant Blood Pendant");
        Battle battle(run, run.seed);
        battle.addPlayersFromRun();
        battle.addEnemy(enemyWithHp("cultist", 48));
        battle.start();
        battle.endTurn();
        expect(run.local().hp == (maxHp == 80 ? 46 : 40) &&
               run.local().relics.front().used == (maxHp == 80), "Incorrect half-health boundary");
    }

    RunState run;
    run.reset("ironclad", 80, 123);
    const auto uid = run.local().uid;
    expect(run.grantRelicRewards({{uid, "soul_thorns"}, {uid, "blood_pendant"}}) == RelicRewardResult::GRANTED,
           "Cannot grant retaliation pair");
    // 虱虫连续攻击两次，每次 5 点，反伤两次、回血一次。下一场重新可用。
    for (int round = 0; round < 2; ++round) {
        run.local().hp = 37;
        Battle battle(run, run.seed);
        battle.addPlayersFromRun();
        battle.addEnemy(enemyWithHp("louse", 8));
        battle.start();
        battle.endTurn();
        expect(run.local().hp == 33 && relicEvents(battle, "blood_pendant", 0) == 1 &&
               relicEvents(battle, "soul_thorns", 0) == 2, "Pendant must heal once per battle");
    }

    for (bool shield : {false, true}) {
        run.local().hp = 5;
        if (shield) {
            expect(run.grantRelicRewards({{uid, "spire_shard_shield"}}) == RelicRewardResult::GRANTED,
                   "Cannot grant opening shield");
        }
        Battle battle(run, run.seed);
        battle.addPlayersFromRun();
        battle.addEnemy(enemyWithHp("cultist", 48));
        battle.start();
        battle.endTurn();
        expect(run.local().hp == (shield ? 5 : 0) && relicEvents(battle, "blood_pendant", 0) == 0,
               "Blocked or lethal damage must not trigger the pendant");
    }
}

void testGauntletAndLantern()
{
    RunState run;
    run.reset("ironclad", 80, 123);
    const auto uid = run.local().uid;
    expect(run.grantRelicRewards({{uid, "iron_gauntlet"}, {uid, "fire_lantern"},
                                  {uid, "watcher_statue"}, {uid, "mist_censer"},
                                  {uid, "war_horn"}}) == RelicRewardResult::GRANTED, "Cannot grant combat relics");
    setDeck(run.local(), {"strike", "strike", "strike", "defend"});
    Battle battle(run, run.seed);
    battle.addPlayersFromRun();
    battle.addEnemy(enemyWithHp("cultist", 80));
    battle.addEnemy(enemyWithHp("cultist", 80));
    battle.start();
    expect(battle.activeCharacter().strength == 1 && battle.enemies()[0].weak == 1 &&
           battle.enemies()[1].weak == 1, "Opening effects must reach all living targets");
    play(battle, "strike", 0);
    play(battle, "defend");
    const int block = battle.getPlayerBlock();
    play(battle, "strike", 0);
    expect(battle.getEnergy() == 1 && battle.getPlayerBlock() == block &&
           run.local().relics.front().counter == 2, "Lantern counts all cards, gauntlet only attacks");
    play(battle, "strike", 0);
    expect(battle.getPlayerBlock() == block + 4 && run.local().relics.front().counter == 0 &&
           relicEvents(battle, "iron_gauntlet", 0) == 1, "Third attack should give four block");
}

void testTeamHornAndStatue()
{
    RunState team;
    team.resetPlayers({"ironclad", "silent"}, 80, 123);
    expect(team.grantRelicRewards({{team.local().uid, "war_horn"}, {team.local().uid, "watcher_statue"}})
           == RelicRewardResult::GRANTED, "Cannot grant team relics");
    Battle pair(team, team.seed);
    pair.addPlayersFromRun();
    pair.addEnemy(enemyWithHp("jaw_worm", 44));
    pair.start();
    pair.endTurn();
    expect(pair.characterAt(0).block == 2 && pair.characterAt(0).strength == 1 &&
           pair.characterAt(1).strength == 1, "Horn buffs both players, statue protects its owner");
    pair.endTurn();
    expect(team.local().hp == 71 && pair.characterAt(0).strength == 1,
           "Two block should absorb part of the eleven damage attack");
}

void testPrism()
{
    RunState run;
    run.reset("ironclad", 80, 123);
    expect(run.grantRelicRewards({{run.local().uid, "arcane_prism"}}) == RelicRewardResult::GRANTED,
           "Cannot grant Arcane Prism");
    setDeck(run.local(), {"ic_inflame", "ic_inflame", "ic_inflame", "ic_inflame",
                          "ic_inflame", "ic_inflame", "ic_inflame", "ic_inflame"});
    Battle battle(run, run.seed);
    battle.addPlayersFromRun();
    battle.addEnemy(enemyWithHp("cultist", 48));
    battle.start();
    play(battle, "ic_inflame");
    expect(battle.hand().size() == 6, "First power should draw two cards");
    play(battle, "ic_inflame");
    expect(battle.hand().size() == 5 && relicEvents(battle, "arcane_prism", 0) == 1,
           "Second power must not trigger Prism");
}

void testSigilKills()
{
    RunState run;
    run.reset("ironclad", 80, 123);
    const auto uid = run.local().uid;
    run.local().hp = 50;
    expect(run.grantRelicRewards({{uid, "thunder_sigil"}, {uid, "resonance_codex"}, {uid, "raider_badge"}})
           == RelicRewardResult::GRANTED, "Cannot grant skill relics");
    setDeck(run.local(), {"flex", "flex", "flex"});
    Battle battle(run, run.seed);
    battle.addPlayersFromRun();
    battle.addEnemy(enemyWithHp("cultist", 5));
    auto shielded = enemyWithHp("cultist", 10);
    shielded.block = 2;
    battle.addEnemy(shielded);
    battle.start();
    play(battle, "flex");
    play(battle, "flex");
    expect(battle.getPlayerBlock() == 3 && battle.enemies()[0].hp == 5,
           "Codex should trigger before Sigil");
    play(battle, "flex");
    expect(battle.enemies()[0].hp == 0 && battle.enemies()[1].hp == 7 &&
           battle.enemies()[1].block == 0, "Fixed damage hits all enemies and respects block");
    expect(run.local().money == 12 && run.local().hp == 53 && relicEvents(battle, "raider_badge", 0) == 1,
           "Sigil kill must reward its owner exactly once");
}

void testFallenOwner()
{
    RunState run;
    run.resetPlayers({"ironclad", "silent"}, 80, 123);
    const auto uid = run.local().uid;
    run.local().hp = 5;
    expect(run.grantRelicRewards({{uid, "pulse_gear"}, {uid, "watcher_statue"}})
           == RelicRewardResult::GRANTED, "Cannot grant turn relics");
    run.local().relics.front().counter = 1;

    Battle battle(run, run.seed);
    battle.addPlayersFromRun();
    battle.addEnemy(enemyWithHp("jaw_worm", 44)); // 首轮攻击固定指向玩家 0。
    battle.start();
    battle.endTurn();
    battle.endTurn();
    expect(run.local().hp == 0 && !battle.finished(), "Only the relic owner should fall");
    battle.endTurn();
    expect(run.local().relics.front().counter == 2 && relicEvents(battle, "pulse_gear", 0) == 0 &&
           relicEvents(battle, "watcher_statue", 0) == 1, "Downed player consumed a turn trigger");
}

void testStarterGrants()
{
    auto& game = GameManager::getInstance();
    game.startNewRunMulti(123, {"ironclad", "ironclad"});
    const auto& run = game.getRunState();
    expect(run.players.size() == 2 && run.players[0].hasRelic("ember_amulet") &&
           run.players[1].hasRelic("ember_amulet"), "Both slots should receive their starter in multiplayer");
    expect(run.allOwnedRelicIds() == std::vector<RelicId>{"ember_amulet"},
           "Shared starter IDs should occur once in the team inventory");

    expect(game.startRunWithCharacterIds(123, {"silent", "silent"}), "Character selection should start a run");
    expect(run.players[0].hasRelic("shadow_watch") && run.players[1].hasRelic("shadow_watch"),
           "Character selection should also grant both starters");
    game.returnToMenu();
}

void testRewardRules()
{
    RunState run;
    run.resetPlayers({"ironclad", "ironclad"}, 80, 123);
    const auto first = run.players[0].uid;
    const auto second = run.players[1].uid;

    expect(run.grantRelicRewards({{first, "ember_amulet"}, {first, "ember_amulet"}}) ==
               RelicRewardResult::DUPLICATE_IN_BATCH, "A player cannot receive two copies in the same batch");
    expect(run.grantRelicRewards({{first, "fire_lantern"}, {second, "fire_lantern"}}) ==
               RelicRewardResult::DUPLICATE_IN_BATCH, "A non-starter is unique across a reward batch");
    expect(run.grantRelicRewards({{first, "shattered_core"}, {second, "missing"}}) ==
               RelicRewardResult::UNKNOWN_RELIC, "A malformed reward should reject the batch");
    expect(run.grantRelicRewards({{999, "fire_lantern"}}) ==
               RelicRewardResult::UNKNOWN_PLAYER, "An unknown UID should reject the batch");
    expect(run.allOwnedRelicIds().empty() && run.players[0].maxHp == 80,
           "Rejected batches must not grant relics or apply pickup effects");

    expect(run.grantRelicRewards({{second, "ember_amulet"}}) == RelicRewardResult::GRANTED &&
           run.grantRelicRewards({{first, "ember_amulet"}, {first, "fire_lantern"}}) ==
               RelicRewardResult::GRANTED, "A teammate may receive an already-owned starter");
    expect(run.grantRelicRewards({{first, "ember_amulet"}}) == RelicRewardResult::ALREADY_OWNED,
           "A player cannot receive a second starter copy");
    expect(run.grantRelicRewards({{second, "fire_lantern"}}) == RelicRewardResult::ALREADY_OWNED,
           "A non-starter remains team-unique in later batches");
    expect(run.grantRelicRewards({{second, "resonance_codex"}}) == RelicRewardResult::GRANTED &&
           run.allOwnedRelicIds() == std::vector<RelicId>{"ember_amulet", "fire_lantern", "resonance_codex"},
           "The team list should preserve player and inventory order");
}

void testPickupAndEnergyCap()
{
    RunState run;
    run.reset("ironclad", 80, 123);
    const auto uid = run.local().uid;
    expect(run.grantRelicRewards({{uid, "shattered_core"}}) == RelicRewardResult::GRANTED,
           "Shattered Core should be awarded");
    expect(run.local().maxHp == 74 && run.local().hp == 74, "Pickup should lower and clamp maximum HP once");
    expect(run.grantRelicRewards({{uid, "shattered_core"}}) == RelicRewardResult::ALREADY_OWNED &&
           run.local().maxHp == 74, "A repeated grant must not reapply the pickup");
    Battle battle(run, run.seed);
    battle.addPlayersFromRun();
    battle.addEnemy(enemyWithHp("cultist", 30));
    battle.start();
    const auto* character = CharacterDatabase::instance().find("ironclad");
    expect(character && battle.activeCharacter().name == character->name &&
           battle.activeCharacter().maxEnergy == character->energy + 1 &&
           battle.getEnergy() == character->energy + 1, "The battle energy cap should include Shattered Core");
}

void testOpeningRelics()
{
    RunState run;
    run.resetPlayers({"ironclad", "silent"}, 80, 123);
    expect(run.grantRelicRewards({{run.players[0].uid, "journey_badge"},
                                  {run.players[0].uid, "spire_shard_shield"},
                                  {run.players[1].uid, "shadow_watch"}}) == RelicRewardResult::GRANTED,
           "Opening relics should be awarded");
    setDeck(run.players[1], {"defend", "defend", "defend", "defend", "defend", "defend", "defend"});
    Battle battle(run, run.seed);
    battle.addPlayersFromRun();
    battle.addEnemy(enemyWithHp("cultist", 30));
    battle.start();
    expect(battle.getPlayerBlock() == 12 && relicEvents(battle, "journey_badge", 0) == 1 &&
           relicEvents(battle, "spire_shard_shield", 0) == 1,
           "Battle-start block and first-turn block should both survive turn initialization");
    battle.endTurn();
    expect(battle.handCountOf(1) == 7 && relicEvents(battle, "shadow_watch", 1) == 1,
           "The second player should draw two extra cards on their own first turn");
    battle.endTurn();
    expect(battle.getTurn() == 2 && relicEvents(battle, "spire_shard_shield", 0) == 1,
           "First-turn effects should not fire on later turns");
}

void testLanternAndDeliveredCard()
{
    RunState run;
    run.resetPlayers({"ironclad", "ironclad"}, 80, 123);
    expect(run.grantRelicRewards({{run.players[0].uid, "fire_lantern"}}) == RelicRewardResult::GRANTED,
           "Fire Lantern should be awarded");
    setDeck(run.players[0], {"defend", "defend", "glass_orb"});

    Battle firstBattle(run, run.seed);
    firstBattle.addPlayersFromRun();
    firstBattle.addEnemy(enemyWithHp("cultist", 30));
    firstBattle.start();
    play(firstBattle, "defend");
    expect(run.players[0].relics.front().counter == 1 &&
           relicEvents(firstBattle, "fire_lantern", 0) == 0, "Partial counts should be visible before triggering");

    Battle nextBattle(run, run.seed);
    nextBattle.addPlayersFromRun();
    nextBattle.addEnemy(enemyWithHp("cultist", 30));
    nextBattle.start();
    play(nextBattle, "defend");
    expect(run.players[0].relics.front().counter == 2, "The count should carry into the next battle");
    play(nextBattle, "glass_orb", 0);
    expect(nextBattle.handCountOf(1) == 1 && run.players[0].relics.front().counter == 0 &&
           relicEvents(nextBattle, "fire_lantern", 0) == 1, "A delivered card should trigger the threshold once");
    expect(nextBattle.characterAt(1).energy == 3, "A teammate should receive the bonus on their turn");
    nextBattle.endTurn();
    expect(nextBattle.activeIndex() == 1 && nextBattle.getEnergy() == 4,
           "Pending energy should be applied after the teammate's energy reset");
    nextBattle.endTurn();
    nextBattle.endTurn();
    expect(nextBattle.activeIndex() == 1 && nextBattle.getEnergy() == 3,
           "The pending energy should be consumed only once");
}

void testTeamBlock()
{
    RunState run;
    run.resetPlayers({"ironclad", "ironclad"}, 80, 123);
    expect(run.grantRelicRewards({{run.players[0].uid, "resonance_codex"}}) == RelicRewardResult::GRANTED,
           "Resonance Codex should be awarded");
    setDeck(run.players[0], {"strike", "defend", "defend"});
    Battle battle(run, run.seed);
    battle.addPlayersFromRun();
    battle.addEnemy(enemyWithHp("cultist", 48));
    battle.start();
    play(battle, "strike", 0);
    expect(run.players[0].relics.front().counter == 0, "Attacks must not count toward a skill threshold");
    play(battle, "defend");
    expect(run.players[0].relics.front().counter == 1 && battle.characterAt(1).block == 0,
           "The first skill should advance the counter without granting team block");
    const int blockBefore = battle.getPlayerBlock();
    play(battle, "defend");
    expect(battle.getPlayerBlock() == 2 * blockBefore + 3 && battle.characterAt(1).block == 3 &&
           relicEvents(battle, "resonance_codex", 0) == 1, "Both players should receive three bonus block");
}

void testFixedRetaliation()
{
    for (int enemyHp : {4, 5}) {
        RunState run;
        run.reset("ironclad", 80, 123);
        expect(run.grantRelicRewards({{run.local().uid, "soul_thorns"}}) == RelicRewardResult::GRANTED,
               "Soul Thorns should be awarded");
        auto enemy = enemyWithHp("louse", enemyHp);
        enemy.vulnerable = 1;
        Battle battle(run, run.seed);
        battle.addPlayersFromRun();
        battle.addEnemy(enemy);
        battle.start();
        battle.endTurn();
        const int hits = enemyHp == 4 ? 1 : 2;
        expect(run.local().hp == 80 - 5 * hits && relicEvents(battle, "soul_thorns", 0) == hits,
               "Retaliation should ignore vulnerability and cancel further hits once the attacker dies");
        expect(battle.getPhase() == Phase::VICTORY && battle.getTurn() == 1 && battle.hand().empty(),
               "Winning in the enemy phase must not start another turn");
    }
}

void testVictoryHealing()
{
    RunState run;
    run.resetPlayers({"ironclad", "ironclad"}, 80, 123);
    run.players[0].hp = 4;
    const auto owner = run.players[0].uid;
    expect(run.grantRelicRewards({{owner, "ember_amulet"}, {owner, "soul_thorns"}, {owner, "raider_badge"}}) ==
               RelicRewardResult::GRANTED, "Victory and kill relics should be awarded");
    Battle battle(run, run.seed);
    battle.addPlayersFromRun();
    battle.addEnemy(enemyWithHp("jaw_worm", 4));
    battle.start();
    battle.endTurn();
    battle.endTurn();
    expect(battle.getPhase() == Phase::VICTORY && run.players[0].hp == 7 && run.players[0].money == 12,
           "Lethal retaliation should credit the owner, then victory should revive and heal them");
    battle.endTurn();
    expect(relicEvents(battle, "ember_amulet", 0) == 1 && relicEvents(battle, "raider_badge", 0) == 1,
           "Kill and victory relics should trigger once for the resolved kill");

    RunState solo;
    solo.reset("ironclad", 80, 123);
    solo.local().hp = 40;
    expect(solo.grantRelicRewards({{solo.local().uid, "ember_amulet"}, {solo.local().uid, "raider_badge"}}) ==
               RelicRewardResult::GRANTED, "Victory relics should also work in single player");
    setDeck(solo.local(), {"strike"});
    Battle normalKill(solo, solo.seed);
    normalKill.addPlayersFromRun();
    normalKill.addEnemy(enemyWithHp("cultist", 5));
    normalKill.start();
    play(normalKill, "strike", 0);
    expect(solo.local().hp == 49 && solo.local().money == 12,
           "Normal kills should apply both kill and victory healing before writing back HP");
}

} // namespace

int main(int argc, char** argv)
{
    if (argc > 1) cocos2d::FileUtils::getInstance()->addSearchPath(argv[1], true);
    expect(RelicDatabase::instance().load("data/relics/index.json"), "Could not load relic definitions");
    expect(CardDatabase::instance().load("data/cards/index.json"), "Could not load card definitions");
    expect(CharacterDatabase::instance().load("data/characters/index.json"), "Could not load character definitions");
    expect(EnemyDatabase::instance().load("data/enemies/index.json"), "Could not load enemy definitions");

    testInvalidDefinitions();
    testDatabase();
    testPulseGear();
    testBloodPendant();
    testGauntletAndLantern();
    testTeamHornAndStatue();
    testPrism();
    testSigilKills();
    testFallenOwner();
    testStarterGrants();
    testRewardRules();
    testPickupAndEnergyCap();
    testOpeningRelics();
    testLanternAndDeliveredCard();
    testTeamBlock();
    testFixedRetaliation();
    testVictoryHealing();
    std::cout << "Relic database, reward, and battle tests passed\n";
}
