#include <cassert>
#include <fstream>
#include <iostream>
#include "audio/adpcm.hpp"
#include "game/types.hpp"
#include "game/catalog.hpp"
#include "game/card_summary.hpp"
#include "game/i18n.hpp"
#include "game/mods.hpp"
#include "game/decode.hpp"
#include "game/recording.hpp"
#include "game/rules_engine.hpp"
#include "game/battle_director.hpp"
#include "gfx/image_decode.hpp"
#include "net/config.hpp"
#include "net/read_file.hpp"

using namespace gf;

static nlohmann::json loadJsonFile(const std::string& path) {
    std::ifstream f(path);
    assert(f.is_open());
    nlohmann::json j;
    f >> j;
    return j;
}

/** Whoever does not answer is reported, until the battle goes on. */
static void testTurnTimeout() {
    nlohmann::json texts;
    std::ifstream("assets/i18n/en.json") >> texts;
    ItemCatalog catalog;
    catalog.loadFromJson(texts["items"]);
    const auto player = [](int id, const char* user) { return nlohmann::json{{"id", id}, {"userId", user}, {"name", user}, {"hp", 40}, {"mp", 10}, {"cp", 20}, {"items", nlohmann::json::array()}}; };
    nlohmann::json game = {{"players", {player(1, "a"), player(2, "b")}}, {"gf", 3}, {"attackTurnPlayerId", 1}, {"updateCount", 7}, {"events", nlohmann::json::array()}};
    const auto reports = [&](const char* user, bool hasLimit, float seconds) {
        BattleSession session(catalog, Rules::forMode("duel"), user, true, hasLimit);
        session.receive(decodeGameState(game));
        int count = 0;
        for (float ms = 0; ms < seconds * 1000; ms += 10) {
            session.update(10);
            count += session.takeTimeoutReport();
        }
        assert(session.isOutOfTime() == (hasLimit && user == std::string("a") && seconds > 15));
        return count;
    };
    assert(reports("b", true, 17) == 0);
    assert(reports("b", true, 19) == 1);
    assert(reports("b", true, 25) == 2);
    assert(reports("b", false, 100) == 0);
    assert(reports("a", true, 100) == 0);
    assert(reports("somebody who watches", true, 100) == 0);
    assert(Rules::forMode("duel").with({{"turnSeconds", 5}, {"maxItems", 40}}).turnSeconds == 5);
    assert(Rules::forMode("duel").with(nullptr).turnSeconds == 15);
}

