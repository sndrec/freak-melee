#include "native_hub.h"
#include "native_hub_delete.h"
#include "native_hub_news.h"
#include "native_hub_hand.h"
#include "native_hub_internal.h"
#include "native_hub_quick_stage.h"
#include "native_hub_lobbies.h"
#include "native_hub_controls.h"
#include "native_hub_settings.h"
#include "native_css_chat.h"
#include "native_hub_account.h"
#include "native_hub_notice.h"
#include "native_hub_social.h"
#include "native_hub_startup.h"
#include "native_hub_startup_roster.h"
#include "native_hub_portrait.h"
#include <melee/gm/native_paths.h>
#include <melee/gm/native_presentation.h>
#include "native_hub_startup_stamp.h"
#include "native_hub_startup_triggers.h"
#include "native_hub_defaults.h"
#include "native_menu_portrait_capture.h"
#include "native_shell_workshop.h"
#include "native_hub_profiles.h"
#include "native_hub_rules.h"
#include "native_shell_css_original.h"
#include "native_shell.h"
#include "native_play_menu.h"
#include "native_hub_packages.h"
#include "native_hub_costumes.h"
#include <melee/gm/native_home.h>
#include <melee/gm/native_match_launch.h>
#include <melee/gm/native_online_session.h>
#include <melee/mn/native_online_menu.h>
#include <melee/mn/native_css_original.h>
#include <melee/mn/native_css_interaction.h>
#include <melee/mn/native_menu_scene.h>
#include <melee/mn/native_menu_scenery.h>
#include <melee/mn/native_menu_skin.h>
#include <melee/mn/native_menu_tile.h>
#include <dolphin/gx.h>
extern "C" {
#include <sysdolphin/baselib/controller.h>
#include <melee/lb/lbaudio_ax.h>
#include <melee/gm/gm_1A45.h>
#include <melee/gm/gmmain.h>
}
#include <aurora/rmlui.hpp>
#include <RmlUi/Core.h>
#include <SDL3/SDL.h>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

HubState hub;
namespace {
    constexpr uint32_t gold = 0xD9B754FF, white = 0xF2ECEDFF;
    const char* page_names[] = { "Quick Play",  "Lobbies", "Chatroom",
                                 "Friends",     "Inbox",   "Workshop",
                                 "Settings",    "Profile", "Clone fighter",
                                 "Send fighter", "Lobby chat", "Stage select", "Create lobby", "Account",
                                 "Letter", "Write a letter", "Player profile", "First startup", "Portrait & CSS tile", "News", "Controls", "Video", "Audio", "Game", "Online", "Player profiles", "Controller calibration", "Match rules", "Item switch", "Costumes", "Installed packages", "Send package", "Additional Rules", "Lobby settings", "Choose controller", "Practice opponent" };
    SDL_Window* text_window;
    bool wants_text;
    bool hand_cursor_hidden;
    bool mouse_pressed;
    bool pointer_mouse;
    bool scenery_preview;
    float mouse_u = -1, mouse_v = -1;

    bool canvas_to_screen(float x, float y, float* u, float* v)
    {
        if (!nativeHubStartup.active || nativeHubStartup.step != NativeStartup_Placement)
            return nativeMenuScene_Project(x, y, u, v);
        float left, right, top, bottom;
        nativeCssOriginal_Viewport(&left, &right, &top, &bottom);
        return nativeCssOriginal_PointToCanvas(left + x * (right-left) / 640,
            top - y * (top-bottom) / 480, u, v);
    }
    bool screen_to_canvas(float u, float v, float* x, float* y)
    {
        if (!nativeHubStartup.active || nativeHubStartup.step != NativeStartup_Placement)
            return nativeMenuScene_Unproject(u, v, x, y);
        float wx, wy, left, right, top, bottom;
        if (!nativeCssOriginal_PointFromCanvas(u, v, &wx, &wy)) return false;
        nativeCssOriginal_Viewport(&left, &right, &top, &bottom);
        *x = (wx-left) * 640 / (right-left); *y = (top-wy) * 480 / (top-bottom);
        return true;
    }

    void update_pointer_cursor()
    {
        bool css_pointer = false;
        for (unsigned port = 0; port < 4; ++port)
            css_pointer |= nativeCssInteraction_PointerPort(port);
        const bool hub_pointer = hub.visible && nativeHubHand_Ready() &&
            (!pointer_mouse || (mouse_u >= 0 && mouse_u < 1 && mouse_v >= 0 && mouse_v < 1));
        const bool play_pointer = nativePlayMenu_PointerActive() && nativeHubHand_Ready();
        const bool hide = SDL_GetMouseFocus() && (hub_pointer || play_pointer || css_pointer);
        if (hide == hand_cursor_hidden) {
            return;
        }
        if (hide) {
            SDL_HideCursor();
        } else {
            SDL_ShowCursor();
        }
        hand_cursor_hidden = hide;
    }

