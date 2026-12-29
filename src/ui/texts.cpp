#include "ui/texts.hpp"
#include <map>

namespace gf {

using Texts = std::map<std::string, std::string>;

// The first two are those that the web client adds, in its words.
static const std::map<std::string, Texts> LANGUAGES = {
    {"en", {{"credits", "Credits"}, {"modes", "Game Modes"},
        {"official", "Official Server"}, {"custom", "Custom Server"}, {"address", "Server Address"}, {"noAnswer", "The server does not answer"}, {"noAccount", "Could not sign in"},
        {"roomGone", "This room is gone"}, {"refused", "The server refused this"}, {"accountDeleted", "The account was deleted"}, {"saved", "Saved to {{file}}"}, {"notHere", "This server does not have it"},
        {"controls", "Controls"}, {"everywhere", "Everywhere"}, {"move", "Move"}, {"press", "Choose or press"}, {"back", "Back"}, {"scroll", "Scroll"}, {"mainButton", "Main button of the page"}, {"turnPage", "Turn the page"}, {"battle", "Battle"}, {"chooseCards", "Choose cards or a target"}, {"act", "Attack, defend or buy"}, {"changeTarget", "Change the target"}, {"takeBack", "Take the cards back, then leave"}, {"menu", "Menu"}, {"turns", "Previous or next turn"}, {"playPause", "Play or pause"}, {"speed", "Speed"}}},
    {"ja", {{"credits", "クレジット"}, {"modes", "ゲームモード"},
        {"official", "公式サーバー"}, {"custom", "カスタムサーバー"}, {"address", "サーバーのアドレス"}, {"noAnswer", "サーバーに接続できません"}, {"noAccount", "サインインできませんでした"},
        {"roomGone", "この部屋はもうありません"}, {"refused", "サーバーに拒否されました"}, {"accountDeleted", "アカウントを削除しました"}, {"saved", "{{file}} に保存しました"}, {"notHere", "このサーバーにはありません"},
        {"controls", "操作方法"}, {"everywhere", "共通"}, {"move", "移動"}, {"press", "選択・決定"}, {"back", "戻る"}, {"scroll", "スクロール"}, {"mainButton", "ページのメインボタン"}, {"turnPage", "ページをめくる"}, {"battle", "バトル"}, {"chooseCards", "カードや相手を選ぶ"}, {"act", "攻撃・防御・購入"}, {"changeTarget", "相手を変える"}, {"takeBack", "カードを戻す、次に退出"}, {"menu", "メニュー"}, {"turns", "前・次のターン"}, {"playPause", "再生・一時停止"}, {"speed", "速度"}}},
    {"es", {{"credits", "Créditos"}, {"modes", "Modos de juego"},
        {"official", "Servidor oficial"}, {"custom", "Servidor propio"}, {"address", "Dirección del servidor"}, {"noAnswer", "El servidor no responde"}, {"noAccount", "No se pudo iniciar sesión"},
        {"roomGone", "Esta sala ya no existe"}, {"refused", "El servidor lo rechazó"}, {"accountDeleted", "La cuenta fue eliminada"}, {"saved", "Guardado en {{file}}"}, {"notHere", "Este servidor no lo tiene"},
        {"controls", "Controles"}, {"everywhere", "En todas partes"}, {"move", "Mover"}, {"press", "Elegir o pulsar"}, {"back", "Volver"}, {"scroll", "Desplazar"}, {"mainButton", "Botón principal de la página"}, {"turnPage", "Pasar página"}, {"battle", "Batalla"}, {"chooseCards", "Elegir cartas u objetivo"}, {"act", "Atacar, defender o comprar"}, {"changeTarget", "Cambiar de objetivo"}, {"takeBack", "Devolver las cartas y luego salir"}, {"menu", "Menú"}, {"turns", "Turno anterior o siguiente"}, {"playPause", "Reproducir o pausar"}, {"speed", "Velocidad"}}},
    {"fr", {{"credits", "Crédits"}, {"modes", "Modes de jeu"},
        {"official", "Serveur officiel"}, {"custom", "Serveur personnalisé"}, {"address", "Adresse du serveur"}, {"noAnswer", "Le serveur ne répond pas"}, {"noAccount", "Connexion impossible"},
        {"roomGone", "Cette salle n'existe plus"}, {"refused", "Le serveur a refusé"}, {"accountDeleted", "Le compte a été supprimé"}, {"saved", "Enregistré dans {{file}}"}, {"notHere", "Ce serveur ne l'a pas"},
        {"controls", "Commandes"}, {"everywhere", "Partout"}, {"move", "Se déplacer"}, {"press", "Choisir ou appuyer"}, {"back", "Retour"}, {"scroll", "Défiler"}, {"mainButton", "Bouton principal de la page"}, {"turnPage", "Tourner la page"}, {"battle", "Combat"}, {"chooseCards", "Choisir des cartes ou une cible"}, {"act", "Attaquer, défendre ou acheter"}, {"changeTarget", "Changer de cible"}, {"takeBack", "Reprendre les cartes, puis quitter"}, {"menu", "Menu"}, {"turns", "Tour précédent ou suivant"}, {"playPause", "Lecture ou pause"}, {"speed", "Vitesse"}}},
    {"ko", {{"credits", "크레딧"}, {"modes", "게임 모드"},
        {"official", "공식 서버"}, {"custom", "사용자 서버"}, {"address", "서버 주소"}, {"noAnswer", "서버가 응답하지 않습니다"}, {"noAccount", "로그인할 수 없습니다"},
        {"roomGone", "이 방은 더 이상 없습니다"}, {"refused", "서버가 거부했습니다"}, {"accountDeleted", "계정을 삭제했습니다"}, {"saved", "{{file}}에 저장했습니다"}, {"notHere", "이 서버에는 없습니다"},
        {"controls", "조작법"}, {"everywhere", "공통"}, {"move", "이동"}, {"press", "선택 또는 누르기"}, {"back", "뒤로"}, {"scroll", "스크롤"}, {"mainButton", "페이지의 주요 버튼"}, {"turnPage", "페이지 넘기기"}, {"battle", "전투"}, {"chooseCards", "카드나 대상 선택"}, {"act", "공격, 방어 또는 구매"}, {"changeTarget", "대상 바꾸기"}, {"takeBack", "카드를 되돌린 뒤 나가기"}, {"menu", "메뉴"}, {"turns", "이전 또는 다음 턴"}, {"playPause", "재생 또는 일시정지"}, {"speed", "속도"}}},
    {"pt", {{"credits", "Créditos"}, {"modes", "Modos de jogo"},
        {"official", "Servidor oficial"}, {"custom", "Servidor próprio"}, {"address", "Endereço do servidor"}, {"noAnswer", "O servidor não responde"}, {"noAccount", "Não foi possível entrar"},
        {"roomGone", "Esta sala não existe mais"}, {"refused", "O servidor recusou"}, {"accountDeleted", "A conta foi excluída"}, {"saved", "Salvo em {{file}}"}, {"notHere", "Este servidor não tem isso"},
        {"controls", "Controles"}, {"everywhere", "Em todo lugar"}, {"move", "Mover"}, {"press", "Escolher ou apertar"}, {"back", "Voltar"}, {"scroll", "Rolar"}, {"mainButton", "Botão principal da página"}, {"turnPage", "Virar a página"}, {"battle", "Batalha"}, {"chooseCards", "Escolher cartas ou alvo"}, {"act", "Atacar, defender ou comprar"}, {"changeTarget", "Mudar o alvo"}, {"takeBack", "Devolver as cartas e depois sair"}, {"menu", "Menu"}, {"turns", "Turno anterior ou seguinte"}, {"playPause", "Reproduzir ou pausar"}, {"speed", "Velocidade"}}},
    {"ru", {{"credits", "Авторы"}, {"modes", "Режимы игры"},
        {"official", "Официальный сервер"}, {"custom", "Свой сервер"}, {"address", "Адрес сервера"}, {"noAnswer", "Сервер не отвечает"}, {"noAccount", "Не удалось войти"},
        {"roomGone", "Этой комнаты больше нет"}, {"refused", "Сервер отказал"}, {"accountDeleted", "Аккаунт удалён"}, {"saved", "Сохранено в {{file}}"}, {"notHere", "На этом сервере этого нет"},
        {"controls", "Управление"}, {"everywhere", "Везде"}, {"move", "Перемещение"}, {"press", "Выбрать или нажать"}, {"back", "Назад"}, {"scroll", "Прокрутка"}, {"mainButton", "Главная кнопка страницы"}, {"turnPage", "Листать страницы"}, {"battle", "Битва"}, {"chooseCards", "Выбрать карты или цель"}, {"act", "Атака, защита или покупка"}, {"changeTarget", "Сменить цель"}, {"takeBack", "Вернуть карты, затем выйти"}, {"menu", "Меню"}, {"turns", "Прошлый или следующий ход"}, {"playPause", "Пуск или пауза"}, {"speed", "Скорость"}}},
    {"tr", {{"credits", "Emeği Geçenler"}, {"modes", "Oyun Modları"},
        {"official", "Resmi Sunucu"}, {"custom", "Özel Sunucu"}, {"address", "Sunucu Adresi"}, {"noAnswer", "Sunucu yanıt vermiyor"}, {"noAccount", "Giriş yapılamadı"},
        {"roomGone", "Bu oda artık yok"}, {"refused", "Sunucu bunu reddetti"}, {"accountDeleted", "Hesap silindi"}, {"saved", "{{file}} olarak kaydedildi"}, {"notHere", "Bu sunucuda yok"},
        {"controls", "Kontroller"}, {"everywhere", "Her yerde"}, {"move", "Hareket"}, {"press", "Seç veya bas"}, {"back", "Geri"}, {"scroll", "Kaydır"}, {"mainButton", "Sayfanın ana düğmesi"}, {"turnPage", "Sayfayı çevir"}, {"battle", "Savaş"}, {"chooseCards", "Kart veya hedef seç"}, {"act", "Saldır, savun veya satın al"}, {"changeTarget", "Hedefi değiştir"}, {"takeBack", "Kartları geri al, sonra çık"}, {"menu", "Menü"}, {"turns", "Önceki veya sonraki tur"}, {"playPause", "Oynat veya duraklat"}, {"speed", "Hız"}}},
    {"zh-hans", {{"credits", "制作人员"}, {"modes", "游戏模式"},
        {"official", "官方服务器"}, {"custom", "自定义服务器"}, {"address", "服务器地址"}, {"noAnswer", "服务器没有响应"}, {"noAccount", "无法登录"},
        {"roomGone", "这个房间已不存在"}, {"refused", "服务器拒绝了请求"}, {"accountDeleted", "账号已删除"}, {"saved", "已保存到 {{file}}"}, {"notHere", "这个服务器没有"},
        {"controls", "操作说明"}, {"everywhere", "通用"}, {"move", "移动"}, {"press", "选择或按下"}, {"back", "返回"}, {"scroll", "滚动"}, {"mainButton", "页面的主按钮"}, {"turnPage", "翻页"}, {"battle", "战斗"}, {"chooseCards", "选择卡牌或目标"}, {"act", "攻击、防御或购买"}, {"changeTarget", "更换目标"}, {"takeBack", "收回卡牌，然后离开"}, {"menu", "菜单"}, {"turns", "上一回合或下一回合"}, {"playPause", "播放或暂停"}, {"speed", "速度"}}},
    {"zh-hant", {{"credits", "製作人員"}, {"modes", "遊戲模式"},
        {"official", "官方伺服器"}, {"custom", "自訂伺服器"}, {"address", "伺服器位址"}, {"noAnswer", "伺服器沒有回應"}, {"noAccount", "無法登入"},
        {"roomGone", "這個房間已不存在"}, {"refused", "伺服器拒絕了請求"}, {"accountDeleted", "帳號已刪除"}, {"saved", "已儲存到 {{file}}"}, {"notHere", "這個伺服器沒有"},
        {"controls", "操作說明"}, {"everywhere", "通用"}, {"move", "移動"}, {"press", "選擇或按下"}, {"back", "返回"}, {"scroll", "捲動"}, {"mainButton", "頁面的主按鈕"}, {"turnPage", "翻頁"}, {"battle", "戰鬥"}, {"chooseCards", "選擇卡牌或目標"}, {"act", "攻擊、防禦或購買"}, {"changeTarget", "更換目標"}, {"takeBack", "收回卡牌，然後離開"}, {"menu", "選單"}, {"turns", "上一回合或下一回合"}, {"playPause", "播放或暫停"}, {"speed", "速度"}}},
};

std::string ownText(const std::string& language, const std::string& key) {
    const auto found = LANGUAGES.find(language);
    const Texts& texts = found == LANGUAGES.end() ? LANGUAGES.at("en") : found->second;
    const auto text = texts.find(key);
    return text == texts.end() ? key : text->second;
}

} // namespace gf
