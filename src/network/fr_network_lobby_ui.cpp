#include "platform/fr_platform_sdl_platform.h"
#include "system/fr_system_content.h"
#include "race/fr_custom_championship.h"
// Desktop adaptation of ui_SystemLink and ui_WaitingRoom. Uses the original
// menu animation, spru frame, font, camera and child state engines.
#include "network/fr_network_session.h"
#include "race/fr_race_boat.h"
#include "ui/fr_ui_battle_notice.h"
#include "network/fr_network_ip_lookup.h"
#include "network/fr_network_transport.h"
#include "network/fr_network_lan.h"
#include "network/fr_network_protocol.h"
#include "render/fr_render_canvas.h"
#include "render/fr_render_frame.h"
#include <stdexcept>
#include <filesystem>
#include <fstream>
#include <cmath>
#include <sstream>
#include "system/fr_system_engine_headers.h"
#include "race/fr_race_loop.h"
#include "render/fr_render_textures.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_text.h"
#include "ui/fr_ui_top_level_menu.h"
#include "ui/fr_ui_enter_name.h"
#include "ui/fr_ui_options.h"
#include "ui/fr_ui_select_car.h"
#include "ui/fr_ui_select_track.h"
#include "ui/fr_ui_waiting_room.h"
#include "ui/fr_ui_show_message.h"
#undef bool
namespace fr_online {
namespace {
std::string address = "127.0.0.1";
bool entering = false, persistent = false;
float cursorTime = 0;
bool addressError = false;
bool joinStarted = false, joinFailed = false, joiningFromLan = false;
fr_net::LanDiscovery lanBrowser;
std::vector<fr_net::LanGame> lanRows;
int lanSelection = 0;
ULONGLONG lanStarted = 0;
std::string lanNotice;

ULONGLONG joinVisibleAt = 0, joinVisibleMs = 0;
std::string joinFailure;
unsigned draftMode = 0, draftCup = 1;
int lobbySelection = 0;
bool confirmingLeave = false;
void saveSettings() {
    if (!persistent)
        return;
    std::filesystem::create_directories("saves");
    std::ofstream f("saves/online-player.cfg");
    f << address << '\n';
}
void text(float x, float y, const std::string& s, unsigned color = MENU_TEXT_RGB_NORMAL) {
    std::wstring w(s.begin(), s.end());
    DrawMenuText(x, y, color, const_cast<wchar_t*>(w.c_str()), 540);
}
void create(FrMenuHeader*, MENU* m) {
    m->fWidth = 640;
    m->fHeight = 480;
}
void cell(float x, float y, const std::string& value, float width, unsigned color = MENU_TEXT_RGB_NORMAL) {
    const float sx = g_pFont->m_fXScaleFactor, sy = g_pFont->m_fYScaleFactor;
    g_pFont->SetScaleFactors(.8f, .8f);
    std::wstring w(value.begin(), value.end());
    const float fit = width / (std::max)(1.f, g_pFont->GetTextWidth(w.c_str()));
    g_pFont->SetScaleFactors(.8f * (std::max)(.75f, (std::min)(1.f, fit)), .8f);
    DrawMenuText(x, y, color, const_cast<wchar_t*>(w.c_str()), width);
    g_pFont->SetScaleFactors(sx, sy);
}
void draw(FrMenuHeader* h, MENU*) {
    cursorTime = std::fmod(cursorTime + (std::max)(0.f, TimeStep), 1.f);
    const std::wstring value(address.begin(), address.end());
    const wchar_t* label = L"Address: ";
    const float sx = g_pFont->m_fXScaleFactor, sy = g_pFont->m_fYScaleFactor;
    const float fullWidth = g_pFont->GetTextWidth(label) + g_pFont->GetTextWidth((value + L"_").c_str());
    const float scale = (std::min)(1.f, 560.f / (std::max)(1.f, fullWidth));
    g_pFont->SetScaleFactors(sx * scale, sy * scale);
    const float labelWidth = g_pFont->GetTextWidth(label), valueWidth = g_pFont->GetTextWidth(value.c_str());
    const float rowWidth = labelWidth + valueWidth + g_pFont->GetTextWidth(L"_");
    g_pFont->SetScaleFactors(sx, sy);
    const bool showStatus = active() || addressError;
    const std::wstring message(status().begin(), status().end());
    const float boxWidth = (std::max)(
        rowWidth, showStatus ? (std::min)(560.f, g_pFont->GetTextWidth(message.c_str()) * .8f) : 0.f);
    const float height = showStatus ? 34.f + 18.f * .8f : 18.f * scale;
    const float cx = h->m_XPos + 320, y = h->m_YPos + (480 - height) * .5f;
    DrawNewSpruBox(cx - boxWidth * .5f - 16, y - MENU_TOP_PAD, boxWidth + 32,
                   height + MENU_TOP_PAD + MENU_BOTTOM_PAD);
    BeginTextState();
    g_pFont->SetScaleFactors(sx * scale, sy * scale);
    const float x = cx - rowWidth * .5f;
    DrawMenuText(x, y, MENU_TEXT_RGB_CHOICE, const_cast<wchar_t*>(label), labelWidth + 1);
    DrawMenuText(x + labelWidth, y, MENU_TEXT_RGB_NORMAL, const_cast<wchar_t*>(value.c_str()),
                 valueWidth + 1);
    if (entering && !active() && cursorTime < .5f)
        DrawMenuText(x + labelWidth + valueWidth, y, MENU_TEXT_RGB_NORMAL, L"_", 32);
    g_pFont->SetScaleFactors(sx, sy);
    if (showStatus)
        cell(cx - boxWidth * .5f, y + 34, status(), boxWidth);
}
class OnlineEngine : public CUIStateEngine {
  public:
    HRESULT Process() override;
    WCHAR* DebugGetName() override {
        return L"Online";
    }
} online;
BOOL input(FrMenuHeader*, DWORD key) {
    if (active()) {
        if (key == MENU_INPUT_BACK) {
            leave();
            online.NextState(0);
        }
        return TRUE;
    }
    if (key == MENU_INPUT_BACK) {
        entering = false;
        online.NextState(24);
        return TRUE;
    }
    if (key == MENU_INPUT_X) {
        if (FrLastInputDevice() != FV_PROMPT_KEYBOARD) {
            online.NextState(21);
            return TRUE;
        }
        entering = !entering;
        cursorTime = 0;
        return TRUE;
    }
    if (key == MENU_INPUT_SELECT) {
        if (!validAddress(address)) {
            addressError = true;
            setStatus("Enter a valid IP address or hostname without a port");
            return TRUE;
        }
        entering = false;
        saveSettings();
        online.NextState(6);
        return TRUE;
    }
    return FALSE;
}
MENU menu = {TEXT_JOINGAME, MENU_DEFAULT | MENU_NOBOX, create, input, draw, 0, 0};
void drawJoining(FrMenuHeader* h, MENU*) {
    // Start the minimum display time only once the incoming menu has settled.
    if (h->m_State == MENU_STATE_PROCESSING && !joinVisibleAt)
        joinVisibleAt = GetTickCount64();
    const std::string heading = joinFailed    ? "Connection failed"
                                : connected() ? "Connected"
                                              : "Connecting to " + address + "...";
    const float sx = g_pFont->m_fXScaleFactor, sy = g_pFont->m_fYScaleFactor;
    std::vector<std::wstring> lines;
    if (joinFailed) {
        g_pFont->SetScaleFactors(1.f, 1.f);
        std::wstring line;
        std::string detail = joinFailure;
        const std::string prefix = "Disconnected:";
        if (detail.rfind(prefix, 0) == 0) {
            detail.erase(0, prefix.size());
            detail.erase(0, detail.find_first_not_of(" "));
        }
        for (unsigned char c : detail) {
            if (c == '\n') {
                lines.push_back(line);
                line.clear();
                continue;
            }
            line += wchar_t(c);
            if (g_pFont->GetTextWidth(line.c_str()) > 520) {
                auto split = line.find_last_of(L' ');
                if (split == std::wstring::npos)
                    split = line.size() - 1;
                lines.push_back(line.substr(0, split));
                line = line.substr(split + (line[split] == L' ' ? 1 : 0));
            }
        }
        if (!line.empty())
            lines.push_back(line);
        g_pFont->SetScaleFactors(sx, sy);
    }
    const std::wstring title(heading.begin(), heading.end());
    g_pFont->SetScaleFactors(1.f, 1.f);
    const float titleScale = (std::min)(1.f, 540.f / (std::max)(1.f, g_pFont->GetTextWidth(title.c_str())));
    g_pFont->SetScaleFactors(titleScale, titleScale);
    float titleWidth, titleHeight;
    g_pFont->GetTextExtent(title.c_str(), &titleWidth, &titleHeight);
    float width = titleWidth, height = titleHeight;
    g_pFont->SetScaleFactors(1.f, 1.f);
    std::vector<float> lineHeights;
    for (const auto& line : lines) {
        float lineWidth, lineHeight;
        g_pFont->GetTextExtent(line.c_str(), &lineWidth, &lineHeight);
        width = (std::max)(width, lineWidth);
        lineHeights.push_back(lineHeight);
        height += 8.f + lineHeight;
    }
    const float cx = h->m_XPos + 320, y = h->m_YPos + (480 - height) * .5f;
    DrawNewSpruBoxWithTabs(cx - width * .5f - 20, y - MENU_BOTTOM_PAD, width + 40,
                           height + 2 * MENU_BOTTOM_PAD);
    BeginTextState();
    g_pFont->SetScaleFactors(titleScale, titleScale);
    g_pFont->DrawText(cx, y, MENU_TEXT_RGB_CHOICE, title.c_str(), MENU_FONT_CENTER_X);
    g_pFont->SetScaleFactors(1.f, 1.f);
    float lineY = y + titleHeight;
    for (size_t i = 0; i < lines.size(); ++i) {
        lineY += 8.f;
        g_pFont->DrawText(cx, lineY, MENU_TEXT_RGB_CHOICE, lines[i].c_str(), MENU_FONT_CENTER_X);
        lineY += lineHeights[i];
    }
    g_pFont->SetScaleFactors(sx, sy);
}
BOOL inputJoining(FrMenuHeader*, DWORD key) {
    if (key == MENU_INPUT_BACK) {
        leave();
        entering = true;
        cursorTime = 0;
        addressError = false;
        online.NextState(joiningFromLan ? 26 : 21);
    }
    return TRUE;
}
MENU joiningMenu = {TEXT_JOININGGAME, MENU_DEFAULT | MENU_NOBOX, create, inputJoining, drawJoining, 0, 0};
void createJoinChoice(FrMenuHeader* h, MENU*) {
    h->AddMenuItem(L"Enter IP address");
    h->AddMenuItem(L"LAN games browser");
}
BOOL inputJoinChoice(FrMenuHeader* h, DWORD key) {
    if (key == MENU_INPUT_BACK) { online.NextState(0); return TRUE; }
    if (key == MENU_INPUT_UP) return SelectPreviousMenuItem(h, h->activeMenu, nullptr);
    if (key == MENU_INPUT_DOWN) return SelectNextMenuItem(h, h->activeMenu, nullptr);
    if (key == MENU_INPUT_SELECT) {
        joiningFromLan = h->activeMenu->CurrentItemIndex == 1;
        online.NextState(joiningFromLan ? 26 : 21);
        return TRUE;
    }
    return FALSE;
}
MENU joinChoiceMenu = {TEXT_JOINGAME, MENU_DEFAULT | MENU_CENTRE_X | MENU_CENTRE_Y,
    createJoinChoice, inputJoinChoice, nullptr, 0, 0};
void refreshLan() {
    lanBrowser.search();
    lanRows.clear(); lanSelection = 0;
    lanStarted = GetTickCount64(); lanNotice.clear();
}
void updateLan() {
    const auto selected = lanSelection > 0 && lanSelection <= int(lanRows.size())
        ? lanRows[lanSelection - 1].id : 0;
    lanBrowser.poll();
    lanRows = lanBrowser.games();
    lanSelection = 0;
    for (size_t i = 0; i < lanRows.size(); ++i)
        if (lanRows[i].id == selected) lanSelection = int(i + 1);
}
void drawLan(FrMenuHeader* h, MENU*) {
    const float x = h->m_XPos + 28, y = h->m_YPos + 118;
    DrawNewSpruBox(x - 12, y - 10, 608, 294);
    BeginTextState();
    const float columns[] = {0, 128, 286, 382, 452};
    const float widths[] = {118, 148, 86, 60, 126};
    const char* headings[] = {"Host", "Track", "Mode", "Players", "Status"};
    for (int i = 0; i < 5; ++i) cell(x + columns[i], y, headings[i], widths[i], MENU_TEXT_RGB_CHOICE);
    const int first = (std::max)(0, lanSelection - 9);
    for (int row = first; row < int(lanRows.size()) && row < first + 9; ++row) {
        const auto& game = lanRows[row];
        const unsigned color = lanSelection == row + 1 ? MENU_TEXT_RGB_HILITE : MENU_TEXT_RGB_NORMAL;
        const std::string values[] = {game.host, game.track, game.mode,
            std::to_string(game.players) + "/" + std::to_string(game.capacity),
            game.racing ? "Racing" : "Waiting room"};
        for (int col = 0; col < 5; ++col)
            cell(x + columns[col], y + 29 + (row - first) * 22, values[col], widths[col], color);
    }
    if (lanRows.empty()) cell(x, y + 60,
        GetTickCount64() - lanStarted < 3000 && lanBrowser.error().empty()
            ? "Searching local network..." : "No LAN games found", 565);
    cell(x, y + 235, "Refresh list", 160, lanSelection == 0 ? MENU_TEXT_RGB_HILITE : MENU_TEXT_RGB_NORMAL);
    if (!lanRows.empty()) cell(x + 190, y + 235, std::to_string(lanRows.size()) + " LAN game(s)", 370);
    std::string detail = lanNotice;
    if (!lanBrowser.error().empty()) detail = lanBrowser.error();
    else if (detail.empty() && lanSelection > 0) {
        const auto& game = lanRows[lanSelection - 1];
        detail = game.version != FV_BUILD_VERSION ? "Different game version: " + game.version :
            game.racing ? "Race in progress - join when the host returns to the waiting room" :
            game.players >= game.capacity ? "This game is full" :
            !game.joinable ? "Championship in progress - joining is currently unavailable" :
            "Join " + game.host + " (" + game.address + ")";
    }
    if (detail.empty()) detail = "Local network only - list updates automatically";
    cell(x, y + 260, detail, 570);
}
BOOL inputLan(FrMenuHeader*, DWORD key) {
    if (key == MENU_INPUT_BACK) {
        lanBrowser.stop(); online.NextState(24); return TRUE;
    }
    if (key == MENU_INPUT_X) { refreshLan(); return TRUE; }
    if (key == MENU_INPUT_UP || key == MENU_INPUT_DOWN) {
        const int count = int(lanRows.size()) + 1;
        lanSelection = (lanSelection + count + (key == MENU_INPUT_DOWN ? 1 : -1)) % count;
        lanNotice.clear(); return TRUE;
    }
    if (key == MENU_INPUT_SELECT) {
        if (!lanSelection) { refreshLan(); return TRUE; }
        const auto& game = lanRows[lanSelection - 1];
        if (game.version != FV_BUILD_VERSION || !game.joinable || game.racing || game.players >= game.capacity)
            return FALSE;
        address = game.address; entering = false; joiningFromLan = true;
        saveSettings(); lanBrowser.stop(); online.NextState(6); return TRUE;
    }
    return FALSE;
}
MENU lanMenu = {(intptr_t)L"LAN games browser", MENU_DEFAULT | MENU_NOBOX, create, inputLan, drawLan, 0, 0};
void createConnection(FrMenuHeader* h, MENU*) {
    h->AddMenuItem(L"Host Game");
    h->AddMenuItem(L"Join Game");
}
BOOL inputConnection(FrMenuHeader* h, DWORD key) {
    if (key == MENU_INPUT_BACK) {
        setMenuContentAccess(false);
        if (online.GetParent())
            online.Return(STATEENGINE_TERMINATED);
        else
            g_TopLevelMenuStateEngine.MakeActive(nullptr);
        return TRUE;
    }
    if (key == MENU_INPUT_UP)
        return SelectPreviousMenuItem(h, h->activeMenu, nullptr);
    if (key == MENU_INPUT_DOWN)
        return SelectNextMenuItem(h, h->activeMenu, nullptr);
    if (key == MENU_INPUT_SELECT && h->activeMenu->CurrentItemIndex == 0) {
        draftMode = 0;
        setStatus("");
        online.NextState(40);
    } else if (key == MENU_INPUT_SELECT) {
        joinChoiceMenu.CurrentItemIndex = 0;
        online.NextState(24);
    }
    return TRUE;
}
MENU connectionMenu = {TEXT_MULTIPLAYER,
                       MENU_DEFAULT | MENU_CENTRE_X | MENU_CENTRE_Y,
                       createConnection,
                       inputConnection,
                       nullptr,
                       0,
                       0};
std::vector<unsigned> visibleModes, visibleCups;
void createMode(FrMenuHeader* h, MENU* m) {
    visibleModes.clear();
    // Indices match the online room modes; FR_ONLINE_MODE_BOAT is the last one.
    const long types[]={GAMETYPE_SINGLE,GAMETYPE_NETWORK_BATTLETAG,GAMETYPE_TRAINING,GAMETYPE_CHAMPIONSHIP,
                        FR_MENU_MODE_BOAT};
    const wchar_t* labels[]={L"Single Race",L"Battle Tag",L"Stunt Arena",L"Championship",L"Boat Racing"};
    m->CurrentItemIndex=0;
    for (unsigned i=0;i<5;++i) if (FrModeInstalled(types[i])) {
        if (draftMode==i) m->CurrentItemIndex=int(visibleModes.size());
        visibleModes.push_back(i); h->AddMenuItem(labels[i]);
    }
    if (!visibleModes.empty()) draftMode=visibleModes[m->CurrentItemIndex];
}
BOOL inputMode(FrMenuHeader* h, DWORD key) {
    if (key == MENU_INPUT_BACK) {
        FrBoatRacing = active() && boatRoom();
        online.NextState(active() ? 10 : 0);
        return TRUE;
    }
    if (key == MENU_INPUT_UP || key == MENU_INPUT_DOWN) {
        if (key == MENU_INPUT_UP)
            SelectPreviousMenuItem(h, h->activeMenu, nullptr);
        else
            SelectNextMenuItem(h, h->activeMenu, nullptr);
        draftMode = visibleModes.at(h->activeMenu->CurrentItemIndex);
        return TRUE;
    }
    if (key == MENU_INPUT_SELECT) {
        if (draftMode == 3) { online.NextState(43); return TRUE; }
        GameSettings.GameType = draftMode == 1 ? GAMETYPE_NETWORK_BATTLETAG :
                                draftMode == 2 ? GAMETYPE_TRAINING : GAMETYPE_SINGLE;
        // Track selection lists boat tracks only while drafting a Boat Racing room.
        FrBoatRacing = draftMode == FR_ONLINE_MODE_BOAT;
        gTitleScreenVars.mirror = gTitleScreenVars.reverse = FALSE;
        bool available = false;
        for (int i = 0; i < GameSettings.LevelNum; ++i) {
            if (IsLevelSelectable(i) && DoesLevelExist(i))
                available = true;
        }
        if (!available) {
            setStatus("No installed tracks for this game mode");
            return TRUE;
        }
        online.NextState(42);
        online.Call(&g_SelectTrackStateEngine);
    }
    return TRUE;
}
MENU modeMenu = {TEXT_CREATEMATCH_GAMEMODE,
                 MENU_DEFAULT | MENU_CENTRE_X | MENU_CENTRE_Y,
                 createMode,
                 inputMode,
                 nullptr,
                 0,
                 0};
void createOnlineCups(FrMenuHeader* h, MENU*) {
    visibleCups.clear();
    const wchar_t* labels[]={L"Bronze Cup",L"Silver Cup",L"Gold Cup",L"Platinum Cup"};
    for (int i=0;i<4;++i) if (FrCupInstalled(i+1)) { visibleCups.push_back(i+1); h->AddMenuItem(labels[i]); }
    FrCustomAddSelector(h);
}
BOOL inputOnlineCups(FrMenuHeader* h, DWORD key) {
    if (FrCustomCycle(h, key)) return TRUE;
    if (key == MENU_INPUT_SELECT && FrCustomSelectorSelected(h)) {
        if (!FrCustomSelect()) return FALSE; draftCup = CUSTOM_CUP; online.NextState(42); return TRUE;
    }
    if (key == MENU_INPUT_BACK) { online.NextState(40); return TRUE; }
    if (key == MENU_INPUT_UP) return SelectPreviousMenuItem(h, h->activeMenu, nullptr);
    if (key == MENU_INPUT_DOWN) return SelectNextMenuItem(h, h->activeMenu, nullptr);
    if (key == MENU_INPUT_SELECT) {
        draftCup = visibleCups.at(h->activeMenu->CurrentItemIndex);
        online.NextState(42);
    }
    return TRUE;
}
MENU onlineCups = {(intptr_t)L"Championship", MENU_DEFAULT | MENU_CENTRE_X | MENU_CENTRE_Y,
                   createOnlineCups, inputOnlineCups, nullptr, 0, 0};
void drawLobby(FrMenuHeader* h, MENU*) {
    const float x = h->m_XPos + 48, y = h->m_YPos + 90;
    DrawNewSpruBox(x - 10, y - MENU_TOP_PAD, 564, 320 + MENU_TOP_PAD);
    BeginTextState();
    text(x, y, roomName(), MENU_TEXT_RGB_HILITE);
    text(x, y + 35, roomSettings());
    text(x, y + 65,
         std::to_string(members().size()) + " / " + std::to_string(roomLimit()) + " players connected");
    if (confirmingLeave) {
        text(x, y + 115, host() ? "Close the room for all players?" : "Disconnect from this room?");
        text(x, y + 155, "A / Enter: Leave    B / Escape: Cancel", MENU_TEXT_RGB_CHOICE);
    } else {
        const char* labels[] = {"Enter waiting room", "Options",
                                host() ? "Game mode / Track" : "Leave multiplayer", "Leave multiplayer"};
        for (int i = 0; i < (host() ? 4 : 3); ++i)
            text(x, y + 110 + i * 30, labels[i],
                 i == lobbySelection ? MENU_TEXT_RGB_CHOICE : MENU_TEXT_RGB_NORMAL);
        text(x, y + 240, "A / Enter: Select    Up / Down: Choose");
    }
    text(x, y + 260, status());
}
BOOL inputLobby(FrMenuHeader*, DWORD key) {
    if (confirmingLeave) {
        if (key == MENU_INPUT_BACK)
            confirmingLeave = false;
        if (key == MENU_INPUT_SELECT) {
            leave();
            confirmingLeave = false;
            online.NextState(0);
        }
        return TRUE;
    }
    if (key == MENU_INPUT_BACK) {
        confirmingLeave = true;
        return TRUE;
    }
    if (key == MENU_INPUT_UP)
        lobbySelection = (lobbySelection + (host() ? 3 : 2)) % (host() ? 4 : 3);
    if (key == MENU_INPUT_DOWN)
        lobbySelection = (lobbySelection + 1) % (host() ? 4 : 3);
    if (key == MENU_INPUT_SELECT) {
        if (lobbySelection == 0) {
            online.NextState(1);
        }
        if (lobbySelection == 1) {
            online.NextState(10);
            online.Call(&g_OptionsStateEngine);
        }
        if (lobbySelection == 2 && host()) {
            draftMode = gameMode();
            online.NextState(40);
        } else if (lobbySelection >= 2)
            confirmingLeave = true;
    }
    return TRUE;
}
MENU lobbyMenu = {TEXT_MULTIPLAYER, MENU_DEFAULT | MENU_NOBOX, create, inputLobby, drawLobby, 0, 0};
HRESULT OnlineEngine::Process() {
    setMenuContentAccess(true);
    // Recover to connection selection when a child screen returns after a disconnect.
    if (m_State != 0 && m_State != 6 && m_State != 8 && m_State != 20 && m_State != 21 && m_State != 22 && m_State != 23 &&
        m_State != 24 && m_State != 25 && m_State != 26 && m_State != 27 &&
        m_State != 40 && m_State != 41 && m_State != 42 && m_State != 43 && m_State != 44 && !active()) {
        m_State = 0;
    }
    switch (m_State) {
        case 0:
            entering = false;
            connectionMenu.CurrentItemIndex = 0;
            g_pMenuHeader->SetNextMenu(&connectionMenu);
            g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_MULTI);
            m_State = 20;
            break;
        case 1:
            ready(false);
            GameSettings.GameType = battleRoom() ? GAMETYPE_NETWORK_BATTLETAG : GAMETYPE_SINGLE;
            GameSettings.RandomCars = GameSettings.RandomTrack = FALSE;
            gTitleScreenVars.RandomCars = gTitleScreenVars.RandomTrack = FALSE;
            gTitleScreenVars.iCurrentPlayer = 0;
            gTitleScreenVars.numberOfPlayers = 1;
            Call(&g_EnterNameStateEngine);
            m_State = 2;
            break;
        case 2:
            if (g_EnterNameStateEngine.GetStatus() == STATEENGINE_TERMINATED) {
                m_State = 10;
                break;
            }
            Call(&g_SelectCarStateEngine);
            m_State = 3;
            break;
        case 3:
            if (g_SelectCarStateEngine.GetStatus() == STATEENGINE_TERMINATED) {
                m_State = 1;
                break;
            }
            updateCar();
            m_State = 9;
            break;
        case 40:
            entering = false;
            g_pMenuHeader->SetNextMenu(&modeMenu);
            m_State = 41;
            break;
        case 43:
            g_pMenuHeader->SetNextMenu(&onlineCups);
            m_State = 44;
            break;
        case 42:
            if (draftMode != 3 && g_SelectTrackStateEngine.GetStatus() == STATEENGINE_TERMINATED) {
                FrBoatRacing = active() && boatRoom();
                m_State = 40;
                break;
            }
            try {
                setRoomOptions("Free-Volt game", active() ? roomLimit() : 8, draftMode == 1);
                selectMode(draftMode, draftCup);
                if (!active())
                    hostRoom();
                updateRoomSettings();
                ready(false);
                m_State = 10;
            } catch (const std::exception& e) {
                setStatus(e.what());
                m_State = 40;
            }
            break;
        case 24:
            entering = false;
            g_pMenuHeader->SetNextMenu(&joinChoiceMenu);
            m_State = 25;
            break;
        case 26:
            entering = false;
            refreshLan();
            g_pMenuHeader->SetNextMenu(&lanMenu);
            m_State = 27;
            break;
        case 27:
            updateLan();
            break;
        case 21:
            joiningFromLan = false;
            entering = true; cursorTime = 0; addressError = false;
            setStatus("Enter the host IP address or hostname");
            if (FrLastInputDevice() != FV_PROMPT_KEYBOARD) {
                entering = false;
                m_State = 23;
                FrEnterText(L"Join Game", address.c_str(), 253,
                            [](const char* value) { address = value; }, true);
                break;
            }
            g_pMenuHeader->SetNextMenu(&menu);
            m_State = 22;
            break;
        case 23:
            if (g_EnterNameStateEngine.GetStatus() == STATEENGINE_TERMINATED) {
                m_State = 24;
                break;
            }
            entering = true;
            m_State = 22;
            g_pMenuHeader->SetNextMenu(&menu);
            g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_MULTI);
            input(nullptr, MENU_INPUT_SELECT);
            break;
        case 6:
            joinStarted = joinFailed = false;
            joinVisibleAt = joinVisibleMs = 0;
            joinFailure.clear();
            g_pMenuHeader->SetNextMenu(&joiningMenu);
            m_State = 8;
            break;
        case 8:
            if (!joinVisibleAt || g_pMenuHeader->activeMenu != &joiningMenu)
                break;
            if (!joinStarted) {
                joinStarted = true;
                try {
                    join(address);
                    ready(false);
                } catch (const std::exception& e) {
                    joinFailed = true;
                    joinFailure = e.what();
                    leave();
                    setStatus(joinFailure);
                }
            }
            if (!joinFailed && !active()) {
                joinFailed = true;
                joinFailure = status();
                leave();
            }
            if (!joinFailed && connected() && !members().empty() &&
                GetTickCount64() - joinVisibleAt >= 1000) {
                joinVisibleMs = GetTickCount64() - joinVisibleAt;
                m_State = 9;
            }
            break;
        case 9:
            ready(false);
            Call(&g_WaitingRoomStateEngine);
            m_State = 10;
            break;
        case 10:
            if (host()) {
                m_State = 9;
                break;
            }
            confirmingLeave = false;
            lobbySelection = 0;
            g_pMenuHeader->SetNextMenu(&lobbyMenu);
            g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_MULTI);
            m_State = 11;
            break;
    }
    if (g_pActiveStateEngine == this)
        g_pMenuHeader->HandleMenus();
    return S_FALSE;
}
} // namespace
bool lanBrowserVisible() { return g_pMenuHeader->activeMenu == &lanMenu; }
void openMenu() {
    setMenuContentAccess(true);
    g_pActiveStateEngine->Call(&online);
}
void configureUi(bool enabled) {
    persistent = enabled;
    if (!persistent)
        return;
    std::ifstream f("saves/online-player.cfg");
    std::string saved;
    if (std::getline(f, saved)) {
        // Migrate saved IPv4 endpoints from the old configurable-port menu.
        if (!validAddress(saved) && saved.find('.') != std::string::npos) {
            auto colon = saved.find(':');
            if (colon != std::string::npos)
                saved.resize(colon);
        }
        if (validAddress(saved))
            address = saved;
    }
}
void editRoom() {
    setMenuContentAccess(true);
    draftMode = gameMode();
    online.MakeActive(nullptr);
    online.NextState(40);
}
void showLobby() {
    setMenuContentAccess(true);
    online.MakeActive(nullptr);
    online.NextState(active() ? 10 : 0);
}
void showWaitingRoom() {
    setMenuContentAccess(true);
    online.MakeActive(nullptr);
    online.NextState(10);
    g_WaitingRoomStateEngine.MakeActive(&online);
}
bool textActive() {
    return entering && g_pActiveStateEngine == &online;
}
void textChar(unsigned c) {
    if (!textActive())
        return;
    cursorTime = 0;
    addressError = false;
    if (c == 1)
        address.clear();
    else if (c == 8) {
        if (!address.empty())
            address.pop_back();
    } else if (((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' ||
                c == ':' || c == '-') &&
               address.size() < 253)
        address += char(c);
}
void testAction(const char* s) {
    std::string a = s;
    static std::vector<long> savedCars, savedTracks;
    if (a == "ONLINE:CHECK:JOIN-CHOICE") {
        if (g_pMenuHeader->activeMenu != &joinChoiceMenu || textActive() || g_pMenuHeader->menuItemCount != 2)
            throw std::runtime_error("Join method selection is missing");
        return;
    }
    if (a == "ONLINE:CHECK:LAN") {
        updateLan();
        if (!lanBrowserVisible() || lanRows.empty()) throw std::runtime_error("LAN host not discovered in browser");
        for (const auto& room : lanRows)
            if (room.host.empty() || room.track.empty() || room.mode.empty() || !room.players ||
                !room.capacity || room.address.empty()) throw std::runtime_error("LAN browser metadata missing");
        puts("PASS LAN browser: real host discovered with name, track, mode, player count and state");
        return;
    }
    if (a == "ONLINE:CHECK:LAN-REFRESH") {
        if (!lanBrowserVisible() || GetTickCount64() - lanStarted > 1500)
            throw std::runtime_error("LAN refresh did not restart discovery");
        return;
    }
    if (a == "ONLINE:SNAPSHOT:UNLOCKS") {
        savedCars.clear();
        savedTracks.clear();
        for (int i = 0; i < NCarTypes; ++i)
            savedCars.push_back(CarInfo[i].Selectable);
        for (int i = 0; i < GameSettings.LevelNum; ++i)
            savedTracks.push_back(GetLevelInfo(i)->ObtainFlags);
        return;
    }
    if (a == "ONLINE:CHECK:UNLOCKED" || a == "ONLINE:CHECK:RESTORED") {
        const bool unlocked = a == "ONLINE:CHECK:UNLOCKED";
        if (contentUnlocked() != unlocked)
            throw std::runtime_error("Incorrect multiplayer content access lifetime");
        for (int i = 0; i < NCarTypes; ++i) {
            if (carSelectable(i) != (unlocked || CarInfo[i].Selectable))
                throw std::runtime_error("Multiplayer car unavailable");
            if (!savedCars.empty() && CarInfo[i].Selectable != savedCars.at(i))
                throw std::runtime_error("Multiplayer changed saved car unlocks");
        }
        const auto gameType = GameSettings.GameType;
        for (int i = 0; i < GameSettings.LevelNum; ++i) {
            auto* level = GetLevelInfo(i);
            if (!savedTracks.empty() && level->ObtainFlags != savedTracks.at(i))
                throw std::runtime_error("Multiplayer changed saved track unlocks");
            if (unlocked && DoesLevelExist(i)) {
                GameSettings.GameType =
                    level->TrackType == TRACK_TYPE_BATTLE ? GAMETYPE_NETWORK_BATTLETAG :
                    level->TrackType == TRACK_TYPE_TRAINING ? GAMETYPE_TRAINING : GAMETYPE_SINGLE;
                if ((level->TrackType == TRACK_TYPE_BATTLE || level->TrackType == TRACK_TYPE_RACE ||
                     level->TrackType == TRACK_TYPE_USER || level->TrackType == TRACK_TYPE_TRAINING) &&
                    (!IsLevelSelectable(i) || !IsLevelAvailable(i) || !IsLevelTypeAvailable(i, TRUE, TRUE)))
                    throw std::runtime_error("Multiplayer track unavailable");
            }
        }
        GameSettings.GameType = gameType;
        printf("PASS multiplayer content access: %s, original unlock flags unchanged\n",
               unlocked ? "unlocked" : "restored");
        return;
    }

    if (a.rfind("ONLINE:CHECK:RULES:", 0) == 0) {
        std::string values = a.substr(19);
        for (auto& c : values)
            if (c == ':' || c == '-')
                c = ' ';
        std::istringstream input(values);
        int limit, laps, seconds, rating;
        if (!(input >> limit >> laps >> seconds >> rating) || roomLimit() != limit || roomLaps() != laps ||
            roomBattleSeconds() != seconds || roomRating() != rating)
            throw std::runtime_error("Multiplayer options mismatch");
        printf("PASS room rules: %d players, %d laps, %d seconds, rating %d\n", limit, laps, seconds, rating);
        return;
    }
    if (a == "ONLINE:CHECK:CAR-RATING") {
        if (!carAllowed(gTitleScreenVars.pCurrentPlayer->iCarNum))
            throw std::runtime_error("Car selector ignored rating restriction");
        printf("PASS car selector rating restriction\n");
        return;
    }
    if (a == "ONLINE:CHECK:CUP-PAUSE") {
        if (!championshipInProgress() || g_pMenuHeader->menuItemCount != 3 ||
            !(g_pMenuHeader->menuItems[1]->ActiveFlags & MENU_ITEM_HARDCODEDTEXT) ||
            !g_pMenuHeader->menuItems[1]->Data ||
            std::wstring(static_cast<const wchar_t*>(g_pMenuHeader->menuItems[1]->Data)) != L"Leave online")
            throw std::runtime_error("Championship pause must only offer resume, leave online and options");
        returnWaitingRoom();
        if (GameLoopQuit != GAMELOOP_QUIT_OFF) throw std::runtime_error("Championship allowed waiting-room return");
        return;
    }
    if (a == "ONLINE:FINISH:STUNT") {
        if (!stuntActive() || !host() || TotalStarNum < 1)
            throw std::runtime_error("Stunt results fixture requires a running host");
        CountdownTime = 0;
        collectStuntStar(PLR_LocalPlayer, 0);
        SetPlayerFinished(PLR_LocalPlayer, 1000);
        if (stuntScore(PLR_LocalPlayer) != 1) throw std::runtime_error("Stunt result lost collected stars");
        return;
    }
    if (a == "ONLINE:CHECK:STUNT" || a == "ONLINE:CHECK:CHAMPIONSHIP") {
        const bool stunt = a == "ONLINE:CHECK:STUNT";
        if (!racing() || (stunt ? !stuntActive() || TotalStarNum < 2 || roomBots() : !championshipRoom()))
            throw std::runtime_error("Selected online mode did not launch");
        printf("PASS online mode selector: %s\n", modeName().c_str());
        return;
    }
    if (a == "ONLINE:CHECK:BATTLE-TIMER") {
        if (!racing() || !battleRoom())
            throw std::runtime_error("Battle did not start");
        for (unsigned i = 0; i < members().size(); ++i)
            if (!Players[i].BombTagTimer || Players[i].BombTagTimer > roomBattleSeconds() * 1000)
                throw std::runtime_error("Battle time limit not applied");
        printf("PASS battle time limit: %u seconds\n", roomBattleSeconds());
        return;
    }
    if (a == "ONLINE:CHECK:READY" || a == "ONLINE:CHECK:UNREADY") {
        bool value = false;
        for (const auto& m : members())
            if (m.id == localId())
                value = m.ready;
        if (value != (a == "ONLINE:CHECK:READY"))
            throw std::runtime_error("Waiting room readiness toggle failed");
        printf("PASS waiting room: %s\n", value ? "ready" : "unready");
        return;
    }
    if (a == "ONLINE:CHECK:CONNECTING") {
        if (g_pMenuHeader->activeMenu != &joiningMenu || !joinVisibleAt ||
            GetTickCount64() - joinVisibleAt >= 1000)
            throw std::runtime_error("Connection menu did not remain visible during its first second");
        printf("PASS join UI: connecting screen visible before one second\n");
        return;
    }
    if (a == "ONLINE:CHECK:JOINED") {
        if (!connected() || joinVisibleMs < 1000 || g_pMenuHeader->activeMenu != &Menu_WaitingRoom)
            throw std::runtime_error("Join did not reach waiting room after minimum display time");
        printf("PASS join UI: connected after %llu ms of visible connection screen\n", joinVisibleMs);
        return;
    }
    if (a.rfind("ONLINE:CHECK:BOTS:", 0) == 0) {
        unsigned count = 0;
        for (const auto& member : members())
            if (member.bot) {
                ++count;
                if (!member.ready || !memberCarAllowed(member) || member.name.rfind("[BOT] ", 0) != 0)
                    throw std::runtime_error("Invalid lobby bot");
            }
        if (count != unsigned(std::stoul(a.substr(18))))
            throw std::runtime_error("Unexpected bot count");
        if (roomBots() && members().size() != roomLimit())
            throw std::runtime_error("Bots did not fill lobby");
        return;
    }
    if (a == "ONLINE:CHECK:FAILED") {
        if (!joinFailed || joinFailure.empty() || active() || g_pMenuHeader->activeMenu != &joiningMenu)
            throw std::runtime_error("Connection error was not retained on screen");
        printf("PASS join UI: retained connection error: %s\n", joinFailure.c_str());
        return;
    }
    if (a.rfind("ONLINE:TEXT:", 0) == 0) {
        textChar(1);
        for (unsigned char c : a.substr(12))
            textChar(c);
    } else if (a == "ONLINE:HOST") {
        hostRoom();
        showWaitingRoom();
    } else if (a == "ONLINE:JOIN") {
        join("127.0.0.1");
        showWaitingRoom();
    } else if (a == "ONLINE:READY")
        ready(true);
    else if (a == "ONLINE:START")
        start();
    else if (a == "ONLINE:BACK")
        returnLobby();
}
} // namespace fr_online
// Keep the original WaitingRoom menu and state-engine identity so the existing
// frontend navigation/camera transition remains the owner of the screen.
static bool hostCloseConfirm = false;
static int waitingSelection = 0;
namespace fr_online {
bool hostClosing() {
    return hostCloseConfirm;
}
} // namespace fr_online
static bool LocalReady() {
    for (const auto& m : fr_online::members())
        if (m.id == fr_online::localId())
            return m.ready;
    return false;
}
class MultiplayerOptionsEngine : public CUIStateEngine {
  public:
    HRESULT Process() override;
    WCHAR* DebugGetName() override {
        return L"Multiplayer Options";
    }
};
static MultiplayerOptionsEngine multiplayerOptions;
static void DrawRoomOption(FrMenuHeader* h, MENU*, FrMenuItem*, int index) {
    BeginTextState();
    std::wstring value;
    if (index == 0)
        value = std::to_wstring(fr_online::roomLimit());
    else if (index == 1)
        value = (fr_online::battleRoom() || fr_online::stuntRoom()) ? std::to_wstring(fr_online::roomBattleSeconds() / 60) + L":" +
                                              (fr_online::roomBattleSeconds() % 60 ? L"30" : L"00")
                                        : std::to_wstring(fr_online::roomLaps());
    else if (index == 2)
        value = fr_online::roomRating() < 0 ? L"Any"
                                            : TEXT_TABLE(TEXT_CAR_RATING_ROOKIE + fr_online::roomRating());
    else
        value = fr_online::roomBots() ? L"On" : L"Off";
    DrawMenuText(h->m_XPos + h->m_ItemTextWidth + MENU_TEXT_GAP,
                 h->m_YPos + index * (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP), MENU_TEXT_RGB_CHOICE,
                 const_cast<wchar_t*>(value.c_str()), 150);
}
static void CreateRoomOptions(FrMenuHeader* h, MENU*) {
    h->AddMenuItem(L"Players");
    h->AddMenuItem((fr_online::battleRoom() || fr_online::stuntRoom()) ? L"Time limit" :
                   fr_online::championshipRoom() ? L"Cup laps (fixed)" : L"Laps");
    h->AddMenuItem(L"Vehicle rating");
    h->AddMenuItem(L"Bots");
    for (int i = 0; i < 4; ++i) {
        h->menuItems[i]->DrawFunc = DrawRoomOption;
        h->menuItems[i]->ActiveFlags |= MENU_ITEM_VALUE_SELECTOR;
    }
    h->m_ItemDataWidth = 150;
}
static BOOL InputRoomOptions(FrMenuHeader* h, DWORD key) {
    if (key == MENU_INPUT_BACK) {
        multiplayerOptions.Return(STATEENGINE_COMPLETED);
        return TRUE;
    }
    if (key == MENU_INPUT_UP)
        return SelectPreviousMenuItem(h, h->activeMenu, nullptr);
    if (key == MENU_INPUT_DOWN)
        return SelectNextMenuItem(h, h->activeMenu, nullptr);
    if (!fr_online::host())
        return TRUE;
    if (key == MENU_INPUT_LEFT || key == MENU_INPUT_RIGHT) {
        const int delta = key == MENU_INPUT_LEFT ? -1 : 1;
        int limit = fr_online::roomLimit(), laps = fr_online::roomLaps(),
            seconds = fr_online::roomBattleSeconds(), rating = fr_online::roomRating();
        if (h->activeMenu->CurrentItemIndex == 0)
            limit = (std::max)(int(fr_online::roomHumanCount()),
                               (std::min)(int(fr_net::MaxPlayers), limit + delta));
        else if (h->activeMenu->CurrentItemIndex == 1) {
            if (fr_online::battleRoom() || fr_online::stuntRoom())
                seconds = (std::max)(30, (std::min)(fr_online::stuntRoom() ? 300 : 120, seconds + 30 * delta));
            else if (!fr_online::championshipRoom())
                laps = (std::max)(1, (std::min)(99, laps + delta));
        } else if (h->activeMenu->CurrentItemIndex == 2)
            rating = (std::max)(-1, (std::min)(int(CAR_NRATINGS) - 1, rating + delta));
        try {
            if (h->activeMenu->CurrentItemIndex == 3)
                fr_online::setRoomBots(!fr_online::roomBots());
            else
                fr_online::changeRoomRules(limit, laps, seconds, rating);
        } catch (const std::exception& e) {
            fr_online::setStatus(e.what());
        }
    }
    return TRUE;
}
static MENU roomOptionsMenu = {TEXT_OPTIONS,
                               MENU_DEFAULT | MENU_CENTRE_X | MENU_CENTRE_Y,
                               CreateRoomOptions,
                               InputRoomOptions,
                               nullptr,
                               0,
                               0};