    void show()
    {
        hub.dismissed = false;
        hub.visible = nativeHome_IsSelection() || nativeHome_IsPractice();
        if (hub.visible) nativeMenuScene_Load();
        if (hub.visible && !nativeHubHand_Ready()) nativeHubHand_Load(nullptr);
        hub.region_count = 0;
        nativeHub_Focus(nullptr, 0);
        if (auto* context = aurora::rmlui::get_context()) {
            if (auto* focused = context->GetFocusElement()) {
                focused->Blur();
            }
        }
    }
}
bool nativeHub_SaveProfile()
{
    if (!*hub.name || strpbrk(hub.name, "\r\n\t") || std::strspn(hub.name, " ") == std::strlen(hub.name)) {
        return false;
    }
    char root_buffer[512], path[560], temporary[568];
    const char* root = nativeHubCatalog_Root(root_buffer);
    char directory[512];
    if (!root || std::snprintf(directory, sizeof(directory), "%s", root) >= int(sizeof(directory)) ||
        !SDL_CreateDirectory(nativePaths_ToNative(directory))) {
        return false;
    }
    std::snprintf(path, sizeof(path), "%s/hub-profile.txt", root);
    std::snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    FILE* file = std::fopen(temporary, "wb");
    if (!file) {
        return false;
    }
    bool ok = std::fprintf(file, "%s\n%s\n", hub.name, hub.bio) > 0;
    ok = std::fclose(file) == 0 && ok;
    ok = ok &&
         MoveFileExA(temporary, path,
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (ok) {
        std::snprintf(hub.public_name, sizeof(hub.public_name), "%s",
                      hub.name);
    }
    return ok;
}
namespace {
    bool load_profile()
    {
        char root_buffer[512], path[560];
        const char* root = nativeHubCatalog_Root(root_buffer);
        if (!root) {
            return false;
        }
        std::snprintf(path, sizeof(path), "%s/hub-profile.txt", root);
        FILE* file = std::fopen(path, "rb");
        if (!file) {
            return false;
        }
        char name[35]{}, bio[257]{};
        bool loaded = false;
        if (std::fgets(name, sizeof(name), file) && std::strchr(name, '\n')) {
            name[std::strcspn(name, "\r\n")] = 0;
            if (*name && std::strlen(name) < sizeof(hub.name)) {
                std::snprintf(hub.name, sizeof(hub.name), "%s", name);
                loaded = true;
            }
            size_t bytes = std::fread(bio, 1, sizeof(bio) - 1, file);
            if (bytes) {
                if (bytes && bio[bytes - 1] == '\n') bio[--bytes] = 0;
                if (bytes && bio[bytes - 1] == '\r') bio[--bytes] = 0;
                std::snprintf(hub.bio, sizeof(hub.bio), "%s", bio);
            }
        }
        std::fclose(file);
        return loaded;
    }
    void reload_catalog()
    {
        char selected[512]{};
        NativeContentId id{};
        if (hub.selected >= 0 &&
            unsigned(hub.selected) < nativeHubFighterCount)
        {
            id = nativeHubFighters[hub.selected].id;
            std::snprintf(selected, sizeof(selected), "%s",
                          nativeHubFighters[hub.selected].draft);
        }
        if (!nativeHubCatalog_Load()) {
            nativeHub_Notice(
                "Some fighters could not be read. Your files have been kept.");
        }
        hub.selected = nativeHubFighterCount ? 0 : -1;
        for (unsigned i = 0; i < nativeHubFighterCount; ++i) {
            if ((*selected &&
                 !std::strcmp(selected, nativeHubFighters[i].draft)) ||
                (nativeHubFighters[i].installed &&
                 !std::memcmp(&id, &nativeHubFighters[i].id, sizeof(id))))
            {
                hub.selected = int(i);
            }
        }
        hub.first_fighter = std::min(
            hub.first_fighter,
            int((nativeHubFighterCount ? nativeHubFighterCount - 1 : 0) / 14 *
                14));
    }
} // namespace

extern "C" void nativeHub_OpenWorkshop(const char* path)
{
    nativeHub_Focus(nullptr, 0);
    nativeShellWorkshop_Open(path, NativeWorkshopOrigin::Hub);
    hub.returning_from_tool = nativeShellWorkshop_IsOpen();
    hub.visible = !hub.returning_from_tool;
}

namespace {
    void queue(HubAction action, int value = 0, const char* peer = nullptr,
               const char* name = nullptr, const char* account = nullptr)
    {
        if (hub.pending_action || nativeMenuScene_Active()) {
            return;
        }
        hub.pending_action = unsigned(action);
        hub.pending_value = value;
        std::snprintf(hub.pending_peer, sizeof(hub.pending_peer), "%s",
                      peer ? peer : "");
        std::snprintf(hub.pending_name, sizeof(hub.pending_name), "%s",
                      name ? name : "");
        std::snprintf(hub.pending_account, sizeof(hub.pending_account), "%s", account ? account : "");
    }
    void click(unsigned port = 255)
    {
        for (unsigned i = hub.region_count; i > 0; --i) {
            const auto& r = hub.regions[i - 1];
            if (nativeHub_Hover(r.x, r.y, r.w, r.h)) {
                if (r.enabled) {
                    int value = r.value;
                    if (r.action == HubAction::PickStage) {
                        const unsigned seat = port < 4 ? port : hub.stage_seat;
                        value += int(seat*256);
                    } else if ((r.action == HubAction::ConfirmStage ||
                                r.action == HubAction::WithdrawStage) &&
                               port < 4 && unsigned(value)/256 != port) return;
                    queue(r.action, value, r.peer, r.peer_name, r.account);
                }
                return;
            }
        }
        nativeHub_Focus(nullptr, 0);
    }
    unsigned previous_character(const char* text, unsigned caret)
    {
        if (!caret) {
            return 0;
        }
        --caret;
        while (caret && (text[caret] & 0xC0) == 0x80) {
            --caret;
        }
        return caret;
    }
    unsigned next_character(const char* text, unsigned caret)
    {
        unsigned length = unsigned(std::strlen(text));
        if (caret == length) {
            return length;
        }
        ++caret;
        while (caret < length && (text[caret] & 0xC0) == 0x80) {
            ++caret;
        }
        return caret;
    }
    void key(SDL_Keycode key, SDL_Keymod modifiers)
    {
        if (nativeHubNotice_BlocksInput()) { nativeHubNotice_Dismiss(key == SDLK_X); return; }
        if (nativeHubProfiles_Key(key)) return;
        if (key == SDLK_ESCAPE) {
            if (hub.field) {
                nativeHub_Focus(nullptr, 0);
                return;
            }
            queue(HubAction::BackInput);
            return;
        }
        if (!hub.field) {
            if (key == SDLK_RETURN || key == SDLK_SPACE) {
                click();
            }
            return;
        }
        char* field = hub.field;
        unsigned length = unsigned(std::strlen(field));
        hub.caret = std::min(hub.caret, length);
        if (key == SDLK_RETURN) {
            if (nativeHubProfiles_OwnsField(field)) { nativeHub_Focus(nullptr,0); return; }
            HubAction action = HubAction::None;
            if (field == hub.letter_body) {
                if (modifiers & SDL_KMOD_CTRL) action = HubAction::SendLetter;
                else nativeHub_EnterText("\n");
            } else if (field == hub.bio && (modifiers & SDL_KMOD_SHIFT)) {
                nativeHub_EnterText("\n");
            } else if (field == hub.social_handle) {
                action = HubAction::SocialLookup;
            } else if (nativeHubStartup.active && nativeHubStartup.step == NativeStartup_Profile) {
                action = HubAction::StartupNext;
            } else if ((field == nativeHubPortrait_TileName() || field == nativeHubPortrait_FrameText())) {
                nativeHub_Focus(nullptr,0);
            } else if (field == hub.letter_to) {
                nativeHub_Focus(hub.letter_subject, sizeof(hub.letter_subject));
            } else if (field == hub.letter_subject) {
                nativeHub_Focus(hub.letter_body, sizeof(hub.letter_body));
            } else if (hub.page == NativeHubPage_Account || hub.page == NativeHubPage_OnlineSettings) {
                action = HubAction::AccountSubmit;
            } else if (field == hub.chat) {
                action = HubAction::SendChat;
            } else if (field == hub.room_chat) {
                action = HubAction::SendRoomChat;
            } else if (field == hub.code) {
                action = HubAction::Join;
            } else if (field == hub.lobby_title) {
                action = hub.page == NativeHubPage_LobbyRules ? HubAction::RuleLobbyNameSave
                                                              : HubAction::CreateNamedLobby;
            } else if (field == hub.lobby_password) {
                action = hub.page == NativeHubPage_LobbyRules ? HubAction::RuleLobbyPasswordSave
                                                              : HubAction::Join;
            } else if (field == hub.title) {
                action = hub.rename ? HubAction::ApplyRename : HubAction::CreateClone;
            } else {
                action = HubAction::SaveProfile;
            }
            for (unsigned i = 0; action != HubAction::None && i < hub.region_count; ++i) {
                const auto& region = hub.regions[i];
                if (region.enabled && region.action == action) {
                    queue(region.action, region.value, region.peer, region.peer_name, region.account);
                    break;
                }
            }
            return;
        }
        if (key == SDLK_LEFT) {
            hub.caret = previous_character(field, hub.caret);
        }
        if (key == SDLK_RIGHT) {
            hub.caret = next_character(field, hub.caret);
        }
        if ((key == SDLK_UP || key == SDLK_DOWN) && (field == hub.letter_body || field == hub.bio)) {
            hub.caret = nativeHub_TextCaret(field, hub.caret, key == SDLK_UP ? -1 : 1, 376);
        }
        if (key == SDLK_HOME) {
            hub.caret = 0;
        }
        if (key == SDLK_END) {
            hub.caret = length;
        }
        if (key == SDLK_A && (modifiers & SDL_KMOD_CTRL)) {
            hub.select_all = true;
            return;
        }
        if ((key == SDLK_C || key == SDLK_X) && (modifiers & SDL_KMOD_CTRL) &&
            hub.select_all)
        {
            if (field != hub.account_recovery) SDL_SetClipboardText(field);
            if (key == SDLK_X) {
                field[0] = 0;
                hub.caret = 0;
                hub.select_all = false;
            }
            return;
        }
        if ((key == SDLK_BACKSPACE || key == SDLK_DELETE) && hub.select_all) {
            field[0] = 0;
            hub.caret = 0;
            hub.select_all = false;
            return;
        }
        if (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_HOME ||
            key == SDLK_END)
        {
            hub.select_all = false;
        }
        if (key == SDLK_BACKSPACE && hub.caret) {
            unsigned start = previous_character(field, hub.caret);
            std::memmove(field + start, field + hub.caret,
                         length - hub.caret + 1);
            hub.caret = start;
        }
        if (key == SDLK_DELETE && hub.caret < length) {
            unsigned end = next_character(field, hub.caret);
            std::memmove(field + hub.caret, field + end, length - end + 1);
        }
        if (key == SDLK_V && (modifiers & SDL_KMOD_CTRL)) {
            char* text = SDL_GetClipboardText();
            nativeHub_EnterText(text);
            SDL_free(text);
        }
    }
}
void nativeHub_Focus(char* field, unsigned capacity)
{
    if (hub.field != field) { nativeHubProfiles_CommitField(); }
    hub.field = field;
    hub.field_capacity = capacity;
    hub.caret = field ? unsigned(std::strlen(field)) : 0;
    hub.select_all = false;
    if (field && !wants_text) {
        int count = 0;
        SDL_Window** windows = SDL_GetWindows(&count);
        if (windows && count > 0) {
            text_window = windows[0];
        }
        SDL_free(windows);
        if (text_window) {
            SDL_StartTextInput(text_window);
        }
    } else if (!field && wants_text && text_window) {
        SDL_StopTextInput(text_window);
    }
    wants_text = field != nullptr;
}

bool nativeHub_Hover(float x, float y, float w, float h)
{
    return !hub.passive_page && hub.pointer_x >= x && hub.pointer_x < x + w && hub.pointer_y >= y &&
           hub.pointer_y < y + h;
}
void nativeHub_Region(const char* id, float x, float y, float w, float h,
                      HubAction action, int value, bool enabled,
                      const char* peer, const char* name, const char* account)
{
    if (hub.passive_page || nativeMenuScene_Active()) return;
    if (hub.region_count == sizeof(hub.regions) / sizeof(hub.regions[0])) {
        return;
    }
    HubRegion& r = hub.regions[hub.region_count++];
    r = { x, y, w, h, action, value, {}, {}, {}, {}, enabled };
    std::snprintf(r.id, sizeof(r.id), "%s", id);
    std::snprintf(r.peer, sizeof(r.peer), "%s", peer ? peer : "");
    std::snprintf(r.peer_name, sizeof(r.peer_name), "%s", name ? name : "");
    std::snprintf(r.account, sizeof(r.account), "%s", account ? account : "");
}
void nativeHub_Panel(float x, float y, float w, float h)
{
    nativeMenuSkin_Panel(x, y, w, h, 0xC2BEC7FF, 0x09080EDC);
}
void nativeHub_Button(const char* id, const char* label, float x, float y,
                      float w, float h, HubAction action, int value,
                      bool selected, bool enabled, const char* peer,
                      const char* name, const char* account)
{
    bool hover = nativeHub_Hover(x, y, w, h) && enabled;
    bool active = enabled && (selected || hover);
    nativeMenuSkin_Button(label, x, y, w, h, std::min(nativeHubStartup.active ? 20.0f : 13.0f, h * .4f), active, enabled);
    nativeHub_Region(id, x, y, w, h, action, value, enabled, peer, name, account);
}
void nativeHub_ChangePage(NativeHubPage page, bool backwards)
{
    if (hub.page != page) {
        nativeHubProfiles_Leave(page);
        if ((hub.page == NativeHubPage_Account || hub.page == NativeHubPage_OnlineSettings)) nativeHubAccount_Leave();
        if (hub.page == NativeHubPage_CreateLobby && !hub.lobby_invite_queued)
            hub.lobby_invite_to[0] = 0;
        hub.motion_from = hub.page;
        BOOL animations = TRUE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0);
        if (hub.visible && SDL_GetHintBoolean("FREAK_MELEE_MENU_MOTION", animations))
            nativeMenuScene_Start(backwards);
        hub.previous = hub.page;
        hub.page = page;
    }
    nativeHub_Focus(nullptr, 0);
    hub.region_count = 0;
    hub.rename = false;
}
extern "C" void nativeHub_Notice(const char* text)
{
    std::snprintf(hub.notice, sizeof(hub.notice), "%s", text ? text : "");
    hub.notice_until = SDL_GetTicks() + 8000;
}
extern "C" unsigned nativeHub_LocalPlayers(void) { return unsigned(hub.local_players); }
extern "C" const char* nativeHub_LocalName(void)
{
    return hub.public_name;
}
extern "C" const char* nativeHub_NoticeText(void)
{
    return SDL_GetTicks() < hub.notice_until ? hub.notice : "";
}
extern "C" bool nativeHub_OpenFighterDelivery(const NativeContentId* fighter,
                                              const char* recipient)
{
    if (!fighter || !nativeHome_IsSelection() ||
        !nativeOnlineSession_Presence())
    {
        return false;
    }
    reload_catalog();
    const NativeHubFighter* found = nullptr;
    for (unsigned i = 0; i < nativeHubFighterCount; ++i) {
        if (nativeHubFighters[i].installed &&
            !std::memcmp(&nativeHubFighters[i].id, fighter, sizeof(*fighter)))
        {
            found = &nativeHubFighters[i];
            break;
        }
    }
    if (!found) {
        return false;
    }
    const auto* presence = nativeOnlineSession_Presence();
    const NativeSignalingParticipant* target = nullptr;
    if (recipient && *recipient) {
        for (unsigned i = 0; i < presence->participant_count; ++i) {
            const auto* candidate = &presence->participants[i];
            if (!std::strcmp(candidate->peer_id, recipient) &&
                std::strcmp(recipient, nativeOnlineSession_LocalPeerId()))
            {
                target = candidate;
                break;
            }
        }
        if (!target) {
            return false;
        }
    }
    hub.gift_id = *fighter;
    std::snprintf(hub.gift_title, sizeof(hub.gift_title), "%s", found->title);
    std::snprintf(hub.recipient, sizeof(hub.recipient), "%s",
                  target ? target->peer_id : "");
    std::snprintf(hub.recipient_name, sizeof(hub.recipient_name), "%s",
                  target ? target->name : "");
    show();
    hub.send_from_css = true;
    hub.send_to_friends = false;
    unsigned recipient_row = 0;
    for (unsigned i = 0; target && &presence->participants[i] != target; ++i) {
        if (std::strcmp(presence->participants[i].peer_id,
                        nativeOnlineSession_LocalPeerId()))
        {
            ++recipient_row;
        }
    }
    hub.recipient_scroll = int(recipient_row / 7 * 7);
    nativeHub_ChangePage(NativeHubPage_Send);
    return true;
}
void nativeHub_Activate(HubAction action, int value)
{
    const bool input_back = action == HubAction::BackInput;
    if (input_back) action = HubAction::Back;
    if (hub.delete_confirmation && action != HubAction::ConfirmDeleteFighter &&
        action != HubAction::Cancel && action != HubAction::Back) return;
    lbAudioAx_80024030(action == HubAction::Back ? 0 : 1);
    if (nativeHubPortrait_Activate(action,value)) return;
    if (nativeHubStartup_Activate(action, value)) return;
    if (nativeHubProfiles_Activate(action,value)) return;
    if (nativeHubDefaults_Activate(action)) return;
    if (nativeHubQuickStage_Activate(action,value)) return;
    if (nativeHubLobbies_Activate(action,value)) return;
    if (nativeHubAccount_Activate(action,value)) return;
    if (nativeHubSocial_Activate(action,value)) return;
    if (nativeHubNews_Activate(action,value)) return;
    if (nativeHubRules_Activate(action,value)) return;
    if (nativeHubCostumes_Activate(action,value)) return;
    if (nativeHubPackages_Activate(action,value)) return;
    if (input_back && hub.page <= NativeHubPage_Settings && !hub.delete_confirmation && !hub.rename) {
        nativeHubNotice_Show("Quit game", "Exit Freak Melee?", {
            .id = "quit-game",
            .action = "Quit",
            .dismissed = [](void*, bool quit) { if (quit) gmMain_ExitRequested = true; },
            .cancel = "Cancel",
            .delay_ms = 100,
        });
        return;
    }
    if (nativeHubSettings_Activate(action,value)) return;
    if (action >= HubAction::QuickPlay && action <= HubAction::Settings) {
        nativeHub_ChangePage(static_cast<NativeHubPage>(
            unsigned(action) - unsigned(HubAction::QuickPlay)));
        return;
    }
    char path[512]{};
    switch (action) {
    case HubAction::ToggleCustomModels:
        if (!nativePresentation_SetCustomModels(!nativePresentation_CustomModels()))
            nativeHub_Notice("Could not save the appearance setting.");
        break;
    case HubAction::Profile:
        hub.profile_self = true;
        nativeHub_ChangePage(NativeHubPage_Profile);
        break;
    case HubAction::Back:
        if (hub.delete_confirmation) {
            hub.delete_confirmation = false;
        } else if (hub.rename) {
            hub.rename = false;
            nativeHub_Focus(nullptr, 0);
        } else if (hub.page == NativeHubPage_Send && hub.send_from_css) {
            hub.send_from_css = false;
            hub.dismissed = true;
            hub.visible = false;
        } else if (hub.page == NativeHubPage_QuickStage ||
                   hub.page == NativeHubPage_PracticeOpponent) {
            hub.dismissed = true;
            hub.visible = false;
        } else if (hub.page == NativeHubPage_Letter || hub.page == NativeHubPage_ComposeLetter) {
            nativeHub_ChangePage(NativeHubPage_Inbox, true);
        } else if (hub.page == NativeHubPage_SocialProfile) {
            nativeHub_ChangePage(NativeHubPage_Friends, true);
        } else if (hub.page == NativeHubPage_Account || hub.page == NativeHubPage_Controls) {
            nativeHub_ChangePage(NativeHubPage_Settings, true);
        } else if (hub.page == NativeHubPage_RoomChat && hub.opened_from_play) {
            hub.dismissed = true;
            hub.visible = false;
        } else if (hub.page == NativeHubPage_RoomChat || hub.page == NativeHubPage_CreateLobby) {
            nativeHub_ChangePage(hub.page == NativeHubPage_CreateLobby && *hub.lobby_invite_to ?
                NativeHubPage_SocialProfile : NativeHubPage_Lobbies, true);
        } else if (hub.opened_from_play && hub.page <= NativeHubPage_Settings) {
            hub.dismissed = true;
            hub.visible = false;
            nativeHub_Focus(nullptr, 0);
        } else {
            nativeHub_ChangePage(hub.page == NativeHubPage_Profile ||
                                         hub.page == NativeHubPage_Clone ||
                                         hub.page == NativeHubPage_Send
                                     ? hub.previous
                                     : NativeHubPage_Workshop, true);
        }
        break;
    case HubAction::Close:
        if ((hub.page == NativeHubPage_Account || hub.page == NativeHubPage_OnlineSettings)) nativeHubAccount_Leave();
        if (hub.page == NativeHubPage_CreateLobby && !hub.lobby_invite_queued)
            hub.lobby_invite_to[0] = 0;
        hub.dismissed = true;
        hub.visible = false;
        nativeHub_Focus(nullptr, 0);
        break;
    case HubAction::Fighter:
        hub.selected = value;
        break;
    case HubAction::Previous:
        hub.first_fighter = std::max(0, hub.first_fighter - 14);
        break;
    case HubAction::Next:
        hub.first_fighter = std::min(int(nativeHubFighterCount / 14 * 14),
                                     hub.first_fighter + 14);
        break;
    case HubAction::NewClone:
        nativeHub_ChangePage(NativeHubPage_Clone);
        hub.template_kind = Ft_Kind_Mario;
        std::snprintf(hub.title, sizeof(hub.title), "Mario");
        break;
    case HubAction::StockTemplate:
        nativeHub_Focus(nullptr, 0);
        hub.template_kind = value;
        std::snprintf(hub.title, sizeof(hub.title), "%s",
                      nativeFighterProject_StockBaseName(
                          static_cast<FighterKind>(value)));
        break;
    case HubAction::CreateClone:
        nativeHub_Focus(nullptr, 0);
        if (nativeHubCatalog_CreateStockDraft(
                static_cast<FighterKind>(hub.template_kind), hub.title, path) &&
            nativeHubCatalog_PublishDraft(path, NativeHubPublish::InstallAndPlace))
        {
            reload_catalog();
            nativeHub_ChangePage(NativeHubPage_Workshop);
            for (unsigned i = 0; i < nativeHubFighterCount; ++i) {
                if (!std::strcmp(path, nativeHubFighters[i].draft)) {
                    hub.selected = int(i);
                }
            }
            nativeHub_Notice("Fighter added to your roster. Edit it or head "
                             "into practice.");
        } else {
            reload_catalog();
            nativeHub_Notice("Could not finish cloning. Any completed draft "
                             "remains in the Workshop.");
        }
        break;
    case HubAction::Edit:
        if (nativeHubCatalog_MakeEditable(unsigned(hub.selected), path)) {
            nativeHub_OpenWorkshop(path);
        } else {
            nativeHub_Notice(
                "Could not open an editable copy of this fighter.");
        }
        break;
    case HubAction::CopyFighter:
        if (hub.selected >= 0) {
            char name[64];
            std::snprintf(name, sizeof(name), "%.55s copy",
                          nativeHubFighters[hub.selected].title);
            if (nativeHubCatalog_Copy(unsigned(hub.selected), name, path)) {
                reload_catalog();
                nativeHub_Notice("Independent fighter copy created.");
            } else {
                nativeHub_Notice("Could not copy this fighter.");
            }
        }
        break;
    case HubAction::RenameFighter:
        if (hub.selected >= 0) {
            hub.rename = true;
            std::snprintf(hub.title, sizeof(hub.title), "%s",
                          nativeHubFighters[hub.selected].title);
            nativeHub_Focus(hub.title, sizeof(hub.title));
        }
        break;
    case HubAction::DeleteFighter:
        if (nativeHome_IsSelection() && hub.selected >= 0 &&
            unsigned(hub.selected) < nativeHubFighterCount) {
            hub.rename = false;
            nativeHub_Focus(nullptr, 0);
            hub.delete_confirmation = true;
            hub.pointer_x = 267;
            hub.pointer_y = 276;
        }
        break;
    case HubAction::ConfirmDeleteFighter:
        if (hub.delete_confirmation) {
            const int selected = hub.selected;
            hub.delete_confirmation = false;
            if (selected >= 0 && nativeHubDelete_Fighter(unsigned(selected))) {
                reload_catalog();
                hub.selected = nativeHubFighterCount ?
                    std::min(selected, int(nativeHubFighterCount) - 1) : -1;
                hub.first_fighter = hub.selected >= 0 ? hub.selected / 14 * 14 : 0;
                nativeHub_Notice("Fighter deleted.");
            } else {
                reload_catalog();
                nativeHubNotice_Show("Could not finish deleting", "Close any program using the fighter's files, then reopen Workshop to retry.");
            }
        }
        break;
    case HubAction::ApplyRename:
        nativeHub_Focus(nullptr, 0);
        if (nativeHubCatalog_Rename(unsigned(hub.selected), hub.title)) {
            hub.rename = false;
            reload_catalog();
            nativeHub_Notice("Fighter renamed.");
        } else {
            nativeHub_Notice("Could not rename this fighter.");
        }
        break;
    case HubAction::Cancel:
        hub.rename = false;
        hub.delete_confirmation = false;
        nativeHub_Focus(nullptr, 0);
        break;
    case HubAction::Practice:
        hub.dismissed = true;
        hub.visible = false;
        nativeHub_Focus(nullptr, 0);
        break;
    case HubAction::PracticeOpponentPage:
        hub.first_practice_opponent = std::max(0, value);
        break;
    case HubAction::PracticeOpponent: {
        if (value < -1 || (value >= 0 && (unsigned(value) >= nativeHubFighterCount ||
            !nativeHubFighters[value].installed))) break;
        const auto* package = value < 0 ? nullptr : &nativeHubFighters[value].id;
        if (!nativeHome_SetPracticeOpponent(package)) {
            nativeHub_Notice("Could not change the practice opponent.");
            break;
        }
        hub.dismissed = true;
        hub.visible = false;
        break;
    }
    case HubAction::EditLayout:
        nativeShellCssOriginal_Open();
        hub.returning_from_tool = nativeShellCssOriginal_IsEditing();
        hub.visible = !hub.returning_from_tool;
        break;
    case HubAction::Selection:
        if (nativeHome_IsSelection() || nativeHome_ReturnToSelection()) {
            hub.enter_lobby_css = !nativeHome_IsSelection();
            hub.dismissed = true;
            hub.visible = false;
        }
        break;
    case HubAction::FieldName:
        nativeHub_Focus(hub.name, sizeof(hub.name));
        break;
    case HubAction::FieldSocialHandle: nativeHub_Focus(hub.social_handle, sizeof(hub.social_handle)); break;
    case HubAction::FieldLetterTo: nativeHub_Focus(hub.letter_to, sizeof(hub.letter_to)); break;
    case HubAction::FieldLetterSubject: nativeHub_Focus(hub.letter_subject, sizeof(hub.letter_subject)); break;
    case HubAction::FieldLetterBody: nativeHub_Focus(hub.letter_body, sizeof(hub.letter_body)); break;
    case HubAction::FieldAccountHandle:
        nativeHub_Focus(hub.account_handle, sizeof(hub.account_handle));
        break;
    case HubAction::FieldAccountRecovery:
        nativeHub_Focus(hub.account_recovery, sizeof(hub.account_recovery));
        break;
    case HubAction::FieldBio:
        nativeHub_Focus(hub.bio, sizeof(hub.bio));
        break;
    case HubAction::FieldChat:
        nativeHub_Focus(hub.chat, sizeof(hub.chat));
        break;
    case HubAction::FieldRoomChat:
        nativeHub_Focus(hub.room_chat, sizeof(hub.room_chat));
        break;
    case HubAction::FieldCode:
        nativeHub_Focus(hub.code, sizeof(hub.code));
        break;
    case HubAction::FieldLobbyTitle:
        nativeHub_Focus(hub.lobby_title, sizeof(hub.lobby_title));
        break;
    case HubAction::FieldTitle:
        nativeHub_Focus(hub.title, sizeof(hub.title));
        break;
    case HubAction::PortraitFrame:
        nativeHub_Focus(nativeHubPortrait_FrameText(),32);
        break;
    case HubAction::PortraitTileName:
        nativeHub_Focus(nativeHubPortrait_TileName(),64);
        break;
    case HubAction::EditPortrait:
        if (hub.selected>=0 && unsigned(hub.selected)<nativeHubFighterCount && nativeHubFighters[hub.selected].draft[0])
            nativeHubPortrait_Open(nativeHubFighters[hub.selected].draft,0,false);
        break;
    case HubAction::SaveProfile:
        nativeHub_Focus(nullptr, 0);
        nativeHub_Notice(nativeHub_SaveProfile() ? "Profile saved on this PC."
                                        : "Could not save the profile.");
        break;
    case HubAction::SendChat:
        if (nativeChat_Send(hub.public_name, hub.chat)) {
            hub.chat[0] = 0;
            hub.caret = 0;
        } else {
            nativeHub_Notice(
                "Chat is unavailable. Your message is still here.");
        }
        break;
    case HubAction::RoomChat:
        nativeHub_ChangePage(NativeHubPage_RoomChat);
        break;
    case HubAction::SendRoomChat:
        if (nativeRoomChat_Post(nativeOnlineSession_Chat(), hub.room_chat)) {
            hub.room_chat[0] = 0;
            hub.caret = 0;
            hub.room_chat_scroll = 0;
        } else nativeHub_Notice("Could not send yet. Your message is still here.");
        break;
    case HubAction::RetryRoomChat:
        if (!nativeRoomChat_Retry(nativeOnlineSession_Chat()))
            nativeHub_Notice("Chat is reconnecting. Try again shortly.");
        break;
    case HubAction::LocalPlayers:
        if (!nativeHubControls_SetPlayers(unsigned(value)))
            nativeHub_Notice("Could not save the local player count.");
        break;
    case HubAction::Create:
    case HubAction::Join:
    case HubAction::Leave:
    case HubAction::StartMatch: {
        if (action == HubAction::Join || action == HubAction::Leave) {
            hub.pending_listing = false;
            hub.lobby_invite_to[0] = 0; hub.lobby_invite_queued = false;
        }
        if (action == HubAction::StartMatch && nativeOnlineSession_Quick()) {
            const auto* quick = nativeOnlineSession_Quick();
            if (!nativeOnlineSession_SearchQuick(quick->state == NativeQuickState_Idle))
                nativeHub_Notice("Could not change the Quick Play search.");
            break;
        }
        auto intent =
            action == HubAction::Create  ? NativeOnlineMenuAction_Create
            : action == HubAction::Join  ? NativeOnlineMenuAction_Join
            : action == HubAction::Leave ? NativeOnlineMenuAction_Leave
                                         : NativeOnlineMenuAction_StartMatch;
        if (action == HubAction::Join) {
            size_t size = std::strlen(hub.code);
            bool valid = size >= 6 && size <= 12;
            for (size_t i = 0; i < size; ++i) {
                valid = valid && ((hub.code[i] >= 'A' && hub.code[i] <= 'Z') ||
                                  (hub.code[i] >= 'a' && hub.code[i] <= 'z') ||
                                  (hub.code[i] >= '0' && hub.code[i] <= '9'));
            }
            if (!valid) {
                nativeHub_Notice(
                    "Enter a lobby code using 6 to 12 letters or numbers.");
                break;
            }
        }
        if (action == HubAction::Create || action == HubAction::Join) {
            if (nativeOnlineSession_State() == NativeLobbySessionState_Failed)
            {
                nativeOnlineSession_Stop();
            }
        }
        nativeHub_Focus(nullptr, 0);
        if (!nativeOnlineMenu_Request(intent, hub.public_name, hub.code,
                                      uint8_t(hub.local_players),
                                      action == HubAction::Join ? hub.lobby_password : nullptr))
        {
            nativeHub_Notice("The lobby is busy. Try again shortly.");
        } else if (action == HubAction::Create || action == HubAction::Join) {
            std::memset(hub.lobby_password, 0, sizeof(hub.lobby_password));
            nativeHub_Activate(HubAction::Selection, 0);
        }
        break;
    }
    case HubAction::ShowProfile: {
        if (*hub.pending_peer) {
            std::snprintf(hub.viewed_name, sizeof(hub.viewed_name), "%s",
                          hub.pending_name);
            std::snprintf(hub.viewed_peer, sizeof(hub.viewed_peer), "%s",
                          hub.pending_peer);
            const char* local = nativeOnlineSession_LocalPeerId();
            hub.profile_self =
                (local && !std::strcmp(hub.pending_peer, local)) ||
                !std::strcmp(hub.pending_peer, nativeChat_LocalPeerId());
            nativeHub_ChangePage(NativeHubPage_Profile);
        }
        break;
    }
    case HubAction::SendFighter:
        if (hub.selected < 0 ||
            unsigned(hub.selected) >= nativeHubFighterCount ||
            !nativeHubFighters[hub.selected].installed)
        {
            break;
        }
        hub.gift_id = nativeHubFighters[hub.selected].id;
        hub.send_from_css = false;
        hub.send_to_friends = nativeHubAccount_View().signed_in && !nativeOnlineSession_Presence();
        hub.fighter_gift_friend[0] = 0;
        hub.recipient_scroll = 0;
        std::snprintf(hub.gift_title, sizeof(hub.gift_title), "%s",
                      nativeHubFighters[hub.selected].title);
        hub.recipient[0] = 0;
        nativeHub_ChangePage(NativeHubPage_Send);
        break;
    case HubAction::RecipientScroll:
        hub.recipient_scroll = std::clamp(hub.recipient_scroll + value, 0, 28);
        break;
    case HubAction::Recipient: {
        const auto* p = nativeOnlineSession_Presence();
        for (unsigned i = 0; p && i < p->participant_count; ++i) {
            if (std::strcmp(p->participants[i].peer_id, hub.pending_peer)) {
                continue;
            }
            std::snprintf(hub.recipient, sizeof(hub.recipient), "%s",
                          hub.pending_peer);
            std::snprintf(hub.recipient_name, sizeof(hub.recipient_name), "%s",
                          hub.pending_name);
            break;
        }
        break;
    }
    case HubAction::ConfirmSend:
        if (nativeOnlineSession_OfferGift(hub.recipient, &hub.gift_id)) {
            if (hub.send_from_css) {
                hub.send_from_css = false;
                hub.dismissed = true;
                hub.visible = false;
            } else {
                nativeHub_ChangePage(NativeHubPage_Workshop);
            }
            nativeHub_Notice("Fighter offered.");
        } else {
            nativeHub_Notice("Could not send yet. Check the recipient's "
                             "connection and try again.");
        }
        break;
    case HubAction::AcceptGift:
        nativeHub_Notice(nativeOnlineSession_RequestGiftAcceptance()
                             ? "Receiving the fighter..."
                             : "Could not accept this delivery.");
        break;
    case HubAction::DeclineGift:
        nativeOnlineSession_DeclineGift();
        break;
    case HubAction::Singles:
    case HubAction::Doubles: {
        unsigned mode = action == HubAction::Singles ? NativeQuickMode_Singles
                                                     : NativeQuickMode_Doubles;
        unsigned players = std::clamp(unsigned(hub.local_players), 1U, mode);
        if (nativeHome_IsPractice() && !nativeHome_ReturnToSelection()) break;
        if (!nativeOnlineSession_EnterQuick(mode, hub.public_name, players)) {
            nativeHub_Notice("Could not open Quick Play.");
            break;
        }
        nativeCssInteraction_SetLocalPlayers(mode==NativeQuickMode_Singles?unsigned(hub.local_players):players);
        nativeHub_Notice("");
        hub.dismissed = true;
        hub.visible = false;
        nativeHub_Focus(nullptr, 0);
        break;
    }
    case HubAction::PeopleScroll:
        if (hub.page == NativeHubPage_RoomChat) {
            const auto* presence = nativeOnlineSession_Presence();
            hub.room_people_scroll = std::clamp(hub.room_people_scroll + value, 0,
                std::max(0, presence ? int(presence->participant_count) - 12 : 0));
            break;
        }
        hub.people_scroll =
            std::clamp(hub.people_scroll + value, 0,
                       std::max(0, int(nativeChat_View()->player_count) - 12));
        break;
    case HubAction::ChatScroll: {
        int& scroll = hub.page == NativeHubPage_RoomChat
                          ? hub.room_chat_scroll : hub.chat_scroll;
        scroll = std::clamp(scroll + value, 0, 64 * 34);
        break;
    }
    default:
        break;
    }
}
extern "C" bool nativeHub_IsVisible(void)
{
    return hub.visible;
}
extern "C" NativeHubPage nativeHub_CurrentPage(void) { return hub.page; }
extern "C" bool nativeHub_ConsumesGameInput(void)
{
    return hub.visible || hub.consumes_input || nativeCssChat_Focused();
}
extern "C" void nativeHub_ReturnToCss(void)
{
    hub.enter_lobby_css = true;
    hub.dismissed = true;
    hub.visible = false;
    nativeHub_ReleasePointer();
}

