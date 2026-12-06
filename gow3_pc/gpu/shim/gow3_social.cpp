// SPDX-License-Identifier: GPL-2.0-or-later
// gow3 MENU-PS (23 Nov 2026): the PS button's menu of Uncharted 3 multiplayer; see gow3_social.h.
#include "gow3_social.h"

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include "imgui.h"
#include "imgui_internal.h" // BringWindowToDisplayFront
#include "gow3_settings.h"   // SOURIS-PC: the PS button menu's key
#include "gow3_overlay.h"    // MENU-REGLAGES: the settings menu, opened from this one
#include "../../src/runtime_u3mp_social.h"

// gow3gpu.cpp: the game's text dialog (the box with the PS3 keyboard for a controller), used here to type a
// message or a name. 0 while it is open, 1 accepted, 2 cancelled.
extern "C" int gow3gpu_text_input_begin_ex(const char* initial, const char* prompt, uint32_t limit,
                                           uint32_t prohibit, uint32_t panel);
extern "C" int gow3gpu_text_input_poll(char* out, uint64_t size);

namespace Gow3Social {

namespace {

using Clock = std::chrono::steady_clock;

enum Category { Friends, Requests, Players, Messages, Game, CategoryCount };
enum class View { List, Actions, Talk, Confirm };
enum class Act { None, OpenActions, OpenTalk, Search, Resume, Quit, Message, Remove, Accept, Refuse, Cancel, Add,
                 Voice, VoiceJoin, VoiceRefuse, // VOCAL: voice chat, through Discord
                 Settings };                    // MENU-REGLAGES: the settings menu (the Insert menu)
enum class Text { None, Search, Message };
enum Direction { DirNone, DirUp, DirDown, DirLeft, DirRight };

struct Item {
    std::string title, detail;
    Act act = Act::None;
    U3SocialRow row{};
    bool player = false;
    int badge = 0;
};

std::mutex mutex; // everything below (window thread: the events; present thread: Tick and Draw)
std::atomic<bool> open{false};
std::atomic<s64> capture_until_ms{0};

int category = Friends;
int cursor[CategoryCount] = {};
int top[CategoryCount] = {};
float cat_pos = 0.0f, row_pos[CategoryCount] = {};
std::vector<Item> items[CategoryCount];
int badge[CategoryCount] = {};
View view = View::List;
std::string target;
U3SocialRow target_row{};
std::vector<std::pair<Act, std::string>> actions;
int action_cursor = 0;
Act confirm_act = Act::None;
int confirm_cursor = 0;
int talk_scroll = 0;
std::vector<U3SocialLine> talk_lines;
int talk_serial = -1;
bool talk_loaded = false;
Text text_want = Text::None, text_running = Text::None;
std::string search_query;
int found_serial = 0;
bool search_waiting = false;
int result_serial = 0;
std::string status;
Clock::time_point status_until{}, talk_next{}, opened_at{}, held_next{}, last_draw{};
int held_dir = DirNone;  // the D-pad or the stick, held: repeats (Tick)
int stick_dir = DirNone; // the direction the left stick holds

// Uncharted 3 multiplayer only (a name: the lobby client is set up); GOW3_U3MP_MENU_PS=0 turns the menu off.
bool Enabled() {
    static const bool on = [] {
        const char* env = std::getenv("GOW3_U3MP_MENU_PS");
        return !(env && env[0] == '0');
    }();
    return on && runtime_u3mp_social_name()[0];
}

const char* T(const char* french, const char* english) {
    return runtime_u3mp_social_french() ? french : english;
}

s64 NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

std::string Format(const char* format, const char* text) {
    char out[256];
    std::snprintf(out, sizeof(out), format, text);
    return out;
}

std::string Ago(int seconds) {
    char out[48];
    if (seconds < 90) {
        return T("à l'instant", "just now");
    }
    if (seconds < 3600) {
        std::snprintf(out, sizeof(out), T("il y a %d min", "%d min ago"), seconds / 60);
    } else if (seconds < 2 * 86400) {
        std::snprintf(out, sizeof(out), T("il y a %d h", "%d h ago"), seconds / 3600);
    } else {
        std::snprintf(out, sizeof(out), T("il y a %d j", "%d d ago"), seconds / 86400);
    }
    return out;
}

// The same words as the launcher's friends page (pres_texte).
std::string StateText(const U3SocialRow& row) {
    if (row.state == 2) {
        std::string text = row.activity == 0   ? T("Dans le salon", "In the lobby")
                           : row.activity == 1 ? T("En recherche", "Finding a game")
                           : row.activity == 2 ? (row.mode == 2 ? T("En partie perso", "In a custom match")
                                                                : T("En partie", "In a match"))
                           : row.activity == 3 ? T("Cinéma", "Cinema")
                                               : T("Dans le jeu", "In the game");
        if (row.party > 1) {
            char group[48];
            std::snprintf(group, sizeof(group), T(" - groupe de %d", " - party of %d"), int(row.party));
            text += group;
        }
        return text;
    }
    if (row.state == 1) {
        return T("En ligne", "Online");
    }
    return std::string(T("Hors ligne", "Offline")) + (row.seen > 0 ? " · " + Ago(row.seen) : "");
}

void SetStatus(const std::string& text, int seconds = 5) {
    status = text;
    status_until = Clock::now() + std::chrono::seconds(seconds);
}

Item Note(const char* french, const char* english) {
    Item item;
    item.title = T(french, english);
    return item;
}

// The lists of the five categories, from the directory's last answer (each frame: they are short).
void Rebuild() {
    static U3SocialRow rows[U3SOCIAL_ROWS], found[U3SOCIAL_FOUND];
    static char met[U3SOCIAL_MET][U3SOCIAL_NAME];
    const bool on = runtime_u3mp_social_on() != 0;
    const int count = on ? runtime_u3mp_social_rows(rows, U3SOCIAL_ROWS) : 0;
    for (auto& list : items) {
        list.clear();
    }
    std::fill(std::begin(badge), std::end(badge), 0);
    const auto relation = [&](const char* name) {
        char kind = '-';
        for (int i = 0; i < count; ++i) {
            if (!std::strcmp(rows[i].name, name)) {
                if (rows[i].kind == 'A') return 'A';
                if (rows[i].kind == 'R' || rows[i].kind == 'S') kind = rows[i].kind;
            }
        }
        return kind;
    };
    const auto listed = [](const std::vector<Item>& list, const char* name) {
        return std::any_of(list.begin(), list.end(),
                           [&](const Item& item) { return item.player && !std::strcmp(item.row.name, name); });
    };
    if (!on) {
        const Item note = Note("Lancez le jeu depuis le lanceur pour voir vos amis ici.",
                               "Start the game from the launcher to see your friends here.");
        for (const int c : {Friends, Requests, Players, Messages}) {
            items[c].push_back(note);
        }
    } else {
        for (int i = 0; i < count; ++i) {
            const U3SocialRow& row = rows[i];
            Item item;
            item.title = row.name;
            item.row = row;
            item.player = true;
            item.act = Act::OpenActions;
            if (row.kind == 'A') {
                item.detail = StateText(row);
                item.badge = row.unread;
                items[Friends].push_back(item);
            } else if (row.kind == 'R' || row.kind == 'S' || row.kind == 'V') {
                item.detail = std::string(row.kind == 'V'   ? T("Vous invite en vocal (Discord)", "Invites you to voice chat (Discord)")
                                          : row.kind == 'R' ? T("Vous demande en ami", "Wants to be your friend")
                                                            : T("Demande envoyée, en attente", "Request sent, waiting")) +
                              " · " + Ago(row.seen);
                items[Requests].push_back(item);
                badge[Requests] += row.kind != 'S';
            }
        }
        // the voice invitations first (they do not wait), then the requests received, then ours
        const auto rank = [](const Item& item) { return item.row.kind == 'V' ? 0 : item.row.kind == 'R' ? 1 : 2; };
        std::stable_sort(items[Requests].begin(), items[Requests].end(),
                         [&](const Item& a, const Item& b) { return rank(a) < rank(b); });
        if (items[Friends].empty()) {
            items[Friends].push_back(Note("Aucun ami pour le moment. Ajoutez-en dans Joueurs.",
                                          "No friends yet. Add some under Players."));
        }
        if (items[Requests].empty()) {
            items[Requests].push_back(Note("Aucune demande d'ami ni invitation vocale.", "No friend requests, no voice invitations."));
        }
        // Players: the search, its results, the players online, the players met
        Item search;
        search.title = T("Chercher un joueur...", "Search for a player...");
        search.act = Act::Search;
        int serial = 0;
        const int found_count = runtime_u3mp_social_found(found, U3SOCIAL_FOUND, &serial);
        if (serial != found_serial) {
            found_serial = serial;
            search_waiting = false;
        }
        if (search_query.empty()) {
            search.detail = T("Par son pseudo, 2 lettres au moins", "By name, 2 letters at least");
        } else if (search_waiting) {
            search.detail = Format(T("Recherche de « %s »...", "Searching for \"%s\"..."), search_query.c_str());
        } else if (!found_count) {
            search.detail = Format(T("Aucun joueur trouvé pour « %s »", "No player found for \"%s\""), search_query.c_str());
        } else {
            search.detail = Format(T("Résultats pour « %s »", "Results for \"%s\""), search_query.c_str());
        }
        items[Players].push_back(search);
        const auto add_player = [&](U3SocialRow row, const std::string& detail) {
            if (listed(items[Players], row.name) || !std::strcmp(row.name, runtime_u3mp_social_name())) {
                return;
            }
            row.kind = relation(row.name);
            Item item;
            item.title = row.name;
            item.detail = detail;
            item.row = row;
            item.player = true;
            item.act = Act::OpenActions;
            items[Players].push_back(item);
        };
        if (!search_query.empty() && !search_waiting) {
            for (int i = 0; i < found_count; ++i) {
                add_player(found[i], std::string(T("Résultat", "Result")) + " · " + StateText(found[i]));
            }
        }
        for (int i = 0; i < count; ++i) {
            if (rows[i].kind == 'E') {
                add_player(rows[i], StateText(rows[i]));
            }
        }
        const int met_count = runtime_u3mp_social_met(met, U3SOCIAL_MET);
        for (int i = 0; i < met_count; ++i) {
            if (relation(met[i]) == 'A') {
                continue; // a friend since: under Friends
            }
            U3SocialRow row{};
            std::snprintf(row.name, sizeof(row.name), "%s", met[i]);
            row.activity = 0xff;
            add_player(row, T("Rencontré en partie", "Met in a match"));
        }
        // Messages: who wrote and was not read first, then the friends (to write to)
        for (int pass = 0; pass < 2; ++pass) {
            for (int i = 0; i < count; ++i) {
                const U3SocialRow& row = rows[i];
                if (pass == 0 ? row.unread <= 0 : row.kind != 'A' || row.unread > 0) {
                    continue;
                }
                if (listed(items[Messages], row.name)) {
                    continue;
                }
                Item item;
                item.title = row.name;
                item.row = row;
                item.player = true;
                item.act = Act::OpenTalk;
                item.badge = row.unread;
                if (pass == 0) {
                    char text[64];
                    std::snprintf(text, sizeof(text),
                                  row.unread > 1 ? T("%d messages non lus", "%d unread messages")
                                                 : T("%d message non lu", "%d unread message"),
                                  row.unread);
                    item.detail = text;
                    badge[Messages] += row.unread;
                } else {
                    item.detail = StateText(row);
                }
                items[Messages].push_back(item);
            }
        }
        if (items[Messages].empty()) {
            items[Messages].push_back(Note("Aucun message. Écrivez à un joueur depuis Amis ou Joueurs.",
                                           "No messages. Write to a player from Friends or Players."));
        }
    }
    Item resume;
    resume.title = T("Reprendre la partie", "Resume game");
    resume.detail = T("Ferme ce menu", "Closes this menu");
    resume.act = Act::Resume;
    items[Game].push_back(resume);
    // MENU-REGLAGES (1 Dec 2026, the author's request after a player on a laptop without an Insert key could never
    // open it): the settings menu from here. Its own shortcuts are shown beside the name, so that they are learnt.
    Item settings;
    settings.title = std::string(T("Réglages", "Settings")) + " (" + Gow3Overlay::SettingsShortcut() + ")";
    settings.detail = T("Image, performances, compteur d'images/s, touches", "Image, performance, overlay, controls");
    settings.act = Act::Settings;
    items[Game].push_back(settings);
    Item quit;
    quit.title = T("Quitter le jeu", "Quit game");
    quit.detail = T("Ferme Uncharted 3", "Closes Uncharted 3");
    quit.act = Act::Quit;
    items[Game].push_back(quit);
    for (int c = 0; c < CategoryCount; ++c) {
        cursor[c] = std::clamp(cursor[c], 0, int(items[c].size()) - 1);
    }
}

void Close() {
    open = false;
    view = View::List;
    held_dir = stick_dir = DirNone;
    text_want = Text::None;
    capture_until_ms = NowMs() + 350; // the button that closed it is still down: not the game's
}

void OpenMenu() {
    view = View::List;
    held_dir = stick_dir = DirNone;
    status.clear();
    opened_at = Clock::now();
    // on the requests or the messages when some wait, as the notice said
    Rebuild();
    category = badge[Requests] ? Requests : badge[Messages] ? Messages : Friends;
    cat_pos = float(category);
    // what the directory answered before the menu opened is not this menu's
    int verb = 0;
    runtime_u3mp_social_result(&verb, nullptr, &result_serial, nullptr, 0);
    open = true;
}

void OpenTalk(const std::string& name) {
    target = name;
    view = View::Talk;
    talk_scroll = 0;
    talk_lines.clear();
    talk_loaded = false;
    runtime_u3mp_social_talk(nullptr, nullptr, 0, &talk_serial);
    runtime_u3mp_social_do(U3SOCIAL_TALK, name.c_str(), nullptr);
    talk_next = Clock::now() + std::chrono::seconds(4);
}

void Ask(int verb) {
    if (runtime_u3mp_social_do(verb, target.c_str(), nullptr)) {
        SetStatus(T("Envoi...", "Sending..."), 8);
    } else {
        SetStatus(T("Impossible pour le moment.", "Not possible right now."));
    }
    view = View::List;
}

void BuildActions(const Item& item) {
    actions.clear();
    target = item.row.name;
    target_row = item.row;
    switch (item.row.kind) {
    case 'A':
        actions.emplace_back(Act::Message, T("Envoyer un message", "Send a message"));
        actions.emplace_back(Act::Voice, T("Inviter en vocal (Discord)", "Invite to voice chat (Discord)"));
        actions.emplace_back(Act::Remove, T("Retirer de mes amis", "Remove from friends"));
        break;
    case 'V':
        actions.emplace_back(Act::VoiceJoin, T("Rejoindre le vocal (Discord)", "Join voice chat (Discord)"));
        actions.emplace_back(Act::VoiceRefuse, T("Refuser", "Refuse"));
        break;
    case 'R':
        actions.emplace_back(Act::Accept, T("Accepter", "Accept"));
        actions.emplace_back(Act::Refuse, T("Refuser", "Refuse"));
        actions.emplace_back(Act::Message, T("Envoyer un message", "Send a message"));
        break;
    case 'S':
        actions.emplace_back(Act::Message, T("Envoyer un message", "Send a message"));
        actions.emplace_back(Act::Cancel, T("Annuler ma demande", "Cancel my request"));
        break;
    default:
        actions.emplace_back(Act::Add, T("Ajouter en ami", "Add as a friend"));
        actions.emplace_back(Act::Message, T("Envoyer un message", "Send a message"));
        break;
    }
    action_cursor = 0;
    view = View::Actions;
}

void Perform(Act act) {
    switch (act) {
    case Act::Message: OpenTalk(target); break;
    case Act::Remove:
        confirm_act = Act::Remove;
        confirm_cursor = 0;
        view = View::Confirm;
        break;
    case Act::Accept: Ask(U3SOCIAL_ACCEPT); break;
    case Act::Refuse: Ask(U3SOCIAL_REFUSE); break;
    case Act::Cancel: Ask(U3SOCIAL_REMOVE); break;
    case Act::Add: Ask(U3SOCIAL_ASK); break;
    case Act::Voice: Ask(U3SOCIAL_VOICE); break;
    case Act::VoiceJoin: Ask(U3SOCIAL_VOICE_JOIN); break;
    case Act::VoiceRefuse: Ask(U3SOCIAL_VOICE_REFUSE); break;
    default: break;
    }
}

void Select() {
    if (view == View::List) {
        const std::vector<Item>& list = items[category];
        if (list.empty()) {
            return;
        }
        const Item& item = list[std::clamp(cursor[category], 0, int(list.size()) - 1)];
        switch (item.act) {
        case Act::OpenActions: BuildActions(item); break;
        case Act::OpenTalk:
            target_row = item.row;
            OpenTalk(item.row.name);
            break;
        case Act::Search: text_want = Text::Search; break;
        case Act::Resume: Close(); break;
        case Act::Settings: // MENU-REGLAGES: this menu closes, the settings menu opens on the next frame
            Close();
            Gow3Overlay::OpenSettings();
            break;
        case Act::Quit:
            confirm_act = Act::Quit;
            confirm_cursor = 0;
            view = View::Confirm;
            break;
        default: break;
        }
    } else if (view == View::Actions) {
        if (action_cursor >= 0 && action_cursor < int(actions.size())) {
            Perform(actions[action_cursor].first);
        }
    } else if (view == View::Talk) {
        text_want = Text::Message;
    } else if (view == View::Confirm) {
        if (!confirm_cursor) {
            view = View::List;
        } else if (confirm_act == Act::Quit) {
            std::printf("MENU-PS: Quit game chosen: closing the game\n");
            std::fflush(stdout);
            Close();
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&quit);
        } else if (confirm_act == Act::Remove) {
            Ask(U3SOCIAL_REMOVE);
        }
    }
}

void Back() {
    if (view == View::List) {
        Close();
    } else {
        view = View::List;
    }
}

void SwitchCategory(int step) {
    if (view != View::List) {
        return;
    }
    category = std::clamp(category + step, 0, CategoryCount - 1);
}

void Move(int dir) {
    if (view == View::List) {
        if (dir == DirLeft || dir == DirRight) {
            SwitchCategory(dir == DirLeft ? -1 : 1);
        } else {
            const int count = int(items[category].size());
            cursor[category] = std::clamp(cursor[category] + (dir == DirUp ? -1 : 1), 0, std::max(count - 1, 0));
        }
    } else if (view == View::Actions) {
        if (dir == DirLeft) {
            view = View::List;
        } else if (dir == DirUp || dir == DirDown) {
            const int count = int(actions.size());
            action_cursor = std::clamp(action_cursor + (dir == DirUp ? -1 : 1), 0, std::max(count - 1, 0));
        }
    } else if (view == View::Talk) {
        if (dir == DirUp || dir == DirDown) {
            talk_scroll = std::clamp(talk_scroll + (dir == DirUp ? 1 : -1), 0, std::max(int(talk_lines.size()) - 1, 0));
        }
    } else if (view == View::Confirm) {
        confirm_cursor = !confirm_cursor;
    }
}

void Hold(int dir) {
    held_dir = dir;
    held_next = Clock::now() + std::chrono::milliseconds(380);
    Move(dir);
}

// The directory's answer to the menu's last request, as a line at the bottom of the menu.
void ReadResult() {
    int verb = 0, serial = 0;
    char name[U3SOCIAL_NAME] = "", reason[48] = "";
    const int code = runtime_u3mp_social_result(&verb, name, &serial, reason, sizeof(reason));
    if (serial == result_serial) {
        return;
    }
    result_serial = serial;
    const std::string why = reason;
    if (code == 3) {
        SetStatus(T("Pas de réponse du serveur.", "No answer from the server."));
    } else if (code == 1) {
        switch (verb) {
        case U3SOCIAL_ASK:
            SetStatus(Format(why == "ami" ? T("%s est maintenant votre ami.", "%s is now your friend.")
                                          : T("Demande d'ami envoyée à %s.", "Friend request sent to %s."), name));
            break;
        case U3SOCIAL_ACCEPT: SetStatus(Format(T("%s est maintenant votre ami.", "%s is now your friend."), name)); break;
        case U3SOCIAL_REFUSE: SetStatus(T("Demande refusée.", "Request refused.")); break;
        case U3SOCIAL_REMOVE: SetStatus(Format(T("%s : retiré.", "%s: removed."), name)); break;
        case U3SOCIAL_VOICE:
            SetStatus(Format(why == "ouvert" ? T("Invitation vocale envoyée à %s. Discord s'ouvre sur votre salon.",
                                                 "Voice invitation sent to %s. Discord opens on your channel.")
                                             : T("Invitation vocale envoyée à %s. Ouvrez Discord pour rejoindre votre salon.",
                                                 "Voice invitation sent to %s. Open Discord to join your channel."), name), 8);
            break;
        case U3SOCIAL_VOICE_JOIN:
            SetStatus(Format(why == "ouvert" ? T("Discord s'ouvre sur le salon vocal de %s.", "Discord opens on %s's voice channel.")
                                             : T("Ouvrez Discord pour rejoindre le salon vocal de %s.",
                                                 "Open Discord to join %s's voice channel."), name), 8);
            break;
        case U3SOCIAL_VOICE_REFUSE: SetStatus(T("Invitation vocale refusée.", "Voice invitation refused.")); break;
        case U3SOCIAL_SEND:
            SetStatus(T("Message envoyé.", "Message sent."), 3);
            if (view == View::Talk) { // the conversation again, with the message just sent
                runtime_u3mp_social_do(U3SOCIAL_TALK, target.c_str(), nullptr);
                talk_next = Clock::now() + std::chrono::seconds(4);
                talk_scroll = 0;
            }
            break;
        default: break;
        }
    } else if (code == 2) {
        if (why == "deja") {
            SetStatus(Format(T("%s est déjà votre ami.", "%s is already your friend."), name));
        } else if (why == "attente") {
            SetStatus(Format(T("Demande déjà envoyée à %s.", "Request already sent to %s."), name));
        } else if (why == "plein") {
            SetStatus(T("Votre liste d'amis est pleine.", "Your friends list is full."));
        } else if (why == "plein_autre") {
            SetStatus(Format(T("La liste d'amis de %s est pleine.", "%s's friends list is full."), name));
        } else if (why == "trop") {
            SetStatus(verb == U3SOCIAL_SEND    ? T("Trop de messages : attendez une minute.", "Too many messages: wait a minute.")
                      : verb == U3SOCIAL_VOICE ? T("Trop d'invitations : attendez une minute.", "Too many invitations: wait a minute.")
                                               : T("Trop de demandes aujourd'hui.", "Too many requests today."));
        } else if (why == "vocal_off") {
            SetStatus(T("Le vocal n'est pas encore disponible.", "Voice chat is not available yet."));
        } else if (why == "pas_ami") {
            SetStatus(T("Le vocal est pour vos amis : ajoutez-le d'abord.", "Voice chat is for your friends: add this player first."));
        } else if (why == "discord") {
            SetStatus(T("Discord ne répond pas. Réessayez dans un instant.", "Discord does not answer. Try again in a moment."));
        } else if (why == "inconnu" && (verb == U3SOCIAL_VOICE_JOIN || verb == U3SOCIAL_VOICE_REFUSE)) {
            SetStatus(T("Cette invitation vocale n'est plus valable.", "This voice invitation is no longer valid."));
        } else if (why == "inconnu") {
            SetStatus(T("Joueur inconnu du serveur.", "The server does not know this player."));
        } else if (why == "texte") {
            SetStatus(T("Message vide ou trop long.", "Empty message, or too long."));
        } else if (why == "court") {
            SetStatus(T("2 lettres au moins.", "2 letters at least."));
        } else {
            SetStatus(Format(T("Refusé par le serveur (%s).", "Refused by the server (%s)."), reason));
        }
        if (verb == U3SOCIAL_SEARCH) {
            search_waiting = false;
        }
    }
}

} // namespace

