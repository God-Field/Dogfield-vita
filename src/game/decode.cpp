#include "decode.hpp"
#include <cstdlib>

namespace gf {

nlohmann::json decodeFirestoreValue(const nlohmann::json& val) {
    if (!val.is_object()) return val;
    if (val.contains("nullValue")) return nullptr;
    if (val.contains("booleanValue")) return val["booleanValue"];
    if (val.contains("integerValue")) {
        const auto& iv = val["integerValue"];
        if (iv.is_string()) return std::stoll(iv.get<std::string>());
        return iv;
    }
    if (val.contains("doubleValue")) return val["doubleValue"];
    if (val.contains("timestampValue")) return val["timestampValue"];
    if (val.contains("stringValue")) return val["stringValue"];
    if (val.contains("bytesValue")) return val["bytesValue"];
    if (val.contains("referenceValue")) return val["referenceValue"];
    if (val.contains("geoPointValue")) return val["geoPointValue"];
    if (val.contains("arrayValue")) {
        nlohmann::json arr = nlohmann::json::array();
        const auto& av = val["arrayValue"];
        if (av.is_object() && av.contains("values") && av["values"].is_array()) {
            for (const auto& item : av["values"]) {
                arr.push_back(decodeFirestoreValue(item));
            }
        }
        return arr;
    }
    if (val.contains("mapValue")) {
        nlohmann::json obj = nlohmann::json::object();
        const auto& mv = val["mapValue"];
        if (mv.is_object() && mv.contains("fields") && mv["fields"].is_object()) {
            for (auto it = mv["fields"].begin(); it != mv["fields"].end(); ++it) {
                obj[it.key()] = decodeFirestoreValue(it.value());
            }
        }
        return obj;
    }
    return val;
}

nlohmann::json decodeFirestoreDocument(const nlohmann::json& doc) {
    nlohmann::json out = nlohmann::json::object();
    if (!doc.is_object()) return out;
    if (doc.contains("fields") && doc["fields"].is_object()) {
        for (auto it = doc["fields"].begin(); it != doc["fields"].end(); ++it) {
            out[it.key()] = decodeFirestoreValue(it.value());
        }
    }
    if (doc.contains("updateTime")) out["__documentUpdateTime"] = doc["updateTime"];
    if (doc.contains("createTime")) out["__createTime"] = doc["createTime"];
    return out;
}

static int jInt(const nlohmann::json& j, const char* key, int fallback = 0) {
    if (!j.is_object()) return fallback;
    auto it = j.find(key);
    if (it != j.end() && it->is_number_integer()) return it->get<int>();
    return fallback;
}

static std::optional<int> jOptInt(const nlohmann::json& j, const char* key) {
    if (!j.is_object()) return std::nullopt;
    auto it = j.find(key);
    if (it != j.end() && it->is_number_integer()) return it->get<int>();
    return std::nullopt;
}

static std::string jStr(const nlohmann::json& j, const char* key, const std::string& fallback = "") {
    if (!j.is_object()) return fallback;
    auto it = j.find(key);
    if (it != j.end() && it->is_string()) return it->get<std::string>();
    return fallback;
}

static bool jBool(const nlohmann::json& j, const char* key, bool fallback = false) {
    if (!j.is_object()) return fallback;
    auto it = j.find(key);
    if (it != j.end() && it->is_boolean()) return it->get<bool>();
    return fallback;
}

ItemSlot decodeItemSlot(const nlohmann::json& data) {
    ItemSlot slot;
    slot.id = jInt(data, "id");
    slot.modelId = jInt(data, "modelId");
    slot.fakeModelId = jInt(data, "fakeModelId");
    slot.used = jBool(data, "used");
    return slot;
}

AttackCommand decodeCommandPayload(const nlohmann::json& data) {
    AttackCommand cmd;
    cmd.playerId = jInt(data, "playerId");
    cmd.guardian = jStr(data, "guardian");
    if (data.is_object() && data.contains("itemModelIds") && data["itemModelIds"].is_array()) {
        for (const auto& id : data["itemModelIds"]) {
            if (id.is_number_integer()) cmd.itemModelIds.push_back(id.get<int>());
        }
    }
    cmd.attack = jInt(data, "atk");
    cmd.hitRate = jInt(data, "hitRate");
    cmd.mp = jInt(data, "mp");
    cmd.cp = jInt(data, "cp");
    cmd.targetPlayerId = jInt(data, "targetPlayerId");
    cmd.reversed = jBool(data, "reversed");
    cmd.buyingItemModelId = jInt(data, "buyingItemModelId");
    return cmd;
}

PlayerStatus decodePlayerStatus(const nlohmann::json& data) {
    PlayerStatus p;
    p.id = jInt(data, "id");
    p.userId = jStr(data, "userId");
    p.name = jStr(data, "name");
    p.alias = jStr(data, "alias");
    p.team = jInt(data, "team");
    if (data.is_object() && data.contains("isBot")) {
        p.isBot = jBool(data, "isBot");
    } else {
        p.isBot = jBool(data, "isAI");
    }
    p.hp = jInt(data, "hp");
    p.mp = jInt(data, "mp");
    p.cp = jInt(data, "cp");
    if (data.is_object() && data.contains("curses") && data["curses"].is_array()) {
        for (const auto& c : data["curses"]) {
            if (c.is_string()) p.curses.insert(c.get<std::string>());
        }
    }
    p.guardian = jStr(data, "guardian");
    p.confusionCount = jInt(data, "confusionCount");
    p.dead = jBool(data, "dead");
    if (data.is_object() && data.contains("items") && data["items"].is_array()) {
        for (const auto& it : data["items"]) {
            p.items.push_back(decodeItemSlot(it));
        }
    }
    p.rating = jInt(data, "rating");
    p.ratingGain = jInt(data, "ratingGain");
    return p;
}

BattleEvent decodeBattleEvent(const nlohmann::json& data) {
    BattleEvent ev;
    ev.raw = data;
    ev.action = jStr(data, "action");
    ev.playerId = jInt(data, "playerId");
    if (data.is_object() && data.contains("attack") && data["attack"].is_object()) {
        ev.attack = decodeCommandPayload(data["attack"]);
    }
    ev.damage = jInt(data, "damage");
    ev.hp = jInt(data, "hp");
    ev.mp = jInt(data, "mp");
    ev.cp = jInt(data, "cp");
    ev.curse = jStr(data, "curse");
    if (data.is_object() && data.contains("curses") && data["curses"].is_array()) {
        for (const auto& c : data["curses"]) {
            if (c.is_string()) ev.curses.push_back(c.get<std::string>());
        }
    }
    ev.guardian = jStr(data, "guardian");
    if (data.is_object() && data.contains("guardians") && data["guardians"].is_array()) {
        for (const auto& g : data["guardians"]) {
            ev.guardians.push_back(g.is_string() ? g.get<std::string>() : "");
        }
    }
    ev.itemModelId = jInt(data, "itemModelId");
    if (data.is_object() && data.contains("item") && data["item"].is_object()) {
        ev.item = decodeItemSlot(data["item"]);
    }
    if (data.is_object() && data.contains("items") && data["items"].is_array()) {
        for (const auto& it : data["items"]) {
            ev.items.push_back(decodeItemSlot(it));
        }
    }
    if (data.is_object() && data.contains("overflowItem") && data["overflowItem"].is_object()) {
        ev.overflowItem = decodeItemSlot(data["overflowItem"]);
    }
    ev.index = jInt(data, "index");
    ev.bought = jBool(data, "bought");
    ev.natural = jBool(data, "natural");
    return ev;
}

GameState decodeGameState(const nlohmann::json& data) {
    GameState gs;
    if (data.is_object() && data.contains("players") && data["players"].is_array()) {
        for (const auto& p : data["players"]) {
            gs.players.push_back(decodePlayerStatus(p));
        }
    }
    gs.gf = jInt(data, "gf");
    gs.tiebreakGF = jOptInt(data, "tiebreakGF");
    gs.attackTurnPlayerId = jInt(data, "attackTurnPlayerId");
    if (data.is_object() && data.contains("attacks") && data["attacks"].is_array() && !data["attacks"].empty()) {
        gs.attack = decodeCommandPayload(data["attacks"][0]);
    }
    gs.isOver = jBool(data, "isOver");
    if (data.is_object() && data.contains("events") && data["events"].is_array()) {
        for (const auto& e : data["events"]) {
            gs.events.push_back(decodeBattleEvent(e));
        }
    }
    gs.updateCount = jInt(data, "updateCount");
    return gs;
}

RoomSetup decodeRoomSetup(const nlohmann::json& data) {
    RoomSetup setup;
    if (!data.is_object()) return setup;
    if (data.contains("rules") && data["rules"].is_object()) setup.rules = data["rules"];
    if (data.contains("settings") && data["settings"].is_object()) setup.settings = data["settings"];
    const auto texts = [&](const char* key, auto take) {
        if (data.contains(key) && data[key].is_array()) for (const auto& text : data[key]) if (text.is_string()) take(text.get<std::string>());
    };
    texts("mods", [&](std::string id) { setup.mods.push_back(std::move(id)); });
    texts("hiddenCards", [&](std::string key) { setup.hiddenCards.insert(std::move(key)); });
    if (data.contains("patches") && data["patches"].is_array()) {
        for (const auto& patch : data["patches"]) {
            if (patch.is_object() && patch.contains("fields") && patch["fields"].is_object()) setup.patches.emplace_back(jStr(patch, "key"), patch["fields"]);
        }
    }
    return setup;
}

RoomState decodeLobbyState(const nlohmann::json& data) {
    RoomState rs;
    if (!data.is_object()) return rs;

    if (data.contains("users") && data["users"].is_array()) {
        for (const auto& u : data["users"]) {
            RoomUser ru;
            ru.userId = jStr(u, "id");
            ru.displayName = jStr(u, "name");
            ru.isAway = jBool(u, "away");
            rs.users.push_back(std::move(ru));
        }
    }
    rs.password = jStr(data, "password");
    rs.isLocked = jBool(data, "isLocked");
    if (data.contains("entries") && data["entries"].is_array()) {
        for (const auto& e : data["entries"]) {
            RoomPlayer rp;
            rp.userId = jStr(e, "userId");
            rp.team = jInt(e, "team");
            rs.entries.push_back(std::move(rp));
        }
    }
    rs.tiebreakGF = jOptInt(data, "tiebreakGF");
    if (data.contains("mods") && data["mods"].is_object()) {
        const auto& mods = data["mods"];
        if (const auto cup = mods.find("tournament"); cup != mods.end()) {
            rs.cup = Cup::read(*cup);
            rs.cupHub = jStr(*cup, "hub");
        }
        if (const auto replay = mods.find("replays"); replay != mods.end()) rs.replayId = jStr(*replay, "id");
    }
    if (data.contains("setup") && data["setup"].is_object()) rs.setup = decodeRoomSetup(data["setup"]);
    if (data.contains("game") && data["game"].is_object()) {
        rs.game = decodeGameState(data["game"]);
    }
    rs.teamsShuffled = jBool(data, "teamsShuffled");
    if (data.contains("droppedUserIds") && data["droppedUserIds"].is_array()) {
        for (const auto& d : data["droppedUserIds"]) {
            if (d.is_string()) rs.droppedUserIds.push_back(d.get<std::string>());
        }
    }
    return rs;
}

} // namespace gf
