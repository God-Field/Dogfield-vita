#include "ui/texts.hpp"
#include <map>

namespace gf {

using Texts = std::map<std::string, std::string>;

// The first six are those that the web client adds, in its words.
static const std::map<std::string, Texts> LANGUAGES = {
    {"en", {{"credits", "Credits"}, {"modes", "Game Modes"}, {"cards", "Cards"}, {"rules", "Rules"}, {"players", "Players"}, {"other", "Other"},
        {"official", "Official Server"}, {"custom", "Custom Server"}, {"address", "Server Address"}, {"noAnswer", "The server does not answer"}, {"noAccount", "Could not sign in"},
        {"roomGone", "This room is gone"}, {"refused", "The server refused this"}, {"accountDeleted", "The account was deleted"}, {"saved", "Saved to {{file}}"}, {"notHere", "This server does not have it"}}},
    {"ja", {{"credits", "クレジット"}, {"modes", "ゲームモード"}, {"cards", "カード"}, {"rules", "ルール"}, {"players", "プレイヤー"}, {"other", "その他"},
        {"official", "公式サーバー"}, {"custom", "カスタムサーバー"}, {"address", "サーバーのアドレス"}, {"noAnswer", "サーバーに接続できません"}, {"noAccount", "サインインできませんでした"},
        {"roomGone", "この部屋はもうありません"}, {"refused", "サーバーに拒否されました"}, {"accountDeleted", "アカウントを削除しました"}, {"saved", "{{file}} に保存しました"}, {"notHere", "このサーバーにはありません"}}},
    {"es", {{"credits", "Créditos"}, {"modes", "Modos de juego"}, {"cards", "Cartas"}, {"rules", "Reglas"}, {"players", "Jugadores"}, {"other", "Otros"},
        {"official", "Servidor oficial"}, {"custom", "Servidor propio"}, {"address", "Dirección del servidor"}, {"noAnswer", "El servidor no responde"}, {"noAccount", "No se pudo iniciar sesión"},
        {"roomGone", "Esta sala ya no existe"}, {"refused", "El servidor lo rechazó"}, {"accountDeleted", "La cuenta fue eliminada"}, {"saved", "Guardado en {{file}}"}, {"notHere", "Este servidor no lo tiene"}}},
    {"fr", {{"credits", "Crédits"}, {"modes", "Modes de jeu"}, {"cards", "Cartes"}, {"rules", "Règles"}, {"players", "Joueurs"}, {"other", "Autres"},
        {"official", "Serveur officiel"}, {"custom", "Serveur personnalisé"}, {"address", "Adresse du serveur"}, {"noAnswer", "Le serveur ne répond pas"}, {"noAccount", "Connexion impossible"},
        {"roomGone", "Cette salle n'existe plus"}, {"refused", "Le serveur a refusé"}, {"accountDeleted", "Le compte a été supprimé"}, {"saved", "Enregistré dans {{file}}"}, {"notHere", "Ce serveur ne l'a pas"}}},
    {"ko", {{"credits", "크레딧"}, {"modes", "게임 모드"}, {"cards", "카드"}, {"rules", "규칙"}, {"players", "플레이어"}, {"other", "기타"},
        {"official", "공식 서버"}, {"custom", "사용자 서버"}, {"address", "서버 주소"}, {"noAnswer", "서버가 응답하지 않습니다"}, {"noAccount", "로그인할 수 없습니다"},
        {"roomGone", "이 방은 더 이상 없습니다"}, {"refused", "서버가 거부했습니다"}, {"accountDeleted", "계정을 삭제했습니다"}, {"saved", "{{file}}에 저장했습니다"}, {"notHere", "이 서버에는 없습니다"}}},
    {"pt", {{"credits", "Créditos"}, {"modes", "Modos de jogo"}, {"cards", "Cartas"}, {"rules", "Regras"}, {"players", "Jogadores"}, {"other", "Outros"},
        {"official", "Servidor oficial"}, {"custom", "Servidor próprio"}, {"address", "Endereço do servidor"}, {"noAnswer", "O servidor não responde"}, {"noAccount", "Não foi possível entrar"},
        {"roomGone", "Esta sala não existe mais"}, {"refused", "O servidor recusou"}, {"accountDeleted", "A conta foi excluída"}, {"saved", "Salvo em {{file}}"}, {"notHere", "Este servidor não tem isso"}}},
    {"ru", {{"credits", "Авторы"}, {"modes", "Режимы игры"}, {"cards", "Карты"}, {"rules", "Правила"}, {"players", "Игроки"}, {"other", "Другое"},
        {"official", "Официальный сервер"}, {"custom", "Свой сервер"}, {"address", "Адрес сервера"}, {"noAnswer", "Сервер не отвечает"}, {"noAccount", "Не удалось войти"},
        {"roomGone", "Этой комнаты больше нет"}, {"refused", "Сервер отказал"}, {"accountDeleted", "Аккаунт удалён"}, {"saved", "Сохранено в {{file}}"}, {"notHere", "На этом сервере этого нет"}}},
    {"tr", {{"credits", "Emeği Geçenler"}, {"modes", "Oyun Modları"}, {"cards", "Kartlar"}, {"rules", "Kurallar"}, {"players", "Oyuncular"}, {"other", "Diğer"},
        {"official", "Resmi Sunucu"}, {"custom", "Özel Sunucu"}, {"address", "Sunucu Adresi"}, {"noAnswer", "Sunucu yanıt vermiyor"}, {"noAccount", "Giriş yapılamadı"},
        {"roomGone", "Bu oda artık yok"}, {"refused", "Sunucu bunu reddetti"}, {"accountDeleted", "Hesap silindi"}, {"saved", "{{file}} olarak kaydedildi"}, {"notHere", "Bu sunucuda yok"}}},
    {"zh-hans", {{"credits", "制作人员"}, {"modes", "游戏模式"}, {"cards", "卡牌"}, {"rules", "规则"}, {"players", "玩家"}, {"other", "其他"},
        {"official", "官方服务器"}, {"custom", "自定义服务器"}, {"address", "服务器地址"}, {"noAnswer", "服务器没有响应"}, {"noAccount", "无法登录"},
        {"roomGone", "这个房间已不存在"}, {"refused", "服务器拒绝了请求"}, {"accountDeleted", "账号已删除"}, {"saved", "已保存到 {{file}}"}, {"notHere", "这个服务器没有"}}},
    {"zh-hant", {{"credits", "製作人員"}, {"modes", "遊戲模式"}, {"cards", "卡牌"}, {"rules", "規則"}, {"players", "玩家"}, {"other", "其他"},
        {"official", "官方伺服器"}, {"custom", "自訂伺服器"}, {"address", "伺服器位址"}, {"noAnswer", "伺服器沒有回應"}, {"noAccount", "無法登入"},
        {"roomGone", "這個房間已不存在"}, {"refused", "伺服器拒絕了請求"}, {"accountDeleted", "帳號已刪除"}, {"saved", "已儲存到 {{file}}"}, {"notHere", "這個伺服器沒有"}}},
};

std::string ownText(const std::string& language, const std::string& key) {
    const auto found = LANGUAGES.find(language);
    const Texts& texts = found == LANGUAGES.end() ? LANGUAGES.at("en") : found->second;
    const auto text = texts.find(key);
    return text == texts.end() ? key : text->second;
}

} // namespace gf