bool Open() {
    return open;
}

void OpenFromFriends() {
    std::scoped_lock lock{mutex};
    if (!open && Enabled()) {
        OpenMenu();
        if (!badge[Requests]) {
            category = Players;
            cat_pos = float(category);
        }
    }
}

bool CapturesInput() {
    return open || NowMs() < capture_until_ms;
}

// SOURIS-PC (1 Dec 2026): the key that opens and closes this menu, from the settings (Controls tab: PS button menu
// key; F1 unless changed).
static SDL_Keycode PsKey() {
    std::string name;
    {
        std::scoped_lock lock{Gow3Settings::ControlsMutex()};
        name = Gow3Settings::Get().ps_key;
    }
    const SDL_Keycode key = SDL_GetKeyFromName(name.c_str());
    return key != SDLK_UNKNOWN ? key : SDLK_F1;
}

bool HandleKey(u32 key, bool down, bool repeat, bool allowed) {
    const SDL_Keycode ps_key = PsKey();
    std::scoped_lock lock{mutex};
    if (!open) {
        if (key != ps_key || !down || repeat || !allowed || !Enabled()) {
            return false;
        }
        OpenMenu();
        return true;
    }
    if (!down) {
        return true;
    }
    if (key == ps_key) {
        if (!repeat) Close();
        return true;
    }
    switch (key) {
    case SDLK_UP: Move(DirUp); break;
    case SDLK_DOWN: Move(DirDown); break;
    case SDLK_LEFT: Move(DirLeft); break;
    case SDLK_RIGHT: Move(DirRight); break;
    case SDLK_PAGEUP:
    case SDLK_Q:
        SwitchCategory(-1);
        break;
    case SDLK_PAGEDOWN:
    case SDLK_E:
        SwitchCategory(1);
        break;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_SPACE:
        if (!repeat) Select();
        break;
    case SDLK_ESCAPE:
    case SDLK_BACKSPACE:
    case SDLK_LCTRL:
        if (!repeat) Back();
        break;
    default: break;
    }
    return true;
}