namespace fr_online {
bool multiplayerOptionsVisible() {
    return g_pMenuHeader && g_pMenuHeader->activeMenu == &roomOptionsMenu;
}
} // namespace fr_online
HRESULT MultiplayerOptionsEngine::Process() {
    if (!fr_online::active()) {
        fr_online::showLobby();
        return S_FALSE;
    }
    if (m_State == STATEENGINE_STATE_BEGIN) {
        roomOptionsMenu.CurrentItemIndex = 0;
        g_pMenuHeader->SetNextMenu(&roomOptionsMenu);
        m_State = 1;
    }
    g_pMenuHeader->HandleMenus();
    return S_FALSE;
}
class ShowIpMessage : public CShowSimpleMessage {
    std::shared_ptr<fr_online::IpLookup> lookup;
    std::wstring message;

  public:
    void Open() {
        lookup = fr_online::lookupIpAddresses();
        message = L"Public IP: Loading...\nLocal IP: Loading...\nPort: " + std::to_wstring(fr_net::GamePort);
        Begin(nullptr, message.c_str(), TEXT_TABLE(TEXT_BUTTON_A_CONTINUE), TEXT_TABLE(TEXT_BUTTON_B_BACK));
    }
    const WCHAR* MenuTitle() const override {
        return L"Show IP";
    }
    void DrawBody(float centerX, float y) override {
        std::wistringstream rows(message);
        std::wstring line;
        while (std::getline(rows, line)) {
            float width, height;
            g_pFont->GetTextExtent(line.c_str(), &width, &height);
            const auto split = line.find(L':') + 1;
            const auto label = line.substr(0, split), value = line.substr(split);
            const float x = centerX - width * .5f;
            g_pFont->DrawText(x, y, MENU_TEXT_RGB_CHOICE, label.c_str());
            g_pFont->DrawText(x + g_pFont->GetTextWidth(label.c_str()), y, MENU_TEXT_RGB_NORMAL,
                              value.c_str());
            y += height;
        }
    }
    HRESULT Process() override {
        {
            std::lock_guard<std::mutex> guard(lookup->mutex);
            message = L"Public IP: " + lookup->publicAddress + L"\nLocal IP: " + lookup->local + L"\nPort: " +
                      std::to_wstring(fr_net::GamePort);
        }
        m_strMessage = message.c_str();
        return CShowSimpleMessage::Process();
    }
};
static ShowIpMessage showIpMessage;
static void SelectWaitingCar() {
    fr_online::ready(false);
    g_WaitingRoomStateEngine.NextState(4);
    g_WaitingRoomStateEngine.Call(&g_SelectCarStateEngine);
}
static void CreateDesktopWaitingRoom(FrMenuHeader*, MENU* m) {
    m->fWidth = 640;
    m->fHeight = 480;
}
static BOOL HandleDesktopWaitingRoom(FrMenuHeader*, DWORD key) {
    try {
        auto confirmClose = []() {
            hostCloseConfirm = true;
            g_WaitingRoomStateEngine.NextState(6);
            g_ShowSimpleMessage.Begin(
                nullptr, fr_online::host() ? L"Close the session for all players?" : L"Leave this session?",
                TEXT_TABLE(TEXT_BUTTON_A_YES), TEXT_TABLE(TEXT_BUTTON_B_NO));
        };
        if (key == MENU_INPUT_BACK) {
            confirmClose();
            return TRUE;
        }
        const int count = fr_online::host() ? 7 : 5;
        if (key == MENU_INPUT_UP || key == MENU_INPUT_DOWN) {
            const int direction = key == MENU_INPUT_UP ? count - 1 : 1;
            do {
                waitingSelection = (waitingSelection + direction) % count;
            } while (fr_online::host() && waitingSelection == 0 && !fr_online::canStart());
        }
        if (key == MENU_INPUT_LEFT || key == MENU_INPUT_RIGHT)
            return TRUE;
        if (key == MENU_INPUT_SELECT) {
            if (fr_online::host() && waitingSelection == 0) {
                if (fr_online::canStart())
                    fr_online::start();
            } else if (waitingSelection == (fr_online::host() ? 1 : 0)) {
                if (!fr_online::waitingForRace())
                    fr_online::ready(!LocalReady());
            } else if (waitingSelection == (fr_online::host() ? 3 : 2)) {
                if (!fr_online::waitingForRace())
                    SelectWaitingCar();
            } else if (waitingSelection == (fr_online::host() ? 2 : 1)) {
                g_WaitingRoomStateEngine.NextState(5);
                g_WaitingRoomStateEngine.Call(&multiplayerOptions);
            } else if (fr_online::host() && waitingSelection == 4)
                fr_online::editRoom();
            else if (waitingSelection == count - 2) {
                g_WaitingRoomStateEngine.NextState(7);
                showIpMessage.Open();
            } else
                confirmClose();
        }
    } catch (const std::exception& e) {
        fr_online::setStatus(e.what());
    }
    return TRUE;
}
static void DrawWaitingTrack(float x, float y, float width, float height) {
    auto* texture = TexInfo[gCurrentScreenTPage].Texture;
    if (!texture)
        return;
    const auto saved = fr::canvasState();
    auto& state = fr::canvasState();
    state.texture = texture;
    state.blend = false;
    state.alphaTest = false;
    state.depthTest = state.depthWrite = state.fog = false;
    state.wrap = false;
    fr::ScreenVertex v[4]{};
    v[0].p = {x, y, 0, 1};
    v[1].p = {x + width, y, 0, 1};
    v[2].p = {x + width, y + height, 0, 1};
    v[3].p = {x, y + height, 0, 1};
    for (auto& vertex : v)
        vertex.color = 0xffffffff;
    v[1].tu = v[2].tu = 1;
    v[2].tv = v[3].tv = 1;
    fr::drawScreen(fr::Primitive::Quads, v, 4);
    fr::canvasState() = saved;
}
static void DrawWaitingWarning(const std::string& warning, float left, float width, float bottom) {
    if (warning.empty())
        return;
    const float sx = g_pFont->m_fXScaleFactor, sy = g_pFont->m_fYScaleFactor;
    std::vector<std::wstring> lines;
    float scale = .8f, lineHeight = 0;
    const float availableHeight = 38.f;
    for (;;) {
        g_pFont->SetScaleFactors(scale, scale);
        lines.clear();
        std::wstring line;
        for (unsigned char c : warning) {
            if (c == '\n') {
                lines.push_back(line);
                line.clear();
                continue;
            }
            line += wchar_t(c);
            if (g_pFont->GetTextWidth(line.c_str()) > width - 24) {
                auto split = line.find_last_of(L' ');
                if (split == std::wstring::npos)
                    split = line.size() - 1;
                lines.push_back(line.substr(0, split));
                line = line.substr(split + (line[split] == L' ' ? 1 : 0));
            }
        }
        if (!line.empty())
            lines.push_back(line);
        float unused;
        g_pFont->GetTextExtent(L"Ag", &unused, &lineHeight);
        if (lines.size() * (lineHeight + 3) <= availableHeight || scale <= .45f)
            break;
        scale -= .05f;
    }
    const float top = bottom - (lines.size() * (lineHeight + 3) - 3);
    BeginTextState();
    for (size_t i = 0; i < lines.size(); ++i)
        g_pFont->DrawText(left + width * .5f, top + i * (lineHeight + 3), MENU_TEXT_RGB_CHOICE,
                          lines[i].c_str(), MENU_FONT_CENTER_X);
    g_pFont->SetScaleFactors(sx, sy);
}
static void DrawDesktopWaitingRoom(FrMenuHeader* h, MENU*) {
    const float extra = FrWideOffset() * .7f;
    const float x = h->m_XPos + 28 - extra, y = h->m_YPos + 90;
    const float panelWidth = 374 + extra * 2;
    const float nameWidth = (panelWidth - 122) * .5f;
    const float carX = x + nameWidth + 6, statusX = x + panelWidth - 110;
    const int count = fr_online::host() ? 7 : 5;
    std::vector<std::string> labels;
    if (fr_online::host())
        labels.push_back("Start Race");
    labels.push_back(LocalReady() ? "Unready" : "Ready");
    labels.push_back("Options");
    labels.push_back("Select Vehicle");
    if (fr_online::host())
        labels.push_back("Game mode / Track");
    labels.push_back("Show IP");
    labels.push_back(fr_online::host() ? "Close session" : "Leave session");
    g_pFont->SetScaleFactors(1.f, 1.f);
    float menuWidth = 0;
    for (const auto& label : labels) {
        const std::wstring w(label.begin(), label.end());
        menuWidth = (std::max)(menuWidth, g_pFont->GetTextWidth(w.c_str()));
    }
    const float menuHeight = count * MENU_TEXT_HEIGHT + (count - 1) * MENU_TEXT_VSKIP;
    const float menuX = h->m_XPos + 624 + extra - MENU_RIGHT_PAD - menuWidth;
    g_pFont->SetScaleFactors(.65f, .65f);
    float detailTextWidth, detailTextHeight;
    g_pFont->GetTextExtent(L"Ag", &detailTextWidth, &detailTextHeight);
    g_pFont->SetScaleFactors(1.f, 1.f);
    const float infoContentHeight = (std::max)(92.f, 80.f + detailTextHeight);
    const float panelGap = (std::max)(0.f, menuX - MENU_LEFT_PAD - (x - 12 + panelWidth));
    const float menuY = y + infoContentHeight + MENU_BOTTOM_PAD + panelGap + MENU_TOP_PAD;
    DrawNewSpruBox(x - 12, y - MENU_TOP_PAD, panelWidth, 365 + MENU_TOP_PAD + MENU_BOTTOM_PAD);
    DrawNewSpruBox(menuX - MENU_LEFT_PAD, menuY - MENU_TOP_PAD, menuWidth + MENU_LEFT_PAD + MENU_RIGHT_PAD,
                   menuHeight + MENU_TOP_PAD + MENU_BOTTOM_PAD);
    const float infoWidth = (std::max)(228.f, menuWidth + MENU_LEFT_PAD + MENU_RIGHT_PAD);
    const float infoX = h->m_XPos + 624 + extra - infoWidth;
    DrawNewSpruBox(infoX, y - MENU_TOP_PAD, infoWidth, infoContentHeight + MENU_TOP_PAD + MENU_BOTTOM_PAD);
    DrawWaitingTrack(infoX + 10, y + 26, 88, 66);
    BeginTextState();
    auto row = [&](float px, float py, const std::string& value, float width,
                   unsigned color = MENU_TEXT_RGB_NORMAL) { fr_online::cell(px, py, value, width, color); };
    const std::string trackName = fr_online::displayTrack();
    const std::wstring trackTitle(trackName.begin(), trackName.end());
    g_pFont->SetScaleFactors(.8f, .8f);
    const float titleWidth = g_pFont->GetTextWidth(trackTitle.c_str());
    if (titleWidth > infoWidth - 20) {
        const float titleScale = .8f * (infoWidth - 20) / titleWidth;
        g_pFont->SetScaleFactors(titleScale, titleScale);
    }
    g_pFont->DrawText(infoX + infoWidth * .5f, y, MENU_TEXT_RGB_CHOICE, trackTitle.c_str(),
                      MENU_FONT_CENTER_X);
    g_pFont->SetScaleFactors(1.f, 1.f);
    const float detailX = infoX + 106, detailWidth = infoWidth - 116;
    auto detail = [&](float py, const std::wstring& value) {
        g_pFont->SetScaleFactors(.65f, .65f);
        const float width = g_pFont->GetTextWidth(value.c_str());
        if (width > detailWidth) {
            const float scale = .65f * detailWidth / width;
            g_pFont->SetScaleFactors(scale, scale);
        }
        DrawMenuText(detailX, py, MENU_TEXT_RGB_NORMAL, const_cast<wchar_t*>(value.c_str()), detailWidth);
        g_pFont->SetScaleFactors(1.f, 1.f);
    };
    const auto modeLabel = fr_online::modeName();
    detail(y + 26, std::wstring(modeLabel.begin(), modeLabel.end()));
    detail(y + 44, (fr_online::battleRoom() || fr_online::stuntRoom())
                       ? L"Time: " + std::to_wstring(fr_online::roomBattleSeconds()) + L" sec"
                       : L"Laps: " + std::to_wstring(fr_online::roomLaps()));
    detail(y + 62,
           std::wstring(L"Vehicles: ") + (fr_online::roomRating() < 0
                                          ? L"Any"
                                          : TEXT_TABLE(TEXT_CAR_RATING_ROOKIE + fr_online::roomRating())));
    detail(y + 80, L"Max players: " + std::to_wstring(fr_online::roomLimit()));
    row(x, y, "Player", nameWidth, MENU_TEXT_RGB_CHOICE);
    row(carX, y, fr_online::championshipRoom() ? "Cup points" : "Vehicle", nameWidth, MENU_TEXT_RGB_CHOICE);
    row(statusX, y, "Status", 86, MENU_TEXT_RGB_CHOICE);
    const auto& roster = fr_online::members();
    for (size_t i = 0; i < roster.size(); ++i) {
        const auto& m = roster[i];
        const float py = y + 23 + 19 * i;
        const bool allowed = fr_online::memberCarAllowed(m);
        const unsigned statusColor = allowed && m.ready ? 0xff40ff40 : 0xffff4040;
        row(x, py, m.name, nameWidth);
        row(carX, py, fr_online::championshipRoom() ? std::to_string(fr_online::championshipPoints(m.id)) + " pts" : fr_online::displayCar(m.car), nameWidth);
        row(statusX, py, !allowed ? "Rating!" : m.ready ? "Ready" : "Not ready", 86, statusColor);
    }
    std::string warning = fr_online::status();
    // Routine connection updates do not belong in the waiting-room warning area.
    if (warning.rfind("Hosting on UDP port ", 0) == 0 || warning == "Connected" ||
        warning == "Room options updated" || warning == "Race running" ||
        warning == "Waiting for players to load" || warning == "A player left. The race continues." ||
        warning == "Select a vehicle matching the room rating")
        warning.clear();
    bool needsCar = false;
    for (const auto& member : roster) {
        if (member.id == fr_online::localId() && !fr_online::memberCarAllowed(member)) {
            needsCar = true;
            warning = "Select a vehicle matching the room rating";
            break;
        }
    }
    DrawWaitingWarning(warning, x - 2, panelWidth - 20, y + 365);
    for (int n = 0; n < count; ++n) {
        const std::wstring label(labels[n].begin(), labels[n].end());
        unsigned color = fr_online::host() && n == 0 && !fr_online::canStart() ? MENU_TEXT_RGB_LOLITE
                         : waitingSelection == n                               ? MENU_TEXT_RGB_HILITE
                                                                               : MENU_TEXT_RGB_NORMAL;
        if (needsCar && n == (fr_online::host() ? 3 : 2) && waitingSelection != n)
            color = (GetTickCount64() / 500) % 2 ? MENU_TEXT_RGB_NORMAL : MENU_TEXT_RGB_CHOICE;
        DrawMenuText(menuX, menuY + n * (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP), color,
                     const_cast<wchar_t*>(label.c_str()), menuWidth + 1);
    }
}
MENU Menu_WaitingRoom = {TEXT_WAITINGROOM,
                         MENU_DEFAULT | MENU_NOBOX,
                         CreateDesktopWaitingRoom,
                         HandleDesktopWaitingRoom,
                         DrawDesktopWaitingRoom,
                         0,
                         0};