/** Modes only show when the server has them, and rooms with unknown cards are recognized. */
static void testMods() {
    // The cards are not in the order of the alphabet, and the server counts them like this.
    const ServerMods mods = ServerMods::read(R"({
        "mods": [{"id": "open-melee", "name": "Open Melee"}, {"id": "storm", "name": "Storm"}, {"id": "moon-amulet"}],
        "cards": {
            "storm/thunder-rod": {"name": "Thunder Rod", "category": "weapons", "element": "thunder", "atk": 6, "ability": "stormShock", "giftRate": 3},
            "storm/lightning-jar": {"name": "Lightning Jar", "category": "gadgets", "targeted": true, "abilityValue": 8, "ability": "storm/lightning-jar"},
            "storm/boots": {"category": "sundries", "ability": "storm/boots"},
            "moon-amulet/moon-amulet": {"name": "Moon Amulet", "imageName": "moon-amulet", "category": "sundries", "abilityValue": 10, "price": 30, "giftRate": 1, "ability": "moon-amulet/moon-amulet"}},
        "categories": {"gadgets": {"base": "sundries", "mod": "storm"}, "broken": {"base": "nothing"}},
        "curses": {"static": {"color": "#3377dd", "mild": true, "mod": "storm"}},
        "elements": {"thunder": {"color": "#3377dd", "defendedBy": ["stone"], "mod": "storm"}, "void": {"color": "#000000", "defendedBy": [], "defends": ["fire"]}},
        "guardians": {"raijin": {"color": "#3377dd", "mod": "storm"}},
        "abilities": {"stormShock": {"mod": "storm", "passive": true}, "storm/lightning-jar": {"mod": "storm"}, "storm/boots": {"passive": true}, "moon-amulet/moon-amulet": {"base": "boostHP"}},
        "modes": {"open-melee": {"base": "private", "mod": "open-melee"}, "thunderstorm": {"base": "training", "mod": "storm"}},
        "setups": {"private": {"mods": [], "rules": {}, "hiddenCards": ["storm/thunder-rod"]}, "open-melee": {"mods": ["open-melee"], "rules": {"maxPlayers": 12}},
            "thunderstorm": {"mods": ["storm"], "patches": [{"key": "weapons/holy-sword", "fields": {"atk": 99, "category": "gadgets", "combinesWith": ["*"]}}]}},
        "locales": {"open-melee": {"en": {"modeNames": {"open-melee": "Open Melee", "duel": "Changed"}, "mod:open-melee": {"none": "No rooms yet"}},
            "ja": {"modeNames": {"open-melee": "公衆乱闘"}}},
            "storm": {"en": {"modeNames": {"thunderstorm": "Thunderstorm"}, "cards": {"storm/thunder-rod": "Rod", "weapons/holy-sword": "Sword"}, "abilities": {"storm/lightning-jar": "{{value}} damage"}}, "ja": {"cards": {"storm/thunder-rod": "雷"}}}}
    })");
    assert(mods.modes.size() == 1 && mods.modes[0].key == "open-melee" && mods.modes[0].base == "private");
    assert(Rules::forMode("open-melee").with(mods.setupOf("open-melee").rules).maxPlayers == 12);
    assert(mods.setupOf("unknown") == RoomSetup{});

    I18n i18n;
    const auto en = loadJsonFile("assets/i18n/en.json"), ja = loadJsonFile("assets/i18n/ja.json");
    i18n.loadFromJson(en, ja);
    i18n.setLanguageKey("ja");
    const std::string duel = i18n.modeName("duel");
    assert(i18n.modeName("open-melee") == "open-melee");
    i18n.setMods(mods.locales, mods.ids);
    assert(i18n.modeName("open-melee") == "公衆乱闘");
    assert(i18n.text("mod:open-melee", "none") == "No rooms yet"); // not translated
    assert(i18n.modeName("duel") == duel && i18n.cardNames().empty());
    i18n.setModsOn({"open-melee"});
    assert(i18n.modeName("duel") == "Changed");
    i18n.setModsOn({"storm"});
    assert(i18n.modeName("duel") == duel && i18n.cardNames().at("storm/thunder-rod") == "雷" && i18n.cardNames().at("weapons/holy-sword") == "Sword");

    setAddedContent(mods.content);
    assert(mods.content.categories.size() == 1 && mods.content.curses[0].color == 0xFFDD7733);
    ItemCatalog catalog;
    catalog.loadFromJson(en["items"]);
    const int originals = static_cast<int>(catalog.size());
    const auto sword = *catalog.findByKey("weapons/holy-sword");
    const int gifts = catalog.totalGiftRate();
    catalog.addCards(mods.cards);
    catalog.addCards(mods.cards); // again, when the server starts anew
    assert(static_cast<int>(catalog.size()) == originals + 4 && catalog.totalGiftRate() == gifts + 4);
    catalog.apply(mods.setupOf("private"));
    assert(catalog.totalGiftRate() == gifts + 1 && catalog.findByKey("storm/thunder-rod")->isHidden);
    catalog.apply(mods.setupOf("thunderstorm"), i18n.cardNames());
    const auto& rod = catalog.requireModel(originals + 1);
    const auto& jar = catalog.requireModel(originals + 2);
    const auto& boots = catalog.requireModel(originals + 3);
    const auto& amulet = catalog.requireModel(originals + 4);
    assert(rod.name == "雷" && rod.element == "thunder" && rod.imageKey() == "items/weapons/thunder-rod" && !rod.isHidden && !rod.defendsAgainst);
    assert(jar.category == "sundries" && jar.imageKey() == "items/gadgets/lightning-jar" && jar.isDirectTargetCommand() && jar.isItemTargetingCommand());
    assert(!boots.isItemTargetingCommand() && rod.isItemTargetingCommand());
    assert(amulet.isForTheDead() && amulet.ability == "boostHP" && amulet.effect == "moon-amulet/moon-amulet" && amulet.isItemTargetingCommand() && !amulet.isDirectTargetCommand());
    const auto& changed = catalog.requireModel(sword.id);
    assert(changed.attack == 99 && changed.name == "Sword" && changed.category == "sundries" && changed.group == "gadgets" && changed.key == sword.key);
    assert(summarizeItem(jar, i18n).markup == "8 damage");
    catalog.apply({});
    assert(catalog.requireModel(sword.id).attack == sword.attack && catalog.requireModel(sword.id).category == "weapons" && catalog.requireModel(sword.id).group.empty());

    // Pictures that the game already has
    ItemDefinition dagger;
    dagger.imageName = "/images/items/weapons/flash-dagger.webp";
    assert(dagger.imageKey() == "items/weapons/flash-dagger");
    dagger.imageName = "/flash/a.png";
    assert(dagger.imageKey() == "/flash/a.png");

    // Elements, curses and lists of cards
    ItemDefinition stone, fire, hole, plain;
    stone.element = "stone"; fire.element = "fire"; hole.element = "void";
    assert(stone.matchesCommandElement("thunder") && !fire.matchesCommandElement("thunder") && !plain.matchesCommandElement("thunder"));
    assert(!stone.matchesCommandElement("void") && hole.matchesCommandElement("fire") && !hole.matchesCommandElement("water"));
    assert(isMildCurse("static") && isMildCurse("fog") && !isMildCurse("hell") && elementColorRGBA("thunder") == 0xFFDD7733);
    assert(listsCard({"*"}, rod) == true && listsCard({"storm/*"}, rod) == true && listsCard({"weapons/*", "!storm/thunder-rod"}, rod) == false);
    assert(!listsCard({"miracles/*"}, rod) && listsCard({"gadgets/*"}, jar) == true && listsCard({"sundries/*"}, jar) == true && !listsCard({}, jar));

    const auto isPlayed = [&](std::vector<std::string> partners) {
        ItemDefinition a = sword, b = sword, c = sword;
        b.key = "storm/other";
        c.combinesWith = std::move(partners);
        return canApplyCommand({&a, &b}, c, {});
    };
    assert(!isPlayed({}) && isPlayed({"storm/*"}) && isPlayed({"*"}) && !isPlayed({"weapons/holy-sword", "!storm/*"}));
    ItemDefinition shield;
    shield.category = "armor";
    shield.defense = 5;
    const auto stops = [&] {
        CommandSelectionContext context;
        context.mode = CommandMode::Defense;
        context.incomingAttack = IncomingAttackContext{{&sword}, true};
        return canApplyCommand({}, shield, context);
    };
    shield.element = "fire";
    const bool isUsual = stops();
    shield.defendsAgainst.emplace();
    assert(!stops()); // an empty list is no attack at all
    shield.defendsAgainst = {"weapons/*"};
    assert(stops());
    shield.defendsAgainst.reset();
    assert(stops() == isUsual);
    setAddedContent({});

    const auto room = [](const char* text) { return decodeLobbyState(nlohmann::json::parse(text)).setup; };
    assert(!room("{}") && !room(R"({"setup": 1})"));
    assert(mods.knows(*room(R"({"setup": {"mods": ["storm"], "hiddenCards": ["storm/boots", "weapons/anything"]}})")));
    assert(!mods.knows(*room(R"({"setup": {"mods": ["new"]}})")) && !mods.knows(*room(R"({"setup": {"hiddenCards": ["storm/new"]}})")));

    // Servers without mods, godfield.net, and answers that are something else
    for (const char* text : {"", "null", "[]", "{}", "<html>", R"({"modes": []})", R"({"modes": {"open-melee": 1}, "setups": [1], "mods": {}, "cards": {"a": 2}, "curses": {"b": 3}, "locales": 1})", R"({"modes": {"open-melee": {"base": "duel"}}, "setups": {"duel": {"patches": [1, {}], "mods": 1}}})"}) {
        const ServerMods other = ServerMods::read(text);
        assert(other.modes.empty());
        catalog.addCards(other.cards);
        catalog.apply(other.setupOf("duel"));
    }

    const auto rooms = OpenRoom::readAll(nlohmann::json::parse(R"({"rooms": [
        {"id": "a", "name": "Fun", "users": 3, "state": "waiting", "gf": 0, "limit": 100, "players": [{"team": 2, "dead": false}], "places": 9},
        {"id": "b", "name": "Fun 2", "users": 1, "state": "closed", "gf": 0, "limit": null, "players": [], "places": 9}, {"name": "no id"}, 7]})"));
    assert(rooms.size() == 2 && rooms[0].tiebreakGF == 100 && rooms[0].players[0].team == 2 && rooms[1].state == OpenRoom::Closed && !rooms[1].tiebreakGF);
    assert(OpenRoom::readAll(nullptr).empty());
    assert(OpenRoom::freeName("Fun", rooms, 20) == "Fun 3" && OpenRoom::freeName("New", rooms, 20) == "New");
    assert(OpenRoom::freeName("Fun with a long name", {OpenRoom{"c", "Fun with a long name"}}, 20) == "Fun with a long na 2");
    assert(firstLetters("公衆乱闘", 2) == "公衆" && firstLetters("ab", 5) == "ab" && firstLetters("ab", 0).empty());
}