bool HandleButton(u8 button, bool down, bool allowed) {
    std::scoped_lock lock{mutex};
    if (!open) {
        if (button != SDL_GAMEPAD_BUTTON_GUIDE || !down || !allowed || !Enabled()) {
            return false;
        }
        OpenMenu();
        return true;
    }
    const int dir = button == SDL_GAMEPAD_BUTTON_DPAD_UP      ? DirUp
                    : button == SDL_GAMEPAD_BUTTON_DPAD_DOWN  ? DirDown
                    : button == SDL_GAMEPAD_BUTTON_DPAD_LEFT  ? DirLeft
                    : button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT ? DirRight
                                                              : DirNone;
    if (!down) {
        if (dir && dir == held_dir) {
            held_dir = stick_dir;
        }
        return true;
    }
    if (dir) {
        Hold(dir);
        return true;
    }
    switch (button) {
    case SDL_GAMEPAD_BUTTON_GUIDE: Close(); break;
    case SDL_GAMEPAD_BUTTON_SOUTH: Select(); break;
    case SDL_GAMEPAD_BUTTON_EAST: Back(); break;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: SwitchCategory(-1); break;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: SwitchCategory(1); break;
    default: break;
    }
    return true;
}

bool HandleAxis(u8 axis, s16 value) {
    if (axis != SDL_GAMEPAD_AXIS_LEFTX && axis != SDL_GAMEPAD_AXIS_LEFTY) {
        return false;
    }
    std::scoped_lock lock{mutex};
    if (!open) {
        return false;
    }
    const int low = axis == SDL_GAMEPAD_AXIS_LEFTX ? DirLeft : DirUp, high = axis == SDL_GAMEPAD_AXIS_LEFTX ? DirRight : DirDown;
    const bool mine = stick_dir == low || stick_dir == high;
    const int limit = mine ? 9000 : 20000; // pushed past 20000, let go under 9000
    const int now = value < -limit ? low : value > limit ? high : DirNone;
    if (now && now != stick_dir) {
        stick_dir = now;
        Hold(now);
    } else if (!now && mine) {
        if (held_dir == stick_dir) {
            held_dir = DirNone;
        }
        stick_dir = DirNone;
    }
    return true;
}