extern "C" void nativeHub_Tick(void)
{
    if (nativeMatchLaunch_IsDirect()) {
        return;
    }
    hub.consumes_input = hub.visible;
    if (!hub.visible) nativeHubSettings_Input();
    const bool selection = nativeHome_IsSelection();
    const bool practice = nativeHome_IsPractice();
    bool tool = nativeShellWorkshop_IsOpen() || nativeShellCssOriginal_IsEditing();
    hub.consumes_input |= tool &&
        !(nativeShellWorkshop_IsOpen() && nativeShellWorkshop_IsTesting());
    if (!hub.initialized && selection) {
        const bool has_profile = load_profile();
        nativeHubControls_Load();
        nativeHubSettings_Load();
        std::snprintf(hub.public_name, sizeof(hub.public_name), "%s",
                      hub.name);
        reload_catalog();
        // An existing saved layout or installed collection always wins. The
        // empty roster is only the first-run default for an empty
        // installation.
        if (!nativeHubFighterCount) {
            char path[512];
            NativeCssLayout layout{};
            bool missing = false;
            if (nativeCssLayout_DefaultPath(path, sizeof(path)) &&
                !nativeCssLayout_LoadFile(&layout, path, &missing) && missing)
            {
                if (nativeCssLayout_SaveFile(&layout, path)) {
                    nativeCssOriginal_ReloadInstalledFighters();
                }
            }
        }
        hub.initialized = true;
        show();
        nativeHubStartup_Initialize(has_profile);
    }
    if (hub.returning_from_tool && !tool && selection) {
        hub.returning_from_tool = false;
        reload_catalog();
        show();
    }
    if (selection && !hub.selection_before && hub.initialized && !tool) {
        hub.opened_from_play = false;
        if (nativeOnlineSession_Presence() || nativeOnlineSession_Quick() || hub.enter_lobby_css)
            hub.dismissed = true;
        else {
            hub.dismissed = false;
            show();
        }
    }
    if (selection) hub.enter_lobby_css = false;
    hub.selection_before = selection;
    if ((selection || practice) && !tool && nativeHubQuickStage_OpenRound()) {
        show();
        nativeHub_ChangePage(NativeHubPage_QuickStage);
        hub.opened_from_play = true;
    }
    if (hub.page == NativeHubPage_QuickStage) {
        const auto* quick = nativeOnlineSession_Quick();
        if (!quick || quick->state != NativeQuickState_Assigned || quick->phase != 3) {
            nativeHub_ChangePage(NativeHubPage_QuickPlay);
            hub.dismissed = true;
            hub.visible = false;
        }
    }
    hub.visible = hub.initialized && (selection || practice) && !tool && !hub.dismissed;
    nativeHubLobbies_Tick();
    nativeHubAccount_Tick();
    nativeHubSocial_Tick();
    nativeHubStartup_Tick();
    nativeHubProfiles_Tick();
    nativeHubCostumes_Tick();
    nativeHubPackages_Tick();
    nativeHubDefaults_Tick();
    nativeHubNews_Tick();
    nativeCssInteraction_EnablePointer(selection && !tool && !hub.visible);
    if (hub.initialized) {
        nativeChat_Identify(hub.public_name);
    }
    static bool installed_gift_handled;
    NativeNetplayGiftStatus gift{};
    const bool peer_gift = nativeOnlineSession_GiftStatus(true, &gift) &&
                           gift.state == NativeNetplayGift_Installed;
    NativeContentId account_gift{};
    const bool friend_gift = !(peer_gift && !installed_gift_handled) &&
                             nativeHubSocial_TakeFighter(&account_gift);
    if ((peer_gift && !installed_gift_handled) || friend_gift) {
        if (friend_gift) {
            gift = {};
            gift.kind = NativeNetplayGift_Fighter;
            gift.id = account_gift;
        }
        bool placed = gift.kind == NativeNetplayGift_Fighter &&
                      nativeCssOriginal_AddInstalled(&gift.id);
        const NativeContentId empty{};
        if (gift.kind == NativeNetplayGift_Costume &&
            std::memcmp(&gift.added_fighter, &empty, sizeof(empty)))
            nativeCssOriginal_AddInstalled(&gift.added_fighter);
        nativeShellCssOriginal_RefreshInstalledFighters();
        reload_catalog();
        nativeHub_Notice(
            gift.kind == NativeNetplayGift_Costume ? "Costume received."
            : placed ? "Fighter received and added to your roster."
                     : "Fighter received. Use Edit CSS to add its portrait.");
    }
    installed_gift_handled = peer_gift;
    if (selection && !tool && hub.dismissed && !nativeCssChat_Focused() && !nativeHub_IsVisible()) {
        bool held = false, pressed = false;
        for (unsigned port = 0; port < 4; ++port) {
            held |= !HSD_PadCopyStatus[port].err &&
                    (HSD_PadCopyStatus[port].button & PAD_BUTTON_B) != 0;
            pressed |= !HSD_PadCopyStatus[port].err &&
                       (HSD_PadCopyStatus[port].trigger & PAD_BUTTON_B) != 0;
        }
        // B used to close the hub must be released before it can start the
        // hold-to-return gesture on CSS.
        hub.back_frames = held && (pressed || hub.back_frames)
            ? hub.back_frames + 1 : 0;
        if (hub.back_frames >= 30) {
            hub.back_frames = 0;
            show();
        }
    } else {
        hub.back_frames = 0;
    }
    if (practice && !tool && !hub.visible && !nativeOnlineSession_Quick() && gm_GetDbPauseFlag(1)) {
        for (unsigned port = 0; port < 4; ++port) {
            if (!HSD_PadCopyStatus[port].err &&
                (HSD_PadCopyStatus[port].trigger & PAD_TRIGGER_Z)) {
                nativeHub_Open(NativeHubPage_Lobbies);
                break;
            }
        }
    }
    nativePlayMenu_Tick(selection && !tool && !hub.visible,
                       practice && !tool && !hub.visible);
    if (nativeCssChat_Focused()) {
        hub.consumes_input = true;
        for (unsigned port = 0; port < 4; ++port)
            if (!HSD_PadCopyStatus[port].err &&
                (HSD_PadCopyStatus[port].trigger & PAD_BUTTON_B))
                nativeCssChat_Focus(false);
    }
    hub.consumes_input |= hub.visible;
    update_pointer_cursor();
    if (!hub.visible) {
        return;
    }
    if (nativeHubNotice_BlocksInput()) {
        nativeMenuScene_Tick(false);
        hub.pending_action = 0;
        for (unsigned port = 0; port < 4; ++port) {
            const auto& pad = HSD_PadCopyStatus[port];
            if (pad.err || !pad.trigger) continue;
            if (pad.trigger & PAD_BUTTON_X) nativeHubNotice_Dismiss(true);
            else if (pad.trigger & PAD_BUTTON_A) nativeHubNotice_Click(hub.pointer_x, hub.pointer_y);
            else nativeHubNotice_Dismiss();
            break;
        }
        return;
    }
    if (hub.pending_action) {
        auto action = static_cast<HubAction>(hub.pending_action);
        int value = hub.pending_value;
        hub.pending_action = 0;
        nativeHub_Activate(action, value);
    }
    if (!hub.visible) {
        return;
    }
    const bool measuring = nativeHubStartup.active && nativeHubStartup.step >= NativeStartup_Rest &&
                           nativeHubStartup.step <= NativeStartup_Triggers;
    const bool fixed_pointer = measuring && nativeHubStartup.step != NativeStartup_Triggers;
    nativeMenuScene_Tick(hub.page != NativeHubPage_News && !nativeHubProfiles_LockCamera() && !measuring && !nativeHubStartup.testing_input && !nativeHubPortrait_Editing() && !nativeHubDefaults_IsOpen() &&
        !(nativeHubStartup.active && nativeHubStartup.step == NativeStartup_Portrait));
    if (pointer_mouse && !screen_to_canvas(mouse_u, mouse_v, &hub.pointer_x, &hub.pointer_y))
        hub.pointer_x = hub.pointer_y = -100;
    // The hub consumes the same already-normalized sample as original menus.
    // Avoid applying a second deadzone or turning the stick into focus steps.
    hub.pressed = mouse_pressed;
    for (unsigned port = 0; port < 4; ++port) {
        const HSD_PadStatus& pad = HSD_PadCopyStatus[port];
        if (pad.err) {
            continue;
        }
        if (nativeHubStartup.active && nativeHubStartup.step >= NativeStartup_Rest &&
            nativeHubStartup.step <= NativeStartup_Placement && port != nativeHubStartup.port) continue;
        if (nativeHubStartup.active && nativeHubStartup.testing_input) {
            if (pad.trigger & PAD_BUTTON_START) nativeHubStartup_Activate(HubAction::StartupTest,0);
            continue;
        }
        if (nativeHubProfiles_Controller(port,pad)) continue;
        if (nativeHubPortrait_Controller(pad)) continue;
        if (hub.page == NativeHubPage_QuickStage && port < nativeOnlineSession_LocalPlayers() &&
            (pad.trigger || pad.stickX || pad.stickY)) hub.stage_seat = port;
        float x = pad.stickX, y = pad.stickY, magnitude = x * x + y * y;
        if (!fixed_pointer && magnitude >= 200) {
            pointer_mouse = false;
            float scale = (magnitude - 200) / std::sqrt(magnitude) * .0016f;
            hub.pointer_x =
                std::clamp(hub.pointer_x + x * scale, 4.0f, 632.0f);
            hub.pointer_y =
                std::clamp(hub.pointer_y - y * scale, 4.0f, 470.0f);
        }
        if (nativeHubStartup.active && nativeHubStartup.step == NativeStartup_Controller &&
            (pad.trigger & PAD_BUTTON_A) &&
            (!nativeHubStartup.controller_claimed || nativeHubStartup.port != port)) {
            nativeHubStartup_Activate(HubAction::StartupPort, port);
        } else if (pad.trigger & PAD_BUTTON_B) {
            if (hub.field) {
                nativeHub_Focus(nullptr, 0);
            } else {
                queue(HubAction::BackInput);
            }
        } else if (pad.trigger & PAD_BUTTON_A) {
            click(port);
        } else if (fixed_pointer && (pad.trigger & PAD_BUTTON_START)) {
            queue(HubAction::StartupNext);
        } else if (pad.trigger & PAD_BUTTON_START && hub.page == NativeHubPage_Lobbies) {
            queue(HubAction::Practice);
        }
        hub.pressed |= (pad.button & PAD_BUTTON_A) != 0;
        if (hub.page != NativeHubPage_QuickStage && !nativeHubStartup.active) break;
    }
    nativeHubSettings_Input();
    nativeHubStartupTriggers_Update();
    nativeHubNews_Input();
    nativeHubQuickStage_Tick();
    if (nativeHubStartup.active && nativeHubStartup.step == NativeStartup_Placement) nativeHubStartupStamp_Move();
}
extern "C" void nativeHub_Draw(void)
{
    if (scenery_preview && nativeMenuScenery_Draw()) { hub.region_count = 0; return; }
    if (!hub.visible) {
        nativePlayMenu_DrawPractice();
        return;
    }
    if (nativeHubStartup.active && nativeHubStartup.step == NativeStartup_Placement) return;
    if (!hub.fonts) {
        nativeMenuFont_Acquire();
        nativeMenuSkin_Acquire();
        nativeMenuTile_Acquire();
        hub.fonts = true;
    }
    const bool editing_profile = hub.page == NativeHubPage_Profile && hub.profile_self;
    const char* caption = nativeHubStartup.active ? "First startup" : nativeHubPortrait_Editing() ? "Portrait & CSS tile" : hub.page == NativeHubPage_Profile
        ? (editing_profile ? "Profile" : hub.viewed_name)
        : page_names[unsigned(hub.page)];
    const bool news_page = hub.page == NativeHubPage_News;
    const bool settings_page = nativeHubSettings_Page(hub.page) || editing_profile;
    const bool standalone = news_page || settings_page;
    NativeMenuFrame frame = nativeHubStartup.active || nativeHubPortrait_Editing() ? NativeMenuFrame_Bare
        : news_page ? NativeMenuFrame_Backdrop : nativeHubRules_Page(hub.page) ? NativeMenuFrame_Rules : settings_page ? NativeMenuFrame_Options : NativeMenuFrame_Hub;
    if (!nativeMenuScene_Begin(caption,frame,nativeHubRules_Data(),nativeHubRules_Preferences())) return;
    if (nativeHubStartup.active || nativeHubPortrait_Editing()) nativeMenuScenery_Draw();
    Mtx canvas; Mtx44 projection;
    nativeMenuScene_View(false, false, canvas, projection);
    GXSetProjection(projection, GX_PERSPECTIVE);
    nativeMenuPaint_Begin(canvas);
    hub.region_count = 0;
    for (unsigned i = 0; !nativeHubStartup.active && !nativeHubPortrait_Editing() && !standalone && i < 7; ++i) {
        const float positions[] = {21,33,18,29,41,21,31};
        const float widths[] = {146,113,149,110,112,146,120};
        const float heights[] = {31,32,30,33,30,34,31};
        float y = 88 + i * 38;
        bool selected = unsigned(hub.page) == i ||
            (hub.page == NativeHubPage_Controls && i == NativeHubPage_Settings) ||
            ((hub.page == NativeHubPage_RoomChat || hub.page == NativeHubPage_CreateLobby) && i == NativeHubPage_Lobbies);
        bool hover = nativeHub_Hover(positions[i],y,widths[i],heights[i]);
        nativeMenuScene_DrawRibbon(i, canvas,positions[i],y,widths[i],heights[i], selected || hover, page_names[i]);
        nativeMenuPaint_Begin(canvas);
        char id[40];
        std::snprintf(id, sizeof(id), "nav-%u", i);
        nativeHub_Region(
            id,positions[i],y,widths[i],heights[i],
            static_cast<HubAction>(unsigned(HubAction::QuickPlay) + i));
    }
    if (nativeMenuScene_Active()) {
        Mtx view;
        Mtx44 projection;
        hub.passive_page = true;
        if (nativeMenuScene_View(true, true, view, projection)) {
            GXSetProjection(projection, GX_PERSPECTIVE);
            nativeMenuPaint_Begin(view);
            nativeHub_RenderPage(hub.motion_from);
        }
        if (nativeMenuScene_View(true, false, view, projection)) {
            GXSetProjection(projection, GX_PERSPECTIVE);
            nativeMenuPaint_Begin(view);
        } else nativeMenuPaint_Begin(canvas);
        nativeHub_RenderPage(hub.page);
        hub.passive_page = false;
        nativeMenuPaint_Begin(canvas);
    } else nativeHub_RenderPage(hub.page);
    if (!nativeHubStartup.active && !nativeHubPortrait_Editing() && !hub.delete_confirmation && !standalone)
        nativeHubNews_Ticker();
    if (nativeHubStartup.active) nativeHubStartup_RenderFrame();
    else if (!nativeHubPortrait_Editing() && SDL_GetTicks() < hub.notice_until && *hub.notice)
        nativeMenuPaint_Text(hub.notice, standalone ? 40 : 175, standalone ? 470 : 414, standalone ? 560 : 425, 11, white);
    else if (!nativeHubPortrait_Editing() && (hub.page == NativeHubPage_Account || hub.page == NativeHubPage_OnlineSettings || nativeHubSocial_Page(hub.page)))
        nativeMenuPaint_Text(nativeHubAccount_Status(), 175, 414, 425, 11, white);
    if (!nativeHubStartup.active && !nativeHubPortrait_Editing() && !hub.delete_confirmation && !news_page && !nativeHubProfiles_Page(hub.page) && !nativeHubRules_Page(hub.page) &&
        hub.page != NativeHubPage_Costumes && !nativeHubPackages_Page(hub.page))
        nativeHub_RenderSession();
    nativeHubDefaults_Render();
    nativeHubHand_Draw(hub.pointer_x, hub.pointer_y, hub.pressed, canvas);
    nativeHubQuickStage_DrawCursor(canvas);
    nativeMenuPaint_Begin(canvas);
    nativePlayMenu_DrawCountdown();
    nativeHubNotice_Draw();
    nativeMenuPaint_End();
    nativeMenuPortraitCapture_Draw();
    nativeMenuScene_End();
}
extern "C" void nativeHub_MovePointer(int x, int y)
{
    auto* context = aurora::rmlui::get_context();
    if (!context) {
        return;
    }
    auto size = context->GetDimensions();
    float scale = std::min(size.x / 640.0f, size.y / 480.0f);
    if (scale <= 0) {
        return;
    }
    mouse_u = (x - (size.x - 640 * scale) * .5f) / (640 * scale);
    mouse_v = (y - (size.y - 480 * scale) * .5f) / (480 * scale);
    pointer_mouse = true;
    if (!screen_to_canvas(mouse_u, mouse_v, &hub.pointer_x, &hub.pointer_y))
        hub.pointer_x = hub.pointer_y = -100;
}
extern "C" void nativeHub_ClickAt(int x, int y, int button)
{
    nativeHub_MovePointer(x, y);
    if (nativeHubNotice_BlocksInput()) {
        if (!button) nativeHubNotice_Click(hub.pointer_x, hub.pointer_y);
        else nativeHubNotice_Dismiss();
        return;
    }
    if (button == 0) {
        click();
    } else if (button == 1) {
        queue(HubAction::Back);
    }
}
extern "C" void nativeHub_EnterText(const char* text)
{
    if (nativeHubNotice_BlocksInput()) return;
    if (!hub.visible && text) {
        SDL_Event event{}; event.type = SDL_EVENT_TEXT_INPUT; event.text.text = text;
        nativeCssChat_Event(&event);
        return;
    }
    if (!hub.field || !text) {
        return;
    }
    char normalized[2049];
    const bool multiline = hub.field == hub.letter_body || hub.field == hub.bio;
    if (multiline) {
        size_t output = 0;
        for (size_t i = 0; text[i]; ++i) {
            if (output + 1 >= sizeof(normalized)) return;
            if (text[i] == '\r') { normalized[output++] = '\n'; if (text[i + 1] == '\n') ++i; }
            else normalized[output++] = text[i] == '\t' ? ' ' : text[i];
        }
        normalized[output] = 0; text = normalized;
    }
    size_t length = hub.select_all ? 0 : std::strlen(hub.field),
           add = std::strlen(text);
    hub.caret = std::min(hub.caret, unsigned(length));
    if (length + add >= hub.field_capacity) {
        return;
    }
    for (size_t i = 0; i < add; ++i) {
        if ((static_cast<unsigned char>(text[i]) < 32 && !(multiline && text[i] == '\n')) || text[i] == 127) {
            return;
        }
    }
    if (hub.field == hub.code) {
        for (size_t i = 0; i < add; ++i) {
            if (!((text[i] >= '0' && text[i] <= '9') ||
                  (text[i] >= 'a' && text[i] <= 'z') ||
                  (text[i] >= 'A' && text[i] <= 'Z')))
            {
                return;
            }
        }
    }
    if (hub.select_all) {
        hub.field[0] = 0;
        hub.caret = 0;
        hub.select_all = false;
    }
    std::memmove(hub.field + hub.caret + add, hub.field + hub.caret,
                 length - hub.caret + 1);
    std::memcpy(hub.field + hub.caret, text, add);
    hub.caret += unsigned(add);
}
extern "C" void nativeHub_PressKey(const char* name, unsigned modifiers)
{
    SDL_Keycode code = 0;
    if (!std::strcmp(name, "escape")) {
        code = SDLK_ESCAPE;
    } else if (!std::strcmp(name, "enter")) {
        code = SDLK_RETURN;
    } else if (!std::strcmp(name, "delete")) {
        code = SDLK_DELETE;
    } else if (!std::strcmp(name, "backspace")) {
        code = SDLK_BACKSPACE;
    } else if (!std::strcmp(name, "left")) {
        code = SDLK_LEFT;
    } else if (!std::strcmp(name, "right")) {
        code = SDLK_RIGHT;
    } else if (!std::strcmp(name, "up")) {
        code = SDLK_UP;
    } else if (!std::strcmp(name, "down")) {
        code = SDLK_DOWN;
    } else if (!std::strcmp(name, "home")) {
        code = SDLK_HOME;
    } else if (!std::strcmp(name, "end")) {
        code = SDLK_END;
    } else if (*name && !name[1]) {
        code = *name;
    }
    const auto mods = SDL_Keymod((modifiers & 1 ? SDL_KMOD_SHIFT : 0) |
                                (modifiers & 2 ? SDL_KMOD_CTRL : 0) |
                                (modifiers & 4 ? SDL_KMOD_ALT : 0));
    if (!hub.visible) {
        SDL_Event event{}; event.type = SDL_EVENT_KEY_DOWN;
        event.key.key = code; event.key.mod = mods;
        nativeCssChat_Event(&event);
    } else key(code, mods);
}
extern "C" void nativeHub_ReleasePointer(void)
{
    mouse_pressed = false;
    hub.pressed = false;
}