/** Left half red, right half blue and clear in its upper part, twice as wide as high. */
static void testImages() {
    for (const char* name : {"lossless.webp", "lossy.webp", "plain.png", "plain.jpg"}) {
        const std::string data = readFile(std::string("tests/pictures/") + name);
        const auto pixels = decodeImage(data, 16, 16);
        assert(pixels && pixels->bytes.size() == 16 * 16 * 4);
        const auto at = [&](int x, int y) { return &pixels->bytes[(y * 16 + x) * 4]; };
        const bool isClear = std::string(name) != "plain.jpg";
        assert(at(2, 6)[0] > 220 && at(2, 6)[2] < 30 && at(2, 6)[3] == 255);
        assert(at(13, 10)[2] > 220 && at(13, 10)[0] < 30 && at(13, 10)[3] == 255);
        assert(at(8, 1)[3] == 0 && at(8, 14)[3] == 0); // around it
        assert(!isClear || at(13, 5)[3] < 10);
        // Anything can come from a server.
        for (size_t length = 0; length < data.size(); length += 7) decodeImage(data.substr(0, length), 16, 16);
        for (size_t i = 0; i < data.size(); ++i) {
            std::string broken = data;
            broken[i] = static_cast<char>(broken[i] ^ 0x5A);
            decodeImage(broken, 16, 16);
        }
    }
    assert(!decodeImage("", 16, 16) && !decodeImage("<html>", 16, 16));
}