void Tick() {
    Text begin = Text::None, running = Text::None;
    std::string prompt;
    {
        std::scoped_lock lock{mutex};
        if (!open && text_running == Text::None) {
            return;
        }
        if (open && text_want != Text::None && text_running == Text::None) {
            begin = text_running = text_want;
            prompt = begin == Text::Search ? T("Pseudo du joueur", "Player's name")
                                           : Format(T("Message à %s", "Message to %s"), target.c_str());
        }
        text_want = Text::None;
        running = text_running;
    }
    // the text dialog is the window's, with its own mutex: never under ours
    if (begin == Text::Search) {
        gow3gpu_text_input_begin_ex("", prompt.c_str(), 16, 3, 0x01000000u); // 16 characters, no space, ASCII
    } else if (begin == Text::Message) {
        gow3gpu_text_input_begin_ex("", prompt.c_str(), 200, 2, 0);
    } else if (running != Text::None) {
        char text[U3SOCIAL_TEXT] = "";
        const int state = gow3gpu_text_input_poll(text, sizeof(text));
        if (state) {
            std::scoped_lock lock{mutex};
            text_running = Text::None;
            std::string typed = text;
            while (!typed.empty() && typed.back() == ' ') typed.pop_back();
            while (!typed.empty() && typed.front() == ' ') typed.erase(typed.begin());
            if (state == 1 && open && !typed.empty()) {
                if (running == Text::Search) {
                    if (typed.size() < 2) {
                        SetStatus(T("2 lettres au moins.", "2 letters at least."));
                    } else if (runtime_u3mp_social_do(U3SOCIAL_SEARCH, typed.c_str(), nullptr)) {
                        search_query = typed;
                        search_waiting = true;
                        cursor[Players] = 0;
                    }
                } else if (typed.size() > U3SOCIAL_SEND_MAX ||
                           !runtime_u3mp_social_do(U3SOCIAL_SEND, target.c_str(), typed.c_str())) {
                    SetStatus(T("Message non envoyé.", "Message not sent."));
                } else {
                    SetStatus(T("Envoi...", "Sending..."), 8);
                }
            }
        }
    }
    std::scoped_lock lock{mutex};
    if (!open) {
        return;
    }
    const auto now = Clock::now();
    if (held_dir && running == Text::None && now >= held_next) {
        held_next = now + std::chrono::milliseconds(95);
        Move(held_dir);
    }
    if (view == View::Talk && now >= talk_next) {
        talk_next = now + std::chrono::seconds(4);
        runtime_u3mp_social_do(U3SOCIAL_TALK, target.c_str(), nullptr);
    }
    ReadResult();
    if (view == View::Talk) {
        static U3SocialLine lines[U3SOCIAL_LINES];
        char with[U3SOCIAL_NAME] = "";
        int serial = 0;
        const int count = runtime_u3mp_social_talk(with, lines, U3SOCIAL_LINES, &serial);
        if (serial != talk_serial) {
            talk_serial = serial;
            if (target == with) {
                talk_lines.assign(lines, lines + count);
                talk_loaded = true;
            }
        }
    }
}

