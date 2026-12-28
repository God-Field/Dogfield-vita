#pragma once

#include "types.hpp"
#include "json.hpp"

namespace gf {

nlohmann::json decodeFirestoreValue(const nlohmann::json& val);
nlohmann::json decodeFirestoreDocument(const nlohmann::json& doc);

ItemSlot decodeItemSlot(const nlohmann::json& data);
AttackCommand decodeCommandPayload(const nlohmann::json& data);
PlayerStatus decodePlayerStatus(const nlohmann::json& data);
BattleEvent decodeBattleEvent(const nlohmann::json& data);
GameState decodeGameState(const nlohmann::json& data);
RoomSetup decodeRoomSetup(const nlohmann::json& data);
RoomState decodeLobbyState(const nlohmann::json& data);

} // namespace gf