extern "C" void nativeHub_Event(const SDL_Event* event)
{
    if (event->type == SDL_EVENT_MOUSE_BUTTON_UP) {
        mouse_pressed = false;
        hub.pressed = false;
    }
    if (hub.visible && nativeHubNotice_BlocksInput()) {
        if (event->type == SDL_EVENT_MOUSE_MOTION) nativeHub_MovePointer(int(event->motion.x), int(event->motion.y));
        if (event->type == SDL_EVENT_KEY_DOWN && !event->key.repeat) nativeHubNotice_Dismiss(event->key.key == SDLK_X);
        if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
            nativeHub_MovePointer(int(event->button.x), int(event->button.y));
            if (event->button.button == SDL_BUTTON_LEFT) nativeHubNotice_Click(hub.pointer_x, hub.pointer_y);
            else nativeHubNotice_Dismiss();
        }
        return;
    }
    if (event->type == SDL_EVENT_KEY_DOWN && event->key.key == SDLK_F1 &&
        !event->key.repeat && !nativeHubStartup.active && hub.initialized &&
        (nativeHome_IsSelection() || nativeHome_IsPractice()) &&
        !nativeShellWorkshop_IsOpen() &&
        !nativeShellCssOriginal_IsEditing())
    {
        if (hub.visible) {
            hub.dismissed = true;
            hub.visible = false;
            nativeHub_Focus(nullptr, 0);
        } else {
            hub.opened_from_play = true;
            show();
        }
        return;
    }
    if (!hub.visible) {
        if (nativeCssChat_Event(event)) return;
        if (event->type == SDL_EVENT_MOUSE_MOTION) {
            nativeHub_MovePointer(int(event->motion.x), int(event->motion.y));
            nativeShell_CssPointerEvent(int(event->motion.x),
                                        int(event->motion.y),
                                        NativeCssPointer_Move);
        } else if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                   (event->button.button == SDL_BUTTON_LEFT ||
                    event->button.button == SDL_BUTTON_RIGHT))
        {
            nativeShell_CssPointerEvent(int(event->button.x),
                                        int(event->button.y),
                                        event->button.button == SDL_BUTTON_LEFT
                                            ? NativeCssPointer_Press
                                            : NativeCssPointer_Back);
        } else if (event->type == SDL_EVENT_MOUSE_BUTTON_UP &&
                   event->button.button == SDL_BUTTON_LEFT)
        {
            nativeShell_CssPointerEvent(int(event->button.x),
                                        int(event->button.y),
                                        NativeCssPointer_Release);
        }
        return;
    }
    if (event->type == SDL_EVENT_MOUSE_MOTION || event->type == SDL_EVENT_MOUSE_BUTTON_DOWN)
        nativeHub_MovePointer(int(event->type == SDL_EVENT_MOUSE_MOTION ? event->motion.x : event->button.x),
                              int(event->type == SDL_EVENT_MOUSE_MOTION ? event->motion.y : event->button.y));
    if (nativeHubPortrait_Event(event)) return;
    if (event->type == SDL_EVENT_MOUSE_MOTION) {
        nativeHub_MovePointer(int(event->motion.x), int(event->motion.y));
    }
    if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        if (event->button.button == SDL_BUTTON_LEFT ||
            event->button.button == SDL_BUTTON_RIGHT)
        {
            mouse_pressed = true;
            hub.pressed = true;
            nativeHub_ClickAt(int(event->button.x), int(event->button.y),
                              event->button.button == SDL_BUTTON_LEFT ? 0 : 1);
        }
    }
    if (event->type == SDL_EVENT_MOUSE_BUTTON_UP) {
        hub.pressed = false;
    }
    if (event->type == SDL_EVENT_TEXT_INPUT) {
        nativeHub_EnterText(event->text.text);
    }
    if (event->type == SDL_EVENT_KEY_DOWN) {
        const bool action_key = event->key.key == SDLK_ESCAPE ||
            event->key.key == SDLK_RETURN ||
            (!hub.field && event->key.key == SDLK_SPACE);
        const bool multiline_return = event->key.key == SDLK_RETURN &&
            ((hub.field == hub.letter_body && !(event->key.mod & SDL_KMOD_CTRL)) ||
             (hub.field == hub.bio && (event->key.mod & SDL_KMOD_SHIFT)));
        if (!event->key.repeat || !action_key || multiline_return)
            key(event->key.key, event->key.mod);
    }
    if (event->type == SDL_EVENT_MOUSE_WHEEL && hub.visible && hub.page == NativeHubPage_News) {
        nativeHubNews_Scroll(-int(event->wheel.y) * 3);
        return;
    }
    if (event->type == SDL_EVENT_MOUSE_WHEEL && hub.visible && hub.page == NativeHubPage_Letter) {
        nativeHubSocial_Scroll(-int(event->wheel.y) * 3);
        return;
    }
    if (event->type == SDL_EVENT_MOUSE_WHEEL &&
        (hub.page == NativeHubPage_Chat || hub.page == NativeHubPage_RoomChat)) {
        bool room = hub.page == NativeHubPage_RoomChat;
        const auto* presence = nativeOnlineSession_Presence();
        const auto* chat = nativeOnlineSession_Chat();
        int people = room ? (presence ? presence->participant_count : 0) : nativeChat_View()->player_count;
        int messages = room ? (chat ? chat->count : 0) : nativeChat_View()->count;
        if (nativeHub_Hover(479, 116, 126, 234)) {
            int& scroll = room ? hub.room_people_scroll : hub.people_scroll;
            scroll = std::clamp(scroll - int(event->wheel.y) * 3, 0, std::max(0, people - 12));
        } else {
            int& scroll = room ? hub.room_chat_scroll : hub.chat_scroll;
            scroll = std::clamp(scroll + int(event->wheel.y) * 3, 0, std::max(0, messages * 34 - 1));
        }
    }
}
extern "C" void nativeHub_Open(NativeHubPage page)
{
    if ((!nativeHome_IsSelection() && !nativeHome_IsPractice()) ||
        (page > NativeHubPage_PackageRecipient && page != NativeHubPage_PracticeOpponent) ||
        nativeHubStartup.active) {
        return;
    }
    if (page == NativeHubPage_PracticeOpponent) {
        reload_catalog();
        hub.first_practice_opponent = 0;
    }
    hub.opened_from_play = true;
    show();
    nativeHub_ChangePage(page);
}
extern "C" void nativeHub_Inspect(const char* id)
{
    if (!std::strncmp(id,"menu-shot:",10)) {
        if (nativeHome_IsSelection() && !nativeHubStartup.active && !nativeHubPortrait_Editing())
            nativeMenuPortraitCapture_Stage(id+10);
        else std::fprintf(stderr,"[hub-inspect] menu-shot accepted=0\n");
        return;
    }
    if (!std::strncmp(id, "menu-reference:", 15)) {
        scenery_preview = std::strcmp(id + 15, "off") != 0;
        nativeMenuScenery_Load(id + 15);
        return;
    }
    if (!std::strcmp(id, "startup")) { nativeHubStartup_Inspect(); return; }
    if (!std::strcmp(id, "hub-input")) {
        std::fprintf(stderr, "[hub-inspect] hub-input page=%u visible=%d listed=%d players=%d field=%d back-frames=%u\n",
            unsigned(hub.page), hub.visible, hub.lobby_listed, hub.local_players,
            hub.field != nullptr, hub.back_frames);
        return;
    }
    if (!std::strcmp(id, "hub-lobbies")) { nativeHubLobbies_Inspect(); return; }
    if (!std::strcmp(id, "hub-account")) { nativeHubAccount_Inspect(); return; }
    if (!std::strcmp(id, "hub-news")) { nativeHubNews_Inspect(); return; }
    if (!std::strcmp(id, "hub-social")) { nativeHubSocial_Inspect(); return; }
    if (!std::strcmp(id, "hub-people")) {
        const auto* chat = nativeChat_View(); const auto* room = nativeOnlineSession_Presence();
        std::fprintf(stderr, "[hub-inspect] hub-people chat-state=%u chat-count=%u room-count=%u\n",
            unsigned(chat->state), chat->player_count, room ? room->participant_count : 0);
        for (unsigned i = 0; i < chat->player_count; ++i)
            std::fprintf(stderr, "[hub-person] chat=%u peer=%s account=%s name=%s\n", i, chat->players[i].peer, chat->players[i].account_handle, chat->players[i].name);
        for (unsigned i = 0; room && i < room->participant_count; ++i)
            std::fprintf(stderr, "[hub-person] room=%u peer=%s account=%s\n", i, room->participants[i].peer_id, room->participants[i].account_handle);
        return;
    }
    if (!std::strcmp(id,"match-rules")) { nativeHubRules_Inspect(); return; }
    if (!std::strcmp(id,"costumes")) { nativeHubCostumes_Inspect(); return; }
    if (!std::strcmp(id,"packages")) { nativeHubPackages_Inspect(); return; }
    if (!std::strcmp(id,"controller-profile")) { nativeHubProfiles_Inspect(); return; }
    if (!std::strcmp(id,"controller-picker")) { nativeHubProfileDevices_Inspect(); return; }
    if (!std::strcmp(id, "client-options")) { nativeHubSettings_Inspect(); return; }
    if (!std::strcmp(id, "hub-fonts")) { nativeMenuFont_Inspect(hub.field && hub.field != hub.account_recovery && hub.field != hub.letter_body ? hub.field : hub.name); return; }
    if (!std::strcmp(id, "hub-assets") || !std::strcmp(id, "hub-camera")) { nativeMenuScene_Inspect(); return; }
    if (!std::strcmp(id, "startup-roster")) { nativeHubStartupRoster_Inspect(); return; }
    if (!std::strcmp(id, "startup-camera") || !std::strcmp(id, "portrait-animations")) { nativeHubPortrait_Inspect(id); return; }
    if (!std::strcmp(id, "startup-stamp")) { nativeHubStartupStamp_Inspect(); return; }
    if (!std::strcmp(id, "defaults")) { nativeHubDefaults_Inspect(); return; }
    if (!std::strcmp(id, "startup-portrait-save")) { nativeHubStartupRoster_Capture(); return; }
    if (!std::strcmp(id, "startup-portrait")) { nativeMenuPortraitCapture_Inspect(); return; }
    if (!std::strcmp(id, "hub-pointer")) {
        float u = -1, v = -1;
        canvas_to_screen(hub.pointer_x, hub.pointer_y, &u, &v);
        std::fprintf(stderr, "[hub-inspect] pointer local=%.3f,%.3f screen=%.6f,%.6f mouse=%d\n",
            hub.pointer_x, hub.pointer_y, u, v, pointer_mouse);
        return;
    }
    if (!std::strcmp(id, "hub-motion")) {
        std::fprintf(stderr, "[hub-inspect] hub-motion from=%u to=%u active=%d frame=%.3f\n",
            unsigned(hub.motion_from), unsigned(hub.page), nativeMenuScene_Active(), nativeMenuScene_Frame());
        return;
    }
    if (!std::strcmp(id, "lobby-chat-state")) {
        const auto* chat = nativeOnlineSession_Chat();
        std::fprintf(stderr, "[hub-inspect] lobby-chat-state page=%u connected=%d ready=%d count=%u delivery=%u sequence=%llu\n",
            unsigned(hub.page), chat && chat->connected, chat && chat->ready,
            chat ? chat->count : 0, chat ? unsigned(chat->delivery) : 0,
            chat ? (unsigned long long) chat->last_sequence : 0);
        for (unsigned i = 0; chat && i < chat->count; ++i)
            std::fprintf(stderr, "[lobby-chat-entry] %llu peer=%s name=%s text=%s\n",
                (unsigned long long) chat->messages[i].sequence, chat->messages[i].peer_id,
                chat->messages[i].name, chat->messages[i].text);
        return;
    }
    if (!std::strcmp(id, "hub-notice")) { nativeHubNotice_Inspect(); return; }
    const bool all_regions = !std::strcmp(id, "hub-regions");
    for (unsigned i = 0; i < hub.region_count; ++i) {
        const auto& r = hub.regions[i];
        if (!all_regions && std::strcmp(id, r.id)) {
            continue;
        }
        auto size = aurora::rmlui::get_context()->GetDimensions();
        float scale = std::min(size.x / 640.f, size.y / 480.f);
        float left = 1e30f, right = -1e30f, top = 1e30f, bottom = -1e30f;
        for (unsigned corner = 0; corner < 4; ++corner) {
            float u, v;
            if (!canvas_to_screen(r.x + (corner & 1 ? r.w : 0),
                r.y + (corner & 2 ? r.h : 0), &u, &v)) return;
            left = std::min(left, u); right = std::max(right, u);
            top = std::min(top, v); bottom = std::max(bottom, v);
        }
        std::fprintf(stderr,
                     "[hub-inspect] %s origin=%.1f,%.1f size=%.1f,%.1f enabled=%d value=%d account=%s\n",
                     r.id, left * 640 * scale + (size.x - 640 * scale) * .5f,
                     top * 480 * scale + (size.y - 480 * scale) * .5f,
                     (right-left) * 640 * scale, (bottom-top) * 480 * scale,
                     r.enabled, r.value, r.account);
        if (!all_regions) return;
    }
    if (all_regions) return;
    std::fprintf(stderr, "[hub-inspect] %s: absent page=%u visible=%d\n", id,
                 unsigned(hub.page), hub.visible);
}
extern "C" void nativeHub_Shutdown(void)
{
    nativeHubProfiles_Leave(NativeHubPage_Workshop);
    if (hand_cursor_hidden) {
        SDL_ShowCursor();
    }
    hand_cursor_hidden = false;
    mouse_pressed = false;
    pointer_mouse = false; mouse_u = mouse_v = -1;
    nativeHub_Focus(nullptr, 0);
    nativeHubCatalog_Clear();
    nativeHubHand_Unload();
    nativeMenuScene_Unload();
    nativePlayMenu_Shutdown();
    nativeHubLobbies_Shutdown();
    nativeHubAccount_Shutdown();
    nativeHubNews_Shutdown();
    nativeHubStartupRoster_Unload();
    nativeHubStartupStamp_Unload();
    nativeHubDefaults_Shutdown();
    nativeHubNotice_Clear();
    nativeHubSocial_Shutdown();
    if (hub.fonts) {
        nativeMenuFont_Release();
        nativeMenuSkin_Release();
        nativeMenuTile_Release();
    }
    hub = HubState{};
}