void Draw() {
    std::scoped_lock lock{mutex};
    if (!open) {
        return;
    }
    Rebuild();
    const auto now = Clock::now();
    const float dt = std::clamp(std::chrono::duration<float>(now - last_draw).count(), 0.0f, 0.1f);
    last_draw = now;
    const float fade = std::clamp(std::chrono::duration<float>(now - opened_at).count() / 0.18f, 0.0f, 1.0f);

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);
    ImGui::SetNextWindowBgAlpha(0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::Begin("##ps_menu", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings);
    ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImFont* font = ImGui::GetFont();
    const float ox = viewport->Pos.x, oy = viewport->Pos.y, W = viewport->Size.x, H = viewport->Size.y;
    const float u = H / 1080.0f;
    const auto color = [&](int r, int g, int b, int a) { return IM_COL32(r, g, b, int(float(a) * fade)); };
    const auto text = [&](float x, float y, float size, ImU32 col, const std::string& value, float wrap = 0.0f) {
        const ImU32 shadow = IM_COL32(0, 0, 0, int(float((col >> IM_COL32_A_SHIFT) & 0xff) * 0.75f));
        draw->AddText(font, size * u, ImVec2(ox + x + 1.5f * u, oy + y + 1.5f * u), shadow, value.c_str(), nullptr, wrap);
        draw->AddText(font, size * u, ImVec2(ox + x, oy + y), col, value.c_str(), nullptr, wrap);
    };
    const auto width = [&](float size, const std::string& value) {
        return font->CalcTextSizeA(size * u, FLT_MAX, 0.0f, value.c_str()).x;
    };
    const auto height = [&](float size, const std::string& value, float wrap) {
        return font->CalcTextSizeA(size * u, FLT_MAX, wrap, value.c_str()).y;
    };
    const auto rect = [&](float x0, float y0, float x1, float y1, ImU32 col, float rounding = 0.0f) {
        draw->AddRectFilled(ImVec2(ox + x0, oy + y0), ImVec2(ox + x1, oy + y1), col, rounding * u);
    };
    const ImU32 white = color(255, 255, 255, 255), soft = color(222, 226, 234, 255), gray = color(168, 174, 186, 255),
                dim = color(118, 124, 136, 255), gold = color(255, 214, 120, 255);

    // the game, dimmed: darker on the left, where the lists are (the XMB over a game)
    rect(0.0f, 0.0f, W, H, color(6, 8, 12, 150));
    draw->AddRectFilledMultiColor(ImVec2(ox, oy), ImVec2(ox + W * 0.8f, oy + H), color(0, 0, 0, 120), color(0, 0, 0, 0),
                                  color(0, 0, 0, 0), color(0, 0, 0, 120));

    // top right: our name and the time
    {
        char clock[16] = "";
        const std::time_t t = std::time(nullptr);
        if (const std::tm* local = std::localtime(&t)) {
            std::snprintf(clock, sizeof(clock), "%02d:%02d", local->tm_hour, local->tm_min);
        }
        const std::string name = runtime_u3mp_social_name();
        text(W * 0.955f - width(26.0f, clock), H * 0.055f, 26.0f, soft, clock);
        text(W * 0.955f - width(26.0f, clock) - width(26.0f, name) - 28.0f * u, H * 0.055f, 26.0f, white, name);
    }

    // the categories in a row, the chosen one at a fixed place
    static const char* const names_fr[CategoryCount] = {"Amis", "Demandes", "Joueurs", "Messages", "Jeu"};
    static const char* const names_en[CategoryCount] = {"Friends", "Requests", "Players", "Messages", "Game"};
    const float x0 = W * 0.25f, cat_y = H * 0.150f, gap = W * 0.140f;
    cat_pos += (float(category) - cat_pos) * std::min(1.0f, dt * 14.0f);
    for (int c = 0; c < CategoryCount; ++c) {
        const float x = x0 + (float(c) - cat_pos) * gap;
        const bool chosen = c == category && view != View::Talk;
        std::string label = T(names_fr[c], names_en[c]);
        const float size = c == category ? 42.0f : 28.0f;
        text(x, cat_y + (c == category ? 0.0f : 10.0f * u), size, c == category ? white : gray, label);
        if (badge[c]) {
            char n[16];
            std::snprintf(n, sizeof(n), "%d", badge[c]);
            const float bx = x + width(size, label) + 12.0f * u, by = cat_y + (c == category ? 6.0f : 12.0f) * u;
            const float bw = width(20.0f, n) + 18.0f * u;
            rect(bx, by, bx + bw, by + 28.0f * u, color(222, 96, 60, 255), 14.0f);
            text(bx + 9.0f * u, by + 3.0f * u, 20.0f, white, n);
        }
        if (chosen) {
            rect(x, cat_y + 56.0f * u, x + width(size, label), cat_y + 59.0f * u, color(255, 255, 255, 200));
        }
    }
    rect(W * 0.04f, cat_y + 72.0f * u, W * 0.96f, cat_y + 73.0f * u, color(255, 255, 255, 36));

    const float list_y = H * 0.265f, row_h = 66.0f * u, list_bottom = H * 0.875f;
    const float list_w = W * 0.40f;
    if (view != View::Talk) {
        // the entries of the chosen category
        const std::vector<Item>& list = items[category];
        const int visible = std::max(1, int((list_bottom - list_y) / row_h));
        int& first = top[category];
        const int cur = cursor[category];
        first = std::clamp(first, std::max(0, cur - visible + 1), cur);
        first = std::clamp(first, 0, std::max(0, int(list.size()) - visible));
        row_pos[category] += (float(first) - row_pos[category]) * std::min(1.0f, dt * 16.0f);
        const bool lit = view == View::List;
        for (int i = 0; i < int(list.size()); ++i) {
            const float y = list_y + (float(i) - row_pos[category]) * row_h;
            if (y < list_y - row_h * 0.6f || y > list_bottom - row_h * 0.4f) {
                continue;
            }
            const Item& item = list[i];
            const bool chosen = i == cur;
            if (chosen) {
                rect(x0 - 20.0f * u, y - 6.0f * u, x0 + list_w, y + row_h - 12.0f * u, color(255, 255, 255, lit ? 30 : 16), 8.0f);
                rect(x0 - 20.0f * u, y - 6.0f * u, x0 - 14.0f * u, y + row_h - 12.0f * u, color(255, 255, 255, lit ? 230 : 90), 3.0f);
            }
            float tx = x0;
            if (item.player) {
                const ImU32 dot = item.row.state == 2 ? color(96, 222, 116, 255)
                                  : item.row.state == 1 ? color(236, 196, 84, 255) : color(120, 124, 132, 255);
                draw->AddCircleFilled(ImVec2(ox + x0 + 8.0f * u, oy + y + 17.0f * u), 7.0f * u, dot);
                tx += 30.0f * u;
            }
            text(tx, y, chosen ? 30.0f : 28.0f, chosen ? white : soft, item.title);
            if (!item.detail.empty()) {
                text(tx, y + 33.0f * u, 19.0f, chosen ? gray : dim, item.detail);
            }
            if (item.badge > 0) {
                char n[16];
                std::snprintf(n, sizeof(n), "%d", item.badge);
                const float bw = width(20.0f, n) + 18.0f * u, bx = x0 + list_w - bw - 14.0f * u;
                rect(bx, y + 8.0f * u, bx + bw, y + 36.0f * u, color(222, 96, 60, 255), 14.0f);
                text(bx + 9.0f * u, y + 11.0f * u, 20.0f, white, n);
            }
        }
        if (int(list.size()) > visible) { // where we are in a long list
            const float track0 = list_y, track1 = list_bottom - 14.0f * u, bar_x = x0 + list_w + 10.0f * u;
            const float part = float(visible) / float(list.size());
            const float at = row_pos[category] / float(list.size());
            rect(bar_x, track0, bar_x + 3.0f * u, track1, color(255, 255, 255, 30), 2.0f);
            rect(bar_x, track0 + (track1 - track0) * at, bar_x + 3.0f * u, track0 + (track1 - track0) * (at + part),
                 color(255, 255, 255, 170), 2.0f);
        }
    }

    const float panel_x0 = x0 + list_w + 36.0f * u, panel_x1 = W * 0.955f;
    if (view == View::Actions) {
        // what can be done with the chosen player, on the right (the XMB's options)
        const float px = panel_x0, py = list_y - 10.0f * u;
        const float ph = 118.0f * u + float(actions.size()) * 52.0f * u + 16.0f * u;
        rect(px, py, panel_x1, py + ph, color(12, 14, 20, 225), 10.0f);
        draw->AddRect(ImVec2(ox + px, oy + py), ImVec2(ox + panel_x1, oy + py + ph), color(255, 255, 255, 46), 10.0f * u);
        text(px + 24.0f * u, py + 18.0f * u, 32.0f, white, target);
        text(px + 24.0f * u, py + 60.0f * u, 19.0f, gray, target_row.kind == 'A' || target_row.state ? StateText(target_row) : "");
        rect(px + 20.0f * u, py + 98.0f * u, panel_x1 - 20.0f * u, py + 99.0f * u, color(255, 255, 255, 40));
        for (int i = 0; i < int(actions.size()); ++i) {
            const float y = py + 112.0f * u + float(i) * 52.0f * u;
            const bool chosen = i == action_cursor;
            if (chosen) {
                rect(px + 12.0f * u, y - 5.0f * u, panel_x1 - 12.0f * u, y + 40.0f * u, color(255, 255, 255, 34), 8.0f);
            }
            text(px + 28.0f * u, y, 26.0f, chosen ? white : soft, actions[i].second);
        }
    } else if (view == View::Talk) {
        // the conversation: the newest lines at the bottom, then the entry that writes
        const float px = W * 0.14f, py = list_y - 10.0f * u, pb = list_bottom;
        rect(px, py, panel_x1, pb, color(12, 14, 20, 225), 10.0f);
        draw->AddRect(ImVec2(ox + px, oy + py), ImVec2(ox + panel_x1, oy + pb), color(255, 255, 255, 46), 10.0f * u);
        text(px + 26.0f * u, py + 16.0f * u, 30.0f, white, Format(T("Conversation avec %s", "Conversation with %s"), target.c_str()));
        rect(px + 20.0f * u, py + 64.0f * u, panel_x1 - 20.0f * u, py + 65.0f * u, color(255, 255, 255, 40));
        const float write_y = pb - 62.0f * u;
        rect(px + 14.0f * u, write_y - 6.0f * u, panel_x1 - 14.0f * u, write_y + 42.0f * u, color(255, 255, 255, 34), 8.0f);
        text(px + 30.0f * u, write_y, 26.0f, white, T("Écrire un message...", "Write a message..."));
        const float wrap = panel_x1 - px - 60.0f * u;
        float y = write_y - 22.0f * u;
        const float limit = py + 78.0f * u;
        const std::string me = runtime_u3mp_social_name();
        if (talk_lines.empty()) {
            text(px + 30.0f * u, limit + 8.0f * u, 22.0f, gray,
                 talk_loaded ? T("Aucun message pour le moment.", "No messages yet.") : T("Lecture...", "Loading..."));
        }
        ImGui::PushClipRect(ImVec2(ox + px, oy + limit), ImVec2(ox + panel_x1, oy + write_y - 10.0f * u), true);
        for (int i = int(talk_lines.size()) - 1 - talk_scroll; i >= 0 && y > limit; --i) {
            const U3SocialLine& line = talk_lines[i];
            const bool mine = me == line.from;
            const float body = height(23.0f, line.text, wrap);
            y -= body;
            text(px + 30.0f * u, y, 23.0f, soft, line.text, wrap);
            y -= 26.0f * u;
            text(px + 30.0f * u, y, 18.0f, mine ? gray : gold, std::string(mine ? T("Vous", "You") : line.from) + " · " + Ago(line.age));
            y -= 16.0f * u;
        }
        ImGui::PopClipRect();
    } else if (view == View::Confirm) {
        const float bw = W * 0.36f, bh = 210.0f * u, bx = (W - bw) * 0.5f, by = (H - bh) * 0.5f;
        rect(bx, by, bx + bw, by + bh, color(12, 14, 20, 240), 12.0f);
        draw->AddRect(ImVec2(ox + bx, oy + by), ImVec2(ox + bx + bw, oy + by + bh), color(255, 255, 255, 60), 12.0f * u);
        const std::string question = confirm_act == Act::Quit ? std::string(T("Quitter le jeu ?", "Quit the game?"))
                                                              : Format(T("Retirer %s de vos amis ?", "Remove %s from your friends?"), target.c_str());
        text(bx + (bw - width(30.0f, question)) * 0.5f, by + 40.0f * u, 30.0f, white, question);
        const char* const answers[2] = {T("Non", "No"), T("Oui", "Yes")};
        for (int i = 0; i < 2; ++i) {
            const float cx = bx + bw * (i ? 0.70f : 0.30f), w2 = 150.0f * u, y = by + 126.0f * u;
            const bool chosen = i == confirm_cursor;
            rect(cx - w2 * 0.5f, y - 8.0f * u, cx + w2 * 0.5f, y + 42.0f * u, color(255, 255, 255, chosen ? 60 : 16), 8.0f);
            text(cx - width(26.0f, answers[i]) * 0.5f, y, 26.0f, chosen ? white : gray, answers[i]);
        }
    }

    // the directory's last answer, then the keys
    if (!status.empty() && now < status_until) {
        text(x0, H * 0.885f, 24.0f, gold, status);
    }
    const char* help = view == View::List    ? T("Croix ou Entrée : choisir     Rond ou Échap : fermer     L1 R1 ou flèches : catégories     PS ou F1 : fermer",
                                                 "Cross or Enter: select     Circle or Esc: close     L1 R1 or arrows: categories     PS or F1: close")
                       : view == View::Talk  ? T("Croix ou Entrée : écrire     Haut Bas : messages plus anciens     Rond ou Échap : retour",
                                                 "Cross or Enter: write     Up Down: older messages     Circle or Esc: back")
                                             : T("Croix ou Entrée : choisir     Rond ou Échap : retour",
                                                 "Cross or Enter: select     Circle or Esc: back");
    text(W * 0.04f, H * 0.935f, 20.0f, gray, help);
    ImGui::End();
    ImGui::PopStyleVar(3);
}

} // namespace Gow3Social

extern "C" void gow3gpu_open_social_menu() {
    Gow3Social::OpenFromFriends();
}