/** The sounds unpack to the end, and files that are none do no harm. */
static void testSounds() {
    const std::string file = readFile("assets/audio/die.wav");
    const auto samples = unpackSound(file);
    assert(samples.size() > 48000 && samples.size() < 480000);
    int loudest = 0;
    for (const int sample : samples) loudest = std::max(loudest, std::abs(sample));
    assert(loudest > 3000);
    for (size_t size = 0; size < 3000; size += 7) unpackSound(file.substr(0, size));
    assert(unpackSound("").empty() && unpackSound(std::string(200, 'x')).empty());
}

int main() {
    testImages();
    testSounds();
    testTurnTimeout();
    testMods();
    std::cout << "1. Loading assets/i18n/en.json & ja.json...\n";
    auto enJson = loadJsonFile("assets/i18n/en.json");
    auto jaJson = loadJsonFile("assets/i18n/ja.json");

    ItemCatalog catalog;
    catalog.loadFromJson(enJson["items"]);
    assert(catalog.size() >= 290);
    assert(catalog.requireModel(1).ability == "discard");
    assert(catalog.requireModel(2).ability == "sacrifice");

    I18n i18n;
    assert(i18n.loadFromJson(enJson, jaJson));
    assert(!i18n.game("pray").empty());
    assert(i18n.modeName("duel").size() > 0);

    std::cout << "1b. Testing the words on cards...\n";
    I18n english;
    assert(english.loadFromJson(enJson, enJson));
    assert(english.formatAttackSummary(20, 25) == "25%ATK20");
    assert(english.formatAttackSummary(4, 0, true) == "+ATK4");
    for (const auto& item : catalog.models()) {
        const ItemSummary words = summarizeItem(item, english);
        for (const std::string* text : {&words.primary, &words.secondary, &words.markup}) {
            assert(text->find("{{") == std::string::npos);
        }
    }
    ItemDefinition ring;
    ring.category = "sundries";
    ring.ability = "counterAtk";
    ring.hitRate = 50;
    assert(summarizeItem(ring, english).primary == "Counterattack");
    assert(summarizeItem(ring, english).secondary == "50%ATK{damage}");
    ItemDisplay hit;
    hit.damage = 7;
    assert(summarizeItem(ring, english, hit).primary == "50%ATK7");

    std::cout << "2. Testing Firestore REST decoding...\n";
    nlohmann::json fsDoc = {
        {"updateTime", "2026-12-27T00:00:00Z"},
        {"fields", {
            {"isLocked", {{"booleanValue", true}}},
            {"tiebreakGF", {{"integerValue", "40"}}},
            {"users", {{"arrayValue", {{"values", {
                {{"mapValue", {{"fields", {
                    {"id", {{"stringValue", "uid1"}}},
                    {"name", {{"stringValue", "Alice"}}}
                }}}}}
            }}}}}}
        }}
    };
    auto decoded = decodeFirestoreDocument(fsDoc);
    auto lobby = decodeLobbyState(decoded);
    assert(lobby.isLocked == true);
    assert(lobby.tiebreakGF == 40);
    assert(lobby.users.size() == 1);
    assert(lobby.users[0].userId == "uid1");
    assert(lobby.users[0].displayName == "Alice");

    std::cout << "3. Testing calculations, validation, and element matching...\n";
    assert(combineElements("fire", "fire") == "fire");
    assert(combineElements("fire", "light") == "fire");
    assert(combineElements("fire", "water") == "");
    assert(combineElements("fire", "darkness") == "");

    // Find a fire weapon and a water armor
    const ItemDefinition* fireSword = nullptr;
    const ItemDefinition* waterShield = nullptr;
    const ItemDefinition* woodShield = nullptr;
    for (const auto& m : catalog.models()) {
        if (!fireSword && m.category == "weapons" && m.element == "fire" && m.attack > 0) fireSword = &m;
        if (!waterShield && m.category == "armor" && m.element == "water" && m.defense > 0) waterShield = &m;
        if (!woodShield && m.category == "armor" && m.element == "wood" && m.defense > 0) woodShield = &m;
    }
    assert(fireSword && waterShield && woodShield);
    assert(waterShield->matchesCommandElement("fire") == true);
    assert(woodShield->matchesCommandElement("fire") == false);

    // Flash curse restricts defense to 1 card
    CommandSelectionContext defCtx;
    defCtx.mode = CommandMode::Defense;
    defCtx.hasFlashCurse = true;
    defCtx.incomingAttack = IncomingAttackContext{{fireSword}, true};
    assert(canApplyCommand({}, *waterShield, defCtx) == true);
    assert(canApplyCommand({waterShield}, *waterShield, defCtx) == false);

    // Command payload wire format
    auto wire = createCommandPayload({{10, 20}, std::nullopt, std::nullopt, 2, std::nullopt});
    assert(wire["itemIds"].size() == 2);
    assert(wire["targetPlayerId"] == 2);
    assert(!wire.contains("bought"));

    std::cout << "4. Testing BattleSession & Director replay...\n";
    Rules rules = Rules::defaults();
    BattleSession session(catalog, rules, "u1", false);

    nlohmann::json snap1 = {
        {"updateCount", 1},
        {"gf", 0},
        {"tiebreakGF", 40},
        {"attackTurnPlayerId", 1},
        {"isOver", false},
        {"players", {
            {{"id", 1}, {"userId", "u1"}, {"name", "Alice"}, {"team", 0}, {"hp", 40}, {"mp", 10}, {"cp", 20}},
            {{"id", 2}, {"userId", "u2"}, {"name", "Bob"}, {"team", 0}, {"hp", 40}, {"mp", 10}, {"cp", 20}}
        }},
        {"events", {
            {{"action", "startGame"}, {"itemCount", 2}},
            {{"action", "gift"}, {"playerId", 1}, {"item", {{"id", 101}, {"modelId", fireSword->id}, {"fakeModelId", 0}, {"used", false}}}},
            {{"action", "gift"}, {"playerId", 1}, {"item", {{"id", 102}, {"modelId", waterShield->id}, {"fakeModelId", 0}, {"used", false}}}},
            {{"action", "advanceGF"}, {"playerId", 1}}
        }}
    };
    session.receive(decodeGameState(snap1));
    for (int i = 0; i < 40; ++i) session.update(100.0f);
    assert(session.hasStarted());
    assert(!session.isPlaying());
    assert(session.isOwnTurn());
    assert(session.command().phase == CommandPhase::Attack);
    assert(session.hand().size() == 2);

    // Select fire sword and submit
    assert(session.canChooseHandCard(0) || session.canChooseHandCard(1));
    int swordIdx = (session.hand()[0].model == fireSword) ? 0 : 1;
    session.toggleHandCard(swordIdx);
    session.aimAt(2);
    std::string alert;
    auto cmd = session.buildSubmitCommand(alert);
    assert(cmd.has_value());
    assert((*cmd)["targetPlayerId"] == 2);

    // Snapshot 2: attack -> hit -> dealDamage -> addCurse -> die -> endGame
    nlohmann::json snap2 = {
        {"updateCount", 2},
        {"gf", 1},
        {"tiebreakGF", 40},
        {"attackTurnPlayerId", 1},
        {"isOver", true},
        {"players", {
            {{"id", 1}, {"userId", "u1"}, {"name", "Alice"}, {"team", 0}, {"hp", 40}, {"mp", 10}, {"cp", 20}},
            {{"id", 2}, {"userId", "u2"}, {"name", "Bob"}, {"team", 0}, {"hp", 0}, {"mp", 10}, {"cp", 20}, {"dead", true}}
        }},
        {"events", {
            {{"action", "useAttackItems"}, {"items", {{{"id", 101}, {"modelId", fireSword->id}, {"fakeModelId", 0}, {"used", false}}}}},
            {{"action", "setTargetPlayer"}, {"playerId", 2}},
            {{"action", "hit"}, {"playerId", 2}},
            {{"action", "dealDamage"}, {"playerId", 2}, {"damage", 40}},
            {{"action", "addCurse"}, {"curse", "cold"}},
            {{"action", "die"}, {"playerId", 2}},
            {{"action", "endGame"}}
        }}
    };
    session.receive(decodeGameState(snap2));
    for (int i = 0; i < 120; ++i) session.update(100.0f);
    assert(session.isOver());
    assert(session.findFighter(2)->dead == true);
    assert(session.findFighter(2)->stats.hp == 0);
    assert(session.findFighter(2)->hasCurse("cold"));

    std::cout << "5. Testing AppConfig & AccountStore...\n";
    AppConfig cfg;
    cfg.trainingPlayers = 5;
    cfg.playerName = "Tester";
    cfg.serverProfile = "dogfield";
    cfg.dogfieldUrl = "http://127.0.0.1:8787";
    // Saving writes over the old file, which may be longer.
    gf::AppConfig longer = cfg;
    longer.roomPassword = std::string(6000, 'x');
    longer.save("/tmp/gf_test_cfg.json");
    cfg.save("/tmp/gf_test_cfg.json");
    AppConfig cfg2;
    assert(cfg2.load("/tmp/gf_test_cfg.json"));
    assert(cfg2.playerName == "Tester");
    assert(cfg2.trainingPlayers == 5);
    assert(cfg2.dogfieldUrl == "http://127.0.0.1:8787");

    assert(!cfg2.canReturn());
    cfg2.lastMode = "training";
    cfg2.lastRoomId = "room";
    cfg2.lastServer = cfg2.activeServerKey();
    assert(cfg2.canReturn());
    cfg2.serverProfile = "official"; // where that room does not exist
    assert(!cfg2.canReturn());

    AccountStore accs;
    accs.set("official", SavedAccount{"uid_off", "", "ref_123"});
    accs.save("/tmp/gf_test_accs.json");
    AccountStore accs2;
    assert(accs2.load("/tmp/gf_test_accs.json"));
    assert(accs2.get("official")->refreshToken == "ref_123");

    std::cout << "6. Testing tournaments and lists of replays...\n";
    const auto doc = nlohmann::json::parse(R"({"users":[],"mods":{"replays":{"id":"r1"},"tournament":{
        "entrants":[{"name":"A","userId":"a"},{"name":"B","userId":"b"},{"name":"Bot"},{"name":"C","userId":"c"}],
        "rounds":[[{"players":[0,2],"wins":[1,0],"games":1,"startsAt":1798459200123,"ready":[0]},{"players":[1,3],"wins":[0,0],"games":0,"startsAt":1798459200123}],
                  [{"players":[null,null],"wins":[0,0],"games":0}]]}}})");
    const RoomState hub = decodeLobbyState(doc);
    assert(hub.replayId == "r1" && hub.cup && hub.cupHub.empty());
    Cup cup = *hub.cup;
    assert(cup.rounds[0][0].startsAt == 1798459200123LL);
    assert(cup.currentRound() == 0 && !cup.champion());
    assert(cup.waiting().size() == 1); // the other semi-final comes later
    assert(cup.waitingOf("a") && !cup.waitingOf("b") && !cup.playingOf("a"));
    assert(cup.isReady(cup.rounds[0][0], 0) && cup.isReady(cup.rounds[0][0], 2) && !cup.isReady(cup.rounds[0][1], 1));
    assert(cup.isContestant("a") && cup.isContestant("c") && !cup.isContestant("nobody") && !cup.isContestant(""));
    cup.rounds[0][0].isPlaying = true;
    assert(cup.playingOf("a") && !cup.waitingOf("a"));
    cup.rounds[0][0].isPlaying = false;
    cup.rounds[0][0].winner = 1;
    assert(!cup.isContestant("a") && cup.waitingOf("b"));
    cup.rounds[0][1].winner = 0;
    cup.rounds[1][0].players[0] = 2;
    cup.rounds[1][0].players[1] = 1;
    assert(cup.currentRound() == 1 && cup.waitingOf("b") && cup.isContestant("b") && !cup.isContestant("c"));
    cup.rounds[1][0].winner = 1;
    assert(cup.currentRound() == -1 && cup.champion()->name == "B" && !cup.isContestant("b"));
    const auto gameRoom = decodeLobbyState(nlohmann::json::parse(R"({"mods":{"tournament":{"hub":"h","round":0,"match":1}}})"));
    assert(gameRoom.cupHub == "h" && !gameRoom.cup);
    for (const char* broken : {"{}", "[]", "null", R"({"entrants":[],"rounds":[]})", R"({"entrants":[],"rounds":[[]]})", R"({"entrants":[{}],"rounds":[[{"players":[7,-3],"wins":["x"],"winner":9}]]})"}) {
        const auto read = Cup::read(nlohmann::json::parse(broken));
        assert(!read || (read->rounds[0][0].players[0] == -1 && read->rounds[0][0].winner == -1));
    }

    const auto rows = ReplaySummary::readAll(nlohmann::json::parse(R"({"replays":[{"id":"x","mode":"duel","endedAt":"2026-12-31T23:30:00.000Z","gf":12,"seat":2,"players":[{"name":"A"},{"name":"B","won":true,"isBot":true,"team":3}]},{"id":""},7],"hasMore":true})"));
    assert(rows.size() == 1 && rows[0].seat == 2 && rows[0].players[1].hasWon && rows[0].players[1].team == 3);
    assert(dateText(rows[0].endedAt, 0) == "2026-12-31 23:30");
    assert(dateText(rows[0].endedAt, 3600) == "2027-01-01 00:30");
    assert(dateText("2028-03-01T00:10:00Z", -3600) == "2028-02-29 23:10");
    assert(dateText("2027-01-01T00:10:00Z", -5 * 3600) == "2026-12-31 19:10");
    assert(dateText("soon", 0) == "soon");

    std::cout << "ALL CORE TESTS PASSED!\n";
    return 0;
}