CWaitingRoomStateEngine g_WaitingRoomStateEngine;
HRESULT CWaitingRoomStateEngine::Process() {
    if (m_State == 7)
        m_State = 1;
    if (m_State == 6) {
        hostCloseConfirm = false;
        if (g_ShowSimpleMessage.GetStatus() == STATEENGINE_COMPLETED) {
            fr_online::leave();
            fr_online::showLobby();
            return S_FALSE;
        }
        m_State = 1;
    }

    if (!fr_online::active()) {
        fr_online::showLobby();
        return S_FALSE;
    }
    if (m_State == 5) {
        m_State = STATEENGINE_STATE_BEGIN;
    }
    if (m_State == 4) {
        if (g_SelectCarStateEngine.GetStatus() != STATEENGINE_TERMINATED)
            fr_online::updateCar();
        fr_online::ready(false);
        m_State = STATEENGINE_STATE_BEGIN;
    }
    if (m_State == STATEENGINE_STATE_BEGIN) {
        hostCloseConfirm = false;
        waitingSelection = fr_online::host() && !fr_online::canStart() ? 1 : 0;
        g_pMenuHeader->SetNextMenu(&Menu_WaitingRoom);
        g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_MULTI);
        m_State = 1;
    }
    if (fr_online::host() && waitingSelection == 0 && !fr_online::canStart())
        waitingSelection = 1;
    const int track = fr_online::roomTrack();
    if (track >= 0)
        gTrackScreenLevelNum = track;
    g_pMenuHeader->HandleMenus();
    return S_FALSE;
}

namespace fr_online {
namespace {
BattleNotice battleNotice;
}
void resetBattleNotice() {
    battleNotice.reset();
}
void drawBattleNotice() {
    if (!active() || GameSettings.GameType != GAMETYPE_NETWORK_BATTLETAG)
        return;
    const auto now = GetTickCount64();
    const auto* holder = FoxObj ? FoxObj->player : nullptr;
    battleNotice.update(holder ? int(holder->Slot) : -1, holder ? holder->PlayerName : "", now);
    if (!battleNotice.visible(now) || GameSettings.Paws || !PLR_LocalPlayer)
        return;
    const bool other = !battleNotice.unclaimed() && holder != PLR_LocalPlayer;
    const std::string name = battleNotice.name();
    const std::wstring yellow = other                      ? std::wstring(name.begin(), name.end())
                                : battleNotice.unclaimed() ? L"Find the star!"
                                                           : L"Star captured!";
    const std::wstring white = other ? L" captured the star!" : L"";
    const float sx = g_pFont->m_fXScaleFactor, sy = g_pFont->m_fYScaleFactor;
    g_pFont->SetScaleFactors(.8f, .8f);
    const std::wstring line = yellow + white;
    const float fit = (std::min)(1.f, 400.f / (std::max)(1.f, g_pFont->GetTextWidth(line.c_str())));
    g_pFont->SetScaleFactors(.8f * fit, .8f * fit);
    float width, height;
    g_pFont->GetTextExtent(line.c_str(), &width, &height);
    const float y = 16.f, pad = 12.f, x = 320.f - width * .5f;
    DrawNewSpruBox(x - pad, y, width + 2 * pad, height + 2 * pad);
    BeginTextState();
    g_pFont->DrawText(x, y + pad, MENU_TEXT_RGB_CHOICE, yellow.c_str());
    if (!white.empty())
        g_pFont->DrawText(x + g_pFont->GetTextWidth(yellow.c_str()), y + pad, MENU_TEXT_RGB_NORMAL,
                          white.c_str());
    g_pFont->SetScaleFactors(sx, sy);
}
} // namespace fr_online
