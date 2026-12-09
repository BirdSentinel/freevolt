#include "system/fr_system_content.h"
#include "race/fr_race_boat.h"
#include "race/fr_custom_championship.h"
#include <vector>
#include "race/fr_race_backdrop.h"
#include "race/fr_replay_archive.h"
#include "race/fr_race_split_screen.h"
#include "nav/fr_nav_battle_bots.h"
#include "ui/fr_ui_car_preview.h"
#include "system/fr_system_engine_headers.h"
#include "ui/fr_ui_text.h"
#include "render/fr_render_hud.h"
#include "render/fr_render_hud_settings.h"
#include "sound/fr_sound_music.h"
#include "race/fr_race_loop.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_enter_name.h"
#include "ui/fr_ui_select_car.h"
#include "ui/fr_ui_select_track.h"
#include "ui/fr_ui_top_level_menu.h"
#include "race/fr_race_championship.h"
#include "race/fr_race_cheats.h"
#include "vehicle/fr_vehicle_skins.h"
#include "vehicle/fr_vehicle_options.h"
#include "network/fr_network_session.h"
#include "render/fr_render_frame.h"
#include "nav/fr_nav_route_guide.h"
#include "input/fr_input_gamepad.h"
#include "input/fr_input_desktop.h"
#include "platform/fr_platform_sdl_platform.h"
#include "input/fr_input_yaw_settings.h"
#include <algorithm>
#include <stdexcept>
extern MENU Menu_InGameOptions;

namespace {
int nextAllowedCar(int current, int step) {
    for (int n = 1; n <= NCarTypes; ++n) {
        const int car = (current + step * n + NCarTypes) % NCarTypes;
        if (FrSplitCarAllowed(car)) return car;
    }
    return current;
}
struct Slot { int stage = 0; unsigned wins = 0; int skin = 0; bool skinMode = false; int cursor = 29; bool lower = false; } slots[4];
int bots = 4, seconds = 120, mode = GAMETYPE_SINGLE, cup = 0, cupRound = 0;
long points[MAX_NUM_PLAYERS]{};
long cupCars[MAX_NUM_PLAYERS]{};
long savedHud = 0;
bool finished = false, leaveRace = false;
float readyTime = 0;
float stuntElapsed = 0;
float resultsElapsed = 0;
WCHAR resultsContinue[64]{};
std::vector<unsigned char> stuntStars[4];
struct StarEffect { unsigned long collectedAt = 0; FrVector3 velocity{}; };
std::vector<StarEffect> stuntStarEffects[4];
long stuntScores[4]{};
bool cameraPressed[4]{};
CAMERA* cameras[4]{};
FrPlayer* locals[4]{};
WCHAR pauseTitle[128] = L"Paused";
WCHAR resultRows[4][128]{};
TITLESCREENVARS savedTitle;
MENU lobby, difficulty, modes, options, cups, leave, pauseMenu, results, multiplayer;
class SplitEngine : public CUIStateEngine {
public:
    HRESULT Process() override;
    WCHAR* DebugGetName() override { return L"SplitScreen"; }
} engine;
void selectPlayer(int i) {
    FrSplitInput.owner = i;
    gTitleScreenVars.iCurrentPlayer = i;
    gTitleScreenVars.pCurrentPlayer = &gTitleScreenVars.PlayerData[i];
}
void showLobby() {
    readyTime = 0;
    selectPlayer(0);
    FrSplitInput.joining = true;
    g_pMenuHeader->SetNextMenu(&lobby);
    engine.NextState(1);
}
void startSession() {
    savedTitle = gTitleScreenVars;
    savedHud = FrHudColor;
    FrSplitInput = {};
    FrSplitInput.active = true;
    for (auto& s : slots) s = {};
    // The device opening split screen already owns Player 1. Reserve it now,
    // before the setup menus, so Choose cars opens directly in its name editor.
    FrSplitInput.joining = true;
    FrSplitJoin(FrActiveMenuGamepad());
    FrSplitInput.joining = false;
    slots[0].stage = 1;
    for (int i = 1; i < 4; ++i) {
        auto& p = gTitleScreenVars.PlayerData[i];
        p = {};
        sprintf(p.nameEnter, "Player%d", i + 1);
        p.iCarNum = gTitleScreenVars.PlayerData[0].iCarNum;
    }
    gTitleScreenVars.bAllowDemoToRun = FALSE;
    GameSettings.RandomCars = GameSettings.RandomTrack = FALSE;
    selectPlayer(0);
    engine.NextState(30);
    g_pMenuHeader->SetNextMenu(&difficulty);
}
BOOL navigate(FrMenuHeader* h, DWORD input) {
    if (input == MENU_INPUT_UP) return SelectPreviousMenuItem(h, h->activeMenu, nullptr);
    if (input == MENU_INPUT_DOWN) return SelectNextMenuItem(h, h->activeMenu, nullptr);
    return FALSE;
}
void createLobby(FrMenuHeader* h, MENU* m) {
    h->AddMenuItem(L""); m->fWidth = 640; m->fHeight = 350;
}
// Stages: 0 newly joined, 1 name editor, 2 car selector, 3 ready.
void editName(int i, unsigned ch) {
    auto& p = gTitleScreenVars.PlayerData[i];
    size_t n = strlen(p.nameEnter);
    if (ch == 1) p.nameEnter[0] = 0;
    else if (ch == 8 && n) p.nameEnter[n - 1] = 0;
    else if (ch >= 32 && ch < 127 && n < MAX_PLAYER_NAME - 1) {
        p.nameEnter[n] = char(ch); p.nameEnter[n + 1] = 0;
    }
    p.nameEnterPos = strlen(p.nameEnter);
    if (p.nameEnterPos != n)
        g_SoundEngine.Play2DSound(EFFECT_MenuLeftRight, FALSE, NULL, 44100);
}
void acceptName(int i) {
    auto& p = gTitleScreenVars.PlayerData[i];
    if (!FrSplitCarAllowed(p.iCarNum)) {
        p.iCarNum = nextAllowedCar(p.iCarNum, 1);
        slots[i].skin = 0;
        slots[i].skinMode = false;
    }
    if (!p.nameEnter[0]) sprintf(p.nameEnter, "Player%d", i + 1);
    if (!i) strncpy(RegistrySettings.PlayerName, p.nameEnter, MAX_PLAYER_NAME);
    slots[i].stage = 2;
}
void drawLobby(FrMenuHeader* h, MENU*) {
    const float dx = h->m_XPos - 320, dy = h->m_YPos - 90;
    auto sx = g_pFont->m_fXScaleFactor, sy = g_pFont->m_fYScaleFactor;
    static float cursorTime = 0;
    cursorTime = fmodf(cursorTime + float(TimeStep), 1.f);
    for (int i = 0; i < 4; ++i) {
        const float width = 298;
        const float height = (480 + 2 * FrTallOffset() - 24) * .5f;
        const float x = 16 + (i % 2) * 310.f + dx;
        const float y = 8 - FrTallOffset() + (i / 2) * (height + 8) + dy;
        DrawNewSpruBox(x, y, width, height);
        g_pFont->SetScaleFactors(.65f, .65f);
        WCHAR text[128];
        auto drawHeading = [&] {
            g_pFont->SetScaleFactors(.65f, .65f);
            if (i < FrSplitInput.count) swprintf(text, L"%S", gTitleScreenVars.PlayerData[i].nameEnter);
            else swprintf(text, L"Player %d", i + 1);
            DrawMenuText(x + 12, y + 9, MENU_COLOR_OPAQUE | FrSplitHudRgb(i), text, width - 130);
            swprintf(text, L"%u", slots[i].wins);
            BeginTextState();
            const float right = x + width - 12;
            const float labelRight = right - g_pFont->GetTextWidth(text) - g_pFont->GetTextWidth(L" ");
            g_pFont->DrawText(labelRight, y + 9, MENU_COLOR_OPAQUE | MENU_COLOR_CYAN, L"Wins:", MENU_FONT_RIGHT);
            g_pFont->DrawText(right, y + 9, MENU_COLOR_OPAQUE | MENU_COLOR_WHITE, text, MENU_FONT_RIGHT);
        };
        if (i >= FrSplitInput.count) {
            BeginTextState();
            g_pFont->DrawText(x + width * .5f, y + height * .5f, MENU_COLOR_OPAQUE | MENU_TEXT_RGB_NORMAL,
                L"Press START to join", MENU_FONT_CENTER_X | MENU_FONT_CENTER_Y, width - 32);
            continue;
        }
        auto& slot = slots[i]; auto& p = gTitleScreenVars.PlayerData[i];
        if (slot.stage == 1) {
            const bool keyboard = FrSplitInput.devices[i] == 0;
            g_pFont->SetScaleFactors(1.f, 1.f);
            swprintf(text, L"%S_", p.nameEnter);
            const float fit = (std::min)(1.f, (width - 40) / (std::max)(1.f, g_pFont->GetTextWidth(text)));
            g_pFont->SetScaleFactors(fit, fit);
            const float left = x + (width - g_pFont->GetTextWidth(text)) * .5f;
            const float nameY = y + height * (keyboard ? .5f : .32f);
            swprintf(text, L"%S", p.nameEnter);
            BeginTextState();
            g_pFont->DrawText(left, nameY, MENU_COLOR_OPAQUE | FrSplitHudRgb(i), text, MENU_FONT_CENTER_Y);
            if (cursorTime < .5f)
                g_pFont->DrawText(left + g_pFont->GetTextWidth(text), nameY,
                    MENU_COLOR_OPAQUE | FrSplitHudRgb(i), L"_", MENU_FONT_CENTER_Y);
            if (!keyboard) {
                const float spacing = (std::min)(30.f, (width - 36) / 10.f);
                const float gridLeft = x + width * .5f - spacing * 4.5f;
                for (int c = 0; c < 30; ++c) {
                    if (c < 26) swprintf(text, L"%c", (slot.lower ? L'a' : L'A') + c);
                    else wcscpy(text, c == 26 ? L"_" : c == 27 ? L"0" : c == 28 ? L"DEL" : L"OK");
                    g_pFont->SetScaleFactors(c >= 28 ? .5f : .7f, .7f);
                    g_pFont->DrawText(gridLeft + (c % 10) * spacing, y + height * .52f + (c / 10) * 25.f,
                        MENU_COLOR_OPAQUE | (c == slot.cursor ? MENU_TEXT_RGB_HILITE : MENU_TEXT_RGB_NORMAL), text,
                        MENU_FONT_CENTER_X | MENU_FONT_CENTER_Y);
                }
            }
        } else {
            const float aspect = (4.f / 3.f) / FrHorizontalScale();
            const int owner = FrSplitInput.owner;
            selectPlayer(i);
            const float scale = (std::min)((width - 16) / 592.f, (height - 34) / 335.f);
            const float hx = (std::min)(1.f, FrHorizontalScale());
            const float hy = (std::min)(1.f, 1.f / FrHorizontalScale());
            FrSetSceneViewport((320 + (x + width * .5f - 320 * scale - 320) * hx) / 640.f,
                (240 + (y + 25 - 90 * scale - 240) * hy) / 480.f, scale * hx, scale * hy);
            FrSetLocalViewportScissor(true);
            FrSetDisplayAspect(4.f / 3.f);
            g_pFont->SetScaleFactors(1, 1);
            const float barScale = (width - 12) / 592.f;
            FrSetLocalCarouselWidth(592);
            FrSetLocalCarouselViewport(
                (320 + (x + width * .5f - 320 * barScale - 320) * hx) / 640.f,
                (240 + (y + height - 8 - 485 * barScale - 240) * hy) / 480.f, barScale * hx, barScale * hy,
                (320 + (x + width * .5f - 320 * scale - 320) * hx) / 640.f,
                (240 + (y + 25 - 90 * scale - 240) * hy) / 480.f, scale * hx, scale * hy);
            FrDrawLocalCarSelector(h, i, slot.skin, slot.skinMode);
            FrSetLocalCarouselWidth(592);
            FrClearSceneScissor();
            FrSetLocalViewportScissor(false);
            FrSetSceneViewport(0, 0, 0, 0);
            FrSetDisplayAspect(aspect);
            selectPlayer(owner);
        }
        // Draw labels last so the enlarged model remains underneath all text.
        if (slot.stage != 1) drawHeading();
        if (slot.stage == 3) {
            g_pFont->SetScaleFactors(.5f, .5f);
            DrawMenuText(x + width - 125, y + 11, MENU_TEXT_RGB_CHOICE, L"Ready!");
        }
        if (!FrSplitInput.connected[i]) {
            g_pFont->SetScaleFactors(.55f, .55f);
            DrawMenuText(x + 14, y + 151, MENU_TEXT_RGB_HILITE, L"Reconnect and press START");
        }
    }

    g_pFont->SetScaleFactors(sx, sy);
}
BOOL handleLobby(FrMenuHeader* h, DWORD input) {
    if (input == MENU_INPUT_BACK) {
        FrSplitInput.joining = false; readyTime = 0;
        engine.NextState(30); h->SetNextMenu(&options); return TRUE;
    }
    return FALSE;
}
void createMultiplayer(FrMenuHeader* h, MENU*) { h->AddMenuItem(L"Online"); h->AddMenuItem(L"Split Screen"); }
BOOL handleMultiplayer(FrMenuHeader* h, DWORD input) {
    if (navigate(h, input)) return TRUE;
    if (input == MENU_INPUT_BACK) { engine.Return(STATEENGINE_TERMINATED); return TRUE; }
    if (input == MENU_INPUT_SELECT) {
        if (h->activeMenu->CurrentItemIndex == 1) startSession();
        else { engine.Return(STATEENGINE_TERMINATED); fr_online::openMenu(); }
        return TRUE;
    }
    return FALSE;
}
std::vector<long> visibleModes, visibleCups;
void createModes(FrMenuHeader* h, MENU*) {
    visibleModes.clear();
    const long types[]={GAMETYPE_SINGLE,GAMETYPE_CHAMPIONSHIP,GAMETYPE_NETWORK_BATTLETAG,GAMETYPE_TRAINING,FR_MENU_MODE_BOAT};
    const wchar_t* labels[]={L"Single Race",L"Championship",L"Battle Tag",L"Stunt Arena",L"Boat Racing"};
    for (int i=0;i<5;++i) if (FrModeInstalled(types[i])) { visibleModes.push_back(types[i]); h->AddMenuItem(labels[i]); }
}
void createDifficulty(FrMenuHeader* h, MENU* m) {
    for (int i = 0; i < 4; ++i) h->AddMenuItem(TEXT_TABLE(TEXT_MODE_SIMULATION + i));
    m->CurrentItemIndex = gTitleScreenVars.playMode;
}
BOOL handleDifficulty(FrMenuHeader* h, DWORD input) {
    if (navigate(h, input)) return TRUE;
    if (input == MENU_INPUT_BACK) { leaveRace = false; h->SetNextMenu(&leave); return TRUE; }
    if (input == MENU_INPUT_SELECT) {
        gTitleScreenVars.playMode = h->activeMenu->CurrentItemIndex;
        h->SetNextMenu(&modes); return TRUE;
    }
    return FALSE;
}
void chooseTrack(FrMenuHeader* h) {
    if (mode == GAMETYPE_CHAMPIONSHIP) h->SetNextMenu(&cups);
    else { engine.NextState(20); engine.Call(&g_SelectTrackStateEngine); }
}
BOOL handleModes(FrMenuHeader* h, DWORD input) {
    if (navigate(h, input)) return TRUE;
    if (input == MENU_INPUT_BACK) { h->SetNextMenu(&difficulty); return TRUE; }
    if (input == MENU_INPUT_SELECT) {
        mode = visibleModes.at(h->activeMenu->CurrentItemIndex);
        // Boat Racing is a single race restricted to boats and boat tracks.
        FrBoatRacing = mode == FR_MENU_MODE_BOAT;
        if (FrBoatRacing) mode = GAMETYPE_SINGLE;
        if (mode == GAMETYPE_TRAINING) seconds = std::clamp(seconds, 30, 300);
        GameSettings.GameType = mode == GAMETYPE_CHAMPIONSHIP ? GAMETYPE_SINGLE : mode;
        chooseTrack(h); return TRUE;
    }
    return FALSE;
}
int optionCount() { return mode == GAMETYPE_TRAINING ? 5 :
    (mode == GAMETYPE_CHAMPIONSHIP || mode == GAMETYPE_NETWORK_BATTLETAG) ? 6 : 7; }
int optionField(int row) {
    if (mode == GAMETYPE_NETWORK_BATTLETAG) return row >= 3 ? row + 1 : row;
    return mode == GAMETYPE_TRAINING ? (row == 0 ? 0 : row + 2) :
        row + (mode == GAMETYPE_CHAMPIONSHIP ? 1 : 0);
}
void drawOption(FrMenuHeader* h, MENU* m, FrMenuItem*, int row) {
    const int count = optionCount();
    if (row == count - 2) return;
    const bool selected = row == m->CurrentItemIndex;
    const float y = h->m_YPos + row * (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP);
    if (row == count - 1) {
        BeginTextState();
        g_pFont->DrawText(h->m_XPos + h->m_XSize * .5f, y,
            MENU_COLOR_OPAQUE | (selected ? MENU_TEXT_RGB_HILITE : MENU_TEXT_RGB_NORMAL),
            L"Choose vehicles", MENU_FONT_CENTER_X, h->m_XSize - 20);
        return;
    }
    const int field = optionField(row);
    WCHAR value[64]; WCHAR* label;
    if (field == 0) {
        label = mode == GAMETYPE_TRAINING ? L"Time limit" : mode == GAMETYPE_NETWORK_BATTLETAG ? L"Star time" : L"Laps";
        if (mode == GAMETYPE_NETWORK_BATTLETAG || mode == GAMETYPE_TRAINING) swprintf(value, L"%d seconds", seconds);
        else swprintf(value, L"%d", int(gTitleScreenVars.numberOfLaps));
    } else if (field == 1) {
        label = L"Bots";
        if (mode == GAMETYPE_CHAMPIONSHIP) wcscpy(value, bots ? L"On" : L"Off");
        else swprintf(value, L"%d", bots);
    } else if (field == 2) { label = L"Pickups"; wcscpy(value, gTitleScreenVars.pickUps ? L"On" : L"Off"); }
    else if (field == 3) { label = L"Collision"; wcscpy(value, FrSplitInput.carCollisions ? L"On" : L"Off"); }
    else { label = L"Vehicle rating"; wcscpy(value, FrSplitInput.carRating < 0 ? L"Any" :
        TEXT_TABLE(TEXT_CAR_RATING_ROOKIE + FrSplitInput.carRating)); }
    DrawMenuText(h->m_XPos, y, selected ? MENU_TEXT_RGB_HILITE : MENU_TEXT_RGB_NORMAL, label, 230);
    DrawMenuTextWithArrows(selected, h->m_XPos + 250, y, MENU_TEXT_RGB_NORMAL, value, 150);
}
void createOptions(FrMenuHeader* h, MENU* m) {
    const int count = optionCount();
    for (int i = 0; i < count; ++i) {
        h->AddMenuItem(L" "); h->menuItems[i]->DrawFunc = drawOption;
        if (i == count - 2) h->menuItems[i]->ActiveFlags = 0;
        if (i < count - 2) h->menuItems[i]->ActiveFlags |= MENU_ITEM_VALUE_SELECTOR;
    }
    m->fWidth = 420; m->fHeight = count * (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP);
}
void launch() {
    selectPlayer(0);
    FrSplitInput.joining = false;
    FrSplitInput.racing = true;
    if (mode == GAMETYPE_TRAINING) bots = 0;
    bots = std::clamp(bots, 0, MAX_RACE_CARS - FrSplitInput.count);
    if (mode == GAMETYPE_CHAMPIONSHIP && bots) bots = 8 - FrSplitInput.count;
    if (mode == GAMETYPE_CHAMPIONSHIP) { CupTable = {}; CupTable.CupType = cup; }
    gTitleScreenVars.numberOfPlayers = FrSplitInput.count;
    gTitleScreenVars.numberOfCars = FrSplitInput.count + bots;
    g_bTitleScreenRunGame = TRUE;
    g_pMenuHeader->SetNextMenu(nullptr);
    g_pActiveStateEngine = nullptr;
}
BOOL handleOptions(FrMenuHeader* h, DWORD input) {
    if (navigate(h, input)) return TRUE;
    if (input == MENU_INPUT_BACK) { chooseTrack(h); return TRUE; }
    const int row = optionField(h->activeMenu->CurrentItemIndex);
    const int step = input == MENU_INPUT_LEFT ? -1 : 1;
    if (input == MENU_INPUT_LEFT || input == MENU_INPUT_RIGHT || input == MENU_INPUT_SELECT) {
        if (row == 0) {
            if (mode == GAMETYPE_NETWORK_BATTLETAG || mode == GAMETYPE_TRAINING)
                seconds = std::clamp(seconds + step * 30, 30, mode == GAMETYPE_TRAINING ? 300 : 600);
            else gTitleScreenVars.numberOfLaps = std::clamp(gTitleScreenVars.numberOfLaps + step, 1L, 20L);
        } else if (row == 1) {
            if (mode == GAMETYPE_CHAMPIONSHIP) bots = bots ? 0 : 8 - FrSplitInput.count;
            else bots = std::clamp(bots + step, 0, MAX_RACE_CARS - (std::max)(2, FrSplitInput.count));
        }
        else if (row == 2) gTitleScreenVars.pickUps = !gTitleScreenVars.pickUps;
        else if (row == 3) FrSplitInput.carCollisions = !FrSplitInput.carCollisions;
        else if (row == 4) {
            const int rating = std::clamp(FrSplitInput.carRating + step, -1, int(CAR_NRATINGS) - 1);
            bool human = false, cpu = false;
            for (int car = 0; car < NCarTypes; ++car) if (rating < 0 || CarInfo[car].Rating == rating) {
                human = true;
                cpu |= FrCarOptionsFor(car).cpuSelectable;
            }
            if (human && (mode == GAMETYPE_TRAINING || !bots || cpu)) FrSplitInput.carRating = rating;
        }

        else if (input == MENU_INPUT_SELECT) {
            std::fill(std::begin(points), std::end(points), 0);
            cupRound = 0;
            for (int i = 0; i < FrSplitInput.count; ++i) {
                // Existing players keep their accepted name between races.
                // Revalidate their car against any newly selected rating.
                if (slots[i].stage >= 2) acceptName(i);
                else slots[i].stage = 1;
                slots[i].skinMode = false;
            }
            showLobby();
        }
        return TRUE;
    }
    return FALSE;
}
void createCups(FrMenuHeader* h, MENU*) {
    visibleCups.clear();
    const wchar_t* labels[]={L"Bronze Cup",L"Silver Cup",L"Gold Cup",L"Platinum Cup"};
    for (int i=0;i<4;++i) if (FrCupInstalled(i+1)) { visibleCups.push_back(i+1); h->AddMenuItem(labels[i]); }
    FrCustomAddSelector(h);
}
BOOL handleCups(FrMenuHeader* h, DWORD input) {
    if (FrCustomCycle(h, input)) return TRUE;
    if (input == MENU_INPUT_SELECT && FrCustomSelectorSelected(h)) {
        if (!FrCustomSelect()) return FALSE; cup = CUSTOM_CUP; h->SetNextMenu(&options); return TRUE;
    }
    if (navigate(h, input)) return TRUE;
    if (input == MENU_INPUT_BACK) { h->SetNextMenu(&modes); return TRUE; }
    if (input == MENU_INPUT_SELECT) { cup = visibleCups.at(h->activeMenu->CurrentItemIndex); h->SetNextMenu(&options); return TRUE; }
    return FALSE;
}
void createLeave(FrMenuHeader* h, MENU*) {
    h->AddMenuItem(L"Cancel"); h->AddMenuItem(leaveRace ? L"Return to game mode selection" : L"Leave and reset wins");
}
BOOL handleLeave(FrMenuHeader* h, DWORD input) {
    if (navigate(h, input)) return TRUE;
    if (input == MENU_INPUT_BACK || (input == MENU_INPUT_SELECT && !h->activeMenu->CurrentItemIndex)) {
        if (leaveRace) h->SetNextMenu(&pauseMenu); else h->SetNextMenu(&difficulty);
        return TRUE;
    }
    if (input == MENU_INPUT_SELECT) {
        if (leaveRace) GameLoopQuit = GAMELOOP_QUIT_FRONTEND;
        else {
            FrSplitInput = {};
            for (auto& s : slots) s = {};
            gTitleScreenVars = savedTitle;
            selectPlayer(0);
            FrHudColor = savedHud;
            g_TopLevelMenuStateEngine.MakeActive(nullptr);
        }
        return TRUE;
    }
    return FALSE;
}
void createPause(FrMenuHeader* h, MENU* m) {
    m->TextIndex = (intptr_t)pauseTitle;
    bool missing = false;
    for (int i = 0; i < FrSplitInput.count; ++i) missing |= !FrSplitInput.connected[i];
    h->AddMenuItem(missing ? L"Reconnect with START, then resume" : L"Resume");
    h->AddMenuItem(L"Options");
    h->AddMenuItem(L"Return to game mode selection");
}
BOOL handlePause(FrMenuHeader* h, DWORD input) {
    if (navigate(h, input)) return TRUE;
    if (input == MENU_INPUT_BACK || (input == MENU_INPUT_SELECT && !h->activeMenu->CurrentItemIndex)) {
        for (int i = 0; i < FrSplitInput.count; ++i) if (!FrSplitInput.connected[i]) return TRUE;
        GameSettings.Paws = FALSE; selectPlayer(0);
        g_SoundEngine.ResumeAll();
        if (RegistrySettings.MusicOn) g_MusicManager.Play();
        h->SetNextMenu(nullptr); g_pActiveStateEngine = nullptr; return TRUE;
    }
    if (input == MENU_INPUT_SELECT) {
        if (h->activeMenu->CurrentItemIndex == 1) h->SetNextMenu(&Menu_InGameOptions);
        else GameLoopQuit = GAMELOOP_QUIT_FRONTEND;
        return TRUE;
    }
    return FALSE;
}
void drawResultRow(FrMenuHeader* h, MENU*, FrMenuItem*, int index) {
    WCHAR name[128];
    swprintf(name, L"%S", gTitleScreenVars.PlayerData[index].nameEnter);
    const WCHAR* row = resultRows[index];
    const WCHAR* nameStart = wcsstr(row, name);
    if (!nameStart) return;
    WCHAR prefix[128]{};
    wcsncpy(prefix, row, nameStart - row);
    const WCHAR* suffix = nameStart + wcslen(name);
    const float y = h->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * index;
    float x = h->m_XPos;
    DrawMenuText(x, y, MENU_TEXT_RGB_NORMAL, prefix);
    x += g_pFont->GetTextWidth(prefix);
    DrawMenuText(x, y, MENU_COLOR_OPAQUE | FrSplitHudRgb(index), name);
    x += g_pFont->GetTextWidth(name);
    DrawMenuText(x, y, MENU_TEXT_RGB_NORMAL, const_cast<WCHAR*>(suffix));
}
void createResults(FrMenuHeader* h, MENU*) {
    for (int i = 0; i < FrSplitInput.count; ++i) {
        auto* text = resultRows[i];
        long rank = locals[i]->RaceFinishPos + 1;
        if (mode == GAMETYPE_NETWORK_BATTLETAG && !locals[i]->RaceFinishTime) {
            rank = 1;
            for (auto* p = PLR_PlayerHead; p; p = p->next)
                if (p != locals[i] && (p->RaceFinishTime || p->BombTagTimer < locals[i]->BombTagTimer)) ++rank;
        }
        swprintf(text, mode == GAMETYPE_CHAMPIONSHIP ? L"%S: %ld points | Wins: %u" : L"%S: %lu. | Wins: %u",
            gTitleScreenVars.PlayerData[i].nameEnter,
            mode == GAMETYPE_CHAMPIONSHIP ? points[i] : rank, slots[i].wins);
        if (mode == GAMETYPE_TRAINING) swprintf(text, L"%ld. %S: %ld stars | Wins: %u",
            rank, locals[i]->PlayerName, stuntScores[i], slots[i].wins);
        // The callback draws the name and score separately; reserve its width
        // without drawing the default inactive (grey) label over it.
        h->AddMenuItem(L" ", MENU_ITEM_INACTIVE);
        h->m_ItemTextWidth = (std::max)(h->m_ItemTextWidth, g_pFont->GetTextWidth(text));
        h->menuItems[h->menuItemCount - 1]->DrawFunc = drawResultRow;
    }
    h->AddMenuItem(resultsContinue);
    h->m_ItemTextWidth = (std::max)(h->m_ItemTextWidth,
        g_pFont->GetTextWidth(L"Press Start to continue"));
    results.CurrentItemIndex = FrSplitInput.count;
}
BOOL handleResults(FrMenuHeader*, DWORD input) {
    if (!FrSplitResultsCanContinue()) return TRUE;
    if (input != MENU_INPUT_SELECT) return FALSE;
    if (mode == GAMETYPE_CHAMPIONSHIP && cupRound + 1 < CupData[cup].NRaces) {
        ++cupRound;
        FrSplitPrepareRace();
        GameLoopQuit = GAMELOOP_QUIT_RESTART;
    } else GameLoopQuit = GAMELOOP_QUIT_FRONTEND;
    return TRUE;
}
long FrSplitChampionshipTableVisibleInternal() {
    return FrSplitInput.racing && mode == GAMETYPE_CHAMPIONSHIP && finished;
}
void continueCup() {
    if (cupRound + 1 < CupData[cup].NRaces) {
        ++cupRound; FrSplitPrepareRace(); GameLoopQuit = GAMELOOP_QUIT_RESTART;
    } else {
        CupTable.CupCompleted = TRUE;
        for (int i = 0; i < 3; ++i)
            CupTable.WinLoseCarType[i] = CupTable.PlayerOrder[(std::min)(i, int(StartData.PlayerNum) - 1)].CarType;
        CupTable.WinLoseCarType[3] = gTitleScreenVars.PlayerData[0].iCarNum;
        g_bShowWinLoseSequence = TRUE;
        GameLoopQuit = GAMELOOP_QUIT_FRONTEND;
    }
    g_pMenuHeader->ClearMenuHeader(); g_pActiveStateEngine = nullptr;
}
HRESULT SplitEngine::Process() {
    if (FrSplitInput.racing && finished) {
        resultsElapsed += (std::max)(0.f, float(RealTimeStep));
        if (FrSplitResultsCanContinue())
            wcscpy(resultsContinue, L"Press Start to continue");
    }
    if (m_State == 81) {
        if (FrSplitResultsCanContinue() && (g_Controllers[0].dwMenuInput == MENU_INPUT_CODE_A_BUTTON ||
            g_Controllers[0].dwMenuInput == MENU_INPUT_CODE_START_BUTTON))
            FrReplayOpenResults();
        return S_FALSE;
    }
    if (m_State == 80) {
        if (FrChampionshipTableOffscreen()) { FrReplayOpenResults(continueCup); return S_FALSE; }
        const auto held = g_bAnyButtonPressed;
        const auto step = TimeStep;
        TimeStep = RealTimeStep;
        g_bAnyButtonPressed = FrSplitResultsCanContinue() &&
            (g_Controllers[0].dwMenuInput == MENU_INPUT_CODE_A_BUTTON ||
             g_Controllers[0].dwMenuInput == MENU_INPUT_CODE_START_BUTTON);
        MaintainChampionshipEndScreens();
        g_bAnyButtonPressed = held; TimeStep = step;
        return S_FALSE;
    }
    if (m_State == 0) { g_pMenuHeader->SetNextMenu(&multiplayer); m_State = 100; }
    if (m_State == 1 && g_pMenuHeader->activeMenu == &lobby && g_pMenuHeader->pendingMenu == &lobby &&
        g_pMenuHeader->m_State == MENU_STATE_PROCESSING) {
        for (int i = 0; i < FrSplitInput.count; ++i) {
            auto& slot = slots[i]; auto& p = gTitleScreenVars.PlayerData[i];
            if (!slot.stage) { slot.stage = 1; g_Controllers[i].dwMenuInput = MENU_INPUT_CODE_NONE; continue; }
            if (!FrSplitInput.connected[i]) continue;
            const auto in = g_Controllers[i].dwMenuInput;
            const auto previous = slot;
            const auto previousCar = p.iCarNum;
            const bool confirm = in == MENU_INPUT_CODE_A_BUTTON || in == MENU_INPUT_CODE_START_BUTTON;
            if (slot.stage == 1) {
                if (FrSplitInput.devices[i] == 0) { if (confirm) acceptName(i); }
                else {
                    if (in == MENU_INPUT_CODE_LEFT) slot.cursor = (slot.cursor + 29) % 30;
                    if (in == MENU_INPUT_CODE_RIGHT) slot.cursor = (slot.cursor + 1) % 30;
                    if (in == MENU_INPUT_CODE_UP) slot.cursor = (slot.cursor + 20) % 30;
                    if (in == MENU_INPUT_CODE_DOWN) slot.cursor = (slot.cursor + 10) % 30;
                    if (in == MENU_INPUT_CODE_X_BUTTON) editName(i, 8);
                    if (in == MENU_INPUT_CODE_Y_BUTTON) slot.lower = !slot.lower;
                    if (in == MENU_INPUT_CODE_START_BUTTON || (confirm && slot.cursor == 29)) acceptName(i);
                    else if (confirm) editName(i, slot.cursor < 26 ? (slot.lower ? 'a' : 'A') + slot.cursor :
                        slot.cursor == 26 ? ' ' : slot.cursor == 27 ? '0' : 8);
                }
            } else if (slot.stage == 2) {
                if (in == MENU_INPUT_CODE_LEFT || in == MENU_INPUT_CODE_RIGHT) {
                    const int step = in == MENU_INPUT_CODE_LEFT ? -1 : 1;
                    if (slot.skinMode) {
                        const int count = std::max(1, FrCarSkinCount(p.iCarNum));
                        slot.skin = (slot.skin + count + step) % count;
                    } else { p.iCarNum = nextAllowedCar(p.iCarNum, step); slot.skin = 0; }
                }
                const int skins = std::max(1, FrCarSkinCount(p.iCarNum));
                if (in == MENU_INPUT_CODE_UP) slot.skin = (slot.skin + skins - 1) % skins;
                if (in == MENU_INPUT_CODE_DOWN) slot.skin = (slot.skin + 1) % skins;
                if (in == MENU_INPUT_CODE_X_BUTTON) slot.skinMode = false;
                if (confirm && FrSplitCarAllowed(p.iCarNum)) { if (slot.skinMode) slot.stage = 3; else slot.skinMode = true; }
                if (in == MENU_INPUT_CODE_Y_BUTTON) slot.stage = 1;
            } else {
                if (in == MENU_INPUT_CODE_X_BUTTON) { slot.stage = 2; slot.skinMode = false; }
                if (in == MENU_INPUT_CODE_Y_BUTTON) slot.stage = 1;
            }
            if (slot.stage != previous.stage || slot.cursor != previous.cursor ||
                slot.lower != previous.lower || slot.skinMode != previous.skinMode ||
                slot.skin != previous.skin || p.iCarNum != previousCar) {
                const auto sound = (previous.stage == 1 && slot.stage == 1) ||
                    in == MENU_INPUT_CODE_LEFT || in == MENU_INPUT_CODE_RIGHT
                    ? EFFECT_MenuLeftRight
                    : in == MENU_INPUT_CODE_UP || in == MENU_INPUT_CODE_DOWN ? EFFECT_MenuUpDown
                    : slot.stage < previous.stage || (previous.skinMode && !slot.skinMode)
                        ? EFFECT_MenuPrev : EFFECT_MenuNext;
                g_SoundEngine.Play2DSound(sound, FALSE, NULL, 44100);
            }
        }
        bool ready = FrSplitInput.count >= 2;
        for (int i = 0; i < FrSplitInput.count; ++i) ready &= slots[i].stage == 3 && FrSplitInput.connected[i];
        readyTime = ready ? readyTime + float(TimeStep) : 0;
        if (readyTime >= 1.f) {
            launch(); return S_FALSE;
        }
    } else if (m_State == 20) {
        if (g_SelectTrackStateEngine.GetStatus() == STATEENGINE_TERMINATED) {
            g_pMenuHeader->SetNextMenu(&modes);
        } else g_pMenuHeader->SetNextMenu(&options);
        m_State = 30;
    }
    g_pMenuHeader->HandleMenus();
    return S_FALSE;
}
void initMenus() {
    multiplayer = {(intptr_t)L"Multiplayer", MENU_DEFAULT | MENU_CENTRE_X, createMultiplayer, handleMultiplayer, nullptr, 0, 170};
    difficulty = {(intptr_t)L"Difficulty", MENU_DEFAULT | MENU_CENTRE_X, createDifficulty, handleDifficulty, nullptr, 0, 150};
    lobby = {(intptr_t)L"Split Screen", MENU_NOBOX | MENU_ENTER_BOTTOM | MENU_EXIT_BOTTOM, createLobby, handleLobby, drawLobby, 320, 90};
    modes = {(intptr_t)L"Game mode", MENU_DEFAULT | MENU_CENTRE_X, createModes, handleModes, nullptr, 0, 150};
    options = {(intptr_t)L"Race settings", MENU_DEFAULT | MENU_CENTRE_X, createOptions, handleOptions, nullptr, 0, 110};
    cups = {(intptr_t)L"Championship", MENU_DEFAULT | MENU_CENTRE_X, createCups, handleCups, nullptr, 0, 130};
    leave = {(intptr_t)L"Are you sure?", MENU_DEFAULT | MENU_CENTRE_X, createLeave, handleLeave, nullptr, 0, 170};
    pauseMenu = {(intptr_t)pauseTitle, MENU_DEFAULT | MENU_CENTRE_X, createPause, handlePause, nullptr, 0, 170};
    results = {(intptr_t)L"Results", MENU_DEFAULT | MENU_CENTRE_X, createResults, handleResults, nullptr, 0, 120};
}
} // namespace

// Shared stunt HUD and star hooks also serve the host-authoritative online mode.
long FrSplitStuntActive() { return FrReplayStunt() || fr_online::stuntActive() || (FrSplitInput.racing && mode == GAMETYPE_TRAINING); }
long FrSplitStuntResultsVisible() { return FrSplitInput.racing && mode == GAMETYPE_TRAINING && finished; }
long FrSplitRaceResultsVisible() {
    return FrReplayResultsOffset() > -600.f && FrSplitInput.racing && finished && (mode == GAMETYPE_SINGLE || mode == GAMETYPE_TRAINING ||
                                              mode == GAMETYPE_NETWORK_BATTLETAG);
}
long FrSplitStuntHasStar(const FrPlayer* p, long id) {
    if (fr_online::stuntActive()) return fr_online::stuntHasStar(p, id);
    if (!FrSplitStuntActive() || !p || p->type != PLAYER_LOCAL) return FALSE;
    const int i = FrSplitPlayerIndex(p);
    return id >= 0 && id < long(stuntStars[i].size()) && stuntStars[i][id];
}
long FrSplitStuntScore(const FrPlayer* p) { return fr_online::stuntActive() ? fr_online::stuntScore(p) : stuntScores[FrSplitPlayerIndex(p)]; }
long FrSplitStuntSeconds() { return fr_online::stuntActive() ? fr_online::stuntSeconds() : (std::max)(0L, long(ceilf(seconds - stuntElapsed))); }
long FrSplitStuntMilliseconds() { return fr_online::stuntActive() ? fr_online::stuntMilliseconds() : (std::max)(0L, long((seconds - stuntElapsed) * 1000.f)); }
float FrSplitStuntStarAge(const FrPlayer* player, long id, float velocity[3]) {
    if (FrReplayStunt()) return FrReplayStarAge(player->Slot, id, velocity);
    if (!FrSplitStuntHasStar(player, id)) return -1.f;
    if (fr_online::stuntActive()) return 1.f;
    const auto& effect = stuntStarEffects[FrSplitPlayerIndex(player)][id];
    for (int axis = 0; axis < 3; ++axis) velocity[axis] = effect.velocity.v[axis];
    return float(TotalRaceTime - effect.collectedAt) / 1000.f;
}
long FrSplitStuntRank(const FrPlayer* p) {
    if (fr_online::stuntActive()) return fr_online::stuntRank(p);
    long rank = 1;
    for (int i = 0; i < FrSplitInput.count; ++i) {
        const auto* other = locals[i];
        if (stuntScores[i] > FrSplitStuntScore(p) ||
            (stuntScores[i] == FrSplitStuntScore(p) && p->RaceFinishTime && other->RaceFinishTime &&
             other->RaceFinishTime < p->RaceFinishTime)) ++rank;
    }
    return rank;
}
void FrSplitCollectStar(FrPlayer* p, long id) {
    if (fr_online::stuntActive()) { fr_online::collectStuntStar(p, id); return; }
    if (!FrSplitStuntActive() || p->type != PLAYER_LOCAL || p->RaceFinishTime || CountdownTime ||
        GameSettings.Paws || stuntElapsed >= seconds) return;
    const int i = FrSplitPlayerIndex(p);
    if (id < 0 || id >= long(stuntStars[i].size()) || stuntStars[i][id]) return;
    stuntStars[i][id] = 1; ++stuntScores[i];
    auto& effect = stuntStarEffects[i][id];
    effect.collectedAt = TotalRaceTime;
    SetVector(&effect.velocity, p->car.Body->Centre.Vel.v[X] / 2.f, -64.f,
              p->car.Body->Centre.Vel.v[Z] / 2.f);
    g_SoundEngine.Play3DSound(EFFECT_Pickup, FALSE, p->car.Body->Centre.Pos.v[0],
        p->car.Body->Centre.Pos.v[1], p->car.Body->Centre.Pos.v[2]);
    if (stuntScores[i] == TotalStarNum) SetPlayerFinished(p, (std::max)(1UL, TotalRaceTime));
}
void FrSplitGhostFinished(FrPlayer* p) {
    if (!FrSplitInput.racing || !p->RaceFinishTime) return;
    p->car.RenderFlag = CAR_RENDER_GHOST;
    p->ownedObject->body.CollSkin.AllowObjColls = FALSE;
}

long FrSplitNameKeyboardActive() {
    if (!FrSplitInput.active || FrSplitInput.racing || !g_pMenuHeader ||
        g_pMenuHeader->activeMenu != &lobby || g_pMenuHeader->pendingMenu != &lobby) return FALSE;
    for (int i = 0; i < FrSplitInput.count; ++i)
        if (FrSplitInput.devices[i] == 0 && slots[i].stage == 1) return TRUE;
    return FALSE;
}
void FrSplitNameChar(unsigned ch) {
    if (!FrSplitNameKeyboardActive()) return;
    for (int i = 0; i < FrSplitInput.count; ++i)
        if (FrSplitInput.devices[i] == 0 && slots[i].stage == 1) editName(i, ch);
}
long FrSplitChampionshipTableVisible() { return FrSplitChampionshipTableVisibleInternal(); }
long FrSplitResultsCanContinue() { return FrSplitInput.racing && finished && resultsElapsed >= 3.f; }
long FrSplitLobbyVisible() {
    return FrSplitInput.active && g_pMenuHeader && g_pMenuHeader->activeMenu == &lobby;
}
void FrOpenMultiplayerMenu() { initMenus(); g_pActiveStateEngine->Call(&engine); }
int FrSplitPlayerIndex(const FrPlayer* player) {
    if (FrSplitInput.racing) for (int i = 0; i < FrSplitInput.count; ++i) if (locals[i] == player) return i;
    return 0;
}
long FrSplitCarAllowed(int car) {
    return FrCarInstalled(car) &&
        (!FrSplitInput.active || FrSplitInput.carRating < 0 || CarInfo[car].Rating == FrSplitInput.carRating) &&
        (!FrSplitInput.active || FrCarMatchesRaceKind(car));
}
void FrSplitPrepareRace() {
    bots = std::clamp(bots, 0, MAX_RACE_CARS - FrSplitInput.count);
    if (mode == GAMETYPE_NETWORK_BATTLETAG) FrSplitInput.carCollisions = true;
    GameSettings.GameType = mode == GAMETYPE_NETWORK_BATTLETAG || mode == GAMETYPE_TRAINING ? mode : GAMETYPE_SINGLE;
    if (mode == GAMETYPE_CHAMPIONSHIP) {
        auto& level = CupData[cup].Level[cupRound];
        gTitleScreenVars.iLevelNum = level.Num;
        gTitleScreenVars.numberOfLaps = level.Laps;
    }
    InitStartData(); StartData.GameType = GameSettings.GameType;
    GameSettings.Level = gTitleScreenVars.iLevelNum;
    GameSettings.Mirrored = StartData.Mirrored = mode == GAMETYPE_CHAMPIONSHIP ? CupData[cup].Level[cupRound].Mir : FALSE;
    GameSettings.Reversed = StartData.Reversed = mode == GAMETYPE_CHAMPIONSHIP ? CupData[cup].Level[cupRound].Rev : FALSE;
    GameSettings.NumberOfLaps = StartData.Laps = mode == GAMETYPE_NETWORK_BATTLETAG ? 0 : gTitleScreenVars.numberOfLaps;
    GameSettings.AllowPickups = StartData.AllowPickups = mode != GAMETYPE_TRAINING && gTitleScreenVars.pickUps;
    if (mode == GAMETYPE_TRAINING) GameSettings.NumberOfLaps = StartData.Laps = -1;
    strcpy(StartData.LevelDir, GetLevelInfo(GameSettings.Level)->szDir);
    for (int i = 0; i < FrSplitInput.count; ++i) {
        auto& p = gTitleScreenVars.PlayerData[i];
        AddPlayerToStartData(PLAYER_LOCAL, i, p.iCarNum, 0, 0, CTRL_TYPE_LOCAL, 0, p.nameEnter);
        StartData.PlayerData[i].SkinNum = slots[i].skin;
    }
    std::vector<long> usedCars;
    for (int i = 0; i < FrSplitInput.count; ++i) usedCars.push_back(gTitleScreenVars.PlayerData[i].iCarNum);
    for (int i = 0; i < bots; ++i) {
        long car;
        if (mode == GAMETYPE_CHAMPIONSHIP && cup == CUSTOM_CUP) car = FrCustomPickBot(cupRound, i);
        else {
            car = mode == GAMETYPE_CHAMPIONSHIP && cupRound ? cupCars[i] :
                FrPickRaceBot(FrSplitInput.carRating, gTitleScreenVars.PlayerData[0].iCarNum,
                              usedCars.data(), long(usedCars.size()));
            if (!FrSplitCarAllowed(car)) break;
        }
        usedCars.push_back(car);
        cupCars[i] = car;
        AddPlayerToStartData(PLAYER_CPU, StartData.PlayerNum, car, 0, 0, CTRL_TYPE_CPU_AI, 0, CarInfo[car].Name);
    }
    RandomizeStartingGrid();
}
void FrSplitRaceLoaded() {
    if (!FrSplitInput.racing) return;
    finished = false;
    resultsElapsed = 0;
    resultsContinue[0] = 0;
    stuntElapsed = 0;
    for (int i = 0; i < 4; ++i) {
        stuntStars[i].assign(TotalStarNum, 0); stuntStarEffects[i].assign(TotalStarNum, {});
        stuntScores[i] = 0;
    }
    std::fill(std::begin(cameraPressed), std::end(cameraPressed), false);
    const bool startSweep = CAM_MainCamera->Type == CAM_SWEEP;
    for (int i = 0; i < FrSplitInput.count; ++i) {
        locals[i] = &Players[i];
        cameras[i] = i == 0 ? CAM_MainCamera : AddCamera(0, 0, 0, 0, CAMERA_FLAG_SECONDARY);
        if (!cameras[i]) throw std::runtime_error("No camera slot available for split-screen player");
        FrSplitAudioCameras[i] = cameras[i];
        if (startSweep)
            SetCameraSweep(cameras[i], locals[i]->ownedObject, StartData.PlayerData[i].GridNum, i);
        else
            FrStartDrivingCamera(cameras[i], locals[i]->ownedObject, i);
    }
    for (auto* p = PLR_PlayerHead; p; p = p->next) p->BombTagTimer = seconds * 1000;
    FrPrepareBattleBots();
}
CAMERA* FrSplitCamera(int i) {
    // Launch marks the session as racing before the menu backdrop fades out.
    // Its effects still belong to the backdrop camera, not the next race.
    return FrBackdropRacing ? CAM_MainCamera : cameras[i];
}
FrPlayer* FrSplitPlayer(int i) { return locals[i]; }
void FrSplitUpdateCameras() {
    if (!FrSplitInput.racing || GameSettings.Paws) return;
    auto* savedPlayer = PLR_LocalPlayer;
    auto* savedCamera = CAM_MainCamera;
    for (int i = 1; i < FrSplitInput.count; ++i) {
        PLR_LocalPlayer = locals[i]; CAM_MainCamera = cameras[i]; UpdateCamera(cameras[i]);
    }
    PLR_LocalPlayer = savedPlayer; CAM_MainCamera = savedCamera;
}
void FrSplitUpdate() {
    if (!FrSplitInput.racing || GameSettings.Paws || finished) return;
    if (mode == GAMETYPE_TRAINING && !CountdownTime) {
        stuntElapsed += float(TimeStep);
        if (stuntElapsed >= seconds)
            for (int i = 0; i < FrSplitInput.count; ++i)
                if (!locals[i]->RaceFinishTime) SetPlayerFinished(locals[i], (std::max)(1UL, TotalRaceTime));
    }
    bool done = mode != GAMETYPE_NETWORK_BATTLETAG;
    if (mode == GAMETYPE_NETWORK_BATTLETAG) {
        done = true;
        for (auto* p = PLR_PlayerHead; p; p = p->next)
            if ((p->type == PLAYER_LOCAL || p->type == PLAYER_REMOTE || p->type == PLAYER_CPU) &&
                !p->RaceFinishTime) done = false;
    } else for (int i = 0; i < FrSplitInput.count; ++i) done &= locals[i]->RaceFinishTime != 0;
    if (done) {
        finished = true;
        if (mode != GAMETYPE_NETWORK_BATTLETAG && mode != GAMETYPE_TRAINING) ForceAllCarFinish();
        if (mode == GAMETYPE_TRAINING) for (int i = 0; i < FrSplitInput.count; ++i)
            locals[i]->RaceFinishPos = FrSplitStuntRank(locals[i]) - 1;
        const long awards[] = {10, 6, 4, 3, 2, 1};
        if (mode == GAMETYPE_CHAMPIONSHIP) {
            CupTable.CupType = cup; CupTable.RaceNum = cupRound;
            CupTable.QualifyFlag = CUP_QUALIFY_YES;
            for (int i = 0; i < StartData.PlayerNum; ++i) {
                auto& entry = CupTable.Player[i];
                entry.PlayerSlot = i; entry.CarType = Players[i].car.CarType;
                entry.Points = points[i];
                entry.FinishPos[cupRound] = Players[i].RaceFinishPos;
                entry.FinishTime[cupRound] = Players[i].RaceFinishTime;
                entry.NewPoints = Players[i].RaceFinishPos < 6 ? awards[Players[i].RaceFinishPos] : 0;
                CupTable.PlayerOrder[i] = entry;
            }
        }
        for (auto* p = PLR_PlayerHead; p; p = p->next)
            if (p->RaceFinishTime && p->RaceFinishPos < 6) points[p->Slot] += awards[p->RaceFinishPos];
        const bool last = mode != GAMETYPE_CHAMPIONSHIP || cupRound + 1 >= CupData[cup].NRaces;
        if (last) for (int i = 0; i < FrSplitInput.count; ++i) {
            bool winner = locals[i]->RaceFinishTime && locals[i]->RaceFinishPos == 0;
            if (mode == GAMETYPE_CHAMPIONSHIP) {
                winner = true;
                for (int j = 0; j < StartData.PlayerNum; ++j) if (points[j] > points[i]) winner = false;
            }
            if (winner) ++slots[i].wins;
        }
        // Results remain interactive while the usual finished-car simulation continues.
        GameSettings.Paws = FALSE; selectPlayer(0);
        engine.MakeActive(nullptr);
        if (mode == GAMETYPE_CHAMPIONSHIP) {
            FrResetHudSlide(); ChampionshipEndMode = CHAMPIONSHIP_END_QUALIFIED;
            g_pMenuHeader->ClearMenuHeader(); engine.NextState(80);
        } else if (mode == GAMETYPE_TRAINING || mode == GAMETYPE_SINGLE || mode == GAMETYPE_NETWORK_BATTLETAG) {
            g_pMenuHeader->ClearMenuHeader(); engine.NextState(81);
        } else { engine.NextState(70); g_pMenuHeader->SetNextMenu(&results); }
        return;
    }
    for (int i = 0; i < FrSplitInput.count; ++i) {
        const bool cameraDown = g_Controllers[i].bAnalogButtons[FV_GAMEPAD_BLACK] != 0;
        if (cameraDown && !cameraPressed[i] && !locals[i]->RaceFinishTime) {
            auto* camera = cameras[i];
            if (camera->Type == CAM_FOLLOW && camera->SubType < CAM_FOLLOW_CLOSE)
                SetCameraFollow(camera, locals[i]->ownedObject, camera->SubType + 1);
            else if (camera->Type == CAM_FOLLOW)
                SetCameraAttached(camera, locals[i]->ownedObject, CAM_ATTACHED_INCAR);
            else SetCameraFollow(camera, locals[i]->ownedObject, CAM_FOLLOW_BEHIND);
            FrRememberDrivingCamera(camera, i);
        }
        cameraPressed[i] = cameraDown;
        const auto in = g_Controllers[i].dwMenuInput;
        if (!FrSplitInput.connected[i] || in == MENU_INPUT_CODE_START_BUTTON || in == MENU_INPUT_CODE_B_BUTTON) {
            swprintf(pauseTitle, L"%S paused the game", locals[i]->PlayerName);
            int owner = i;
            if (!FrSplitInput.connected[i]) for (int j = 0; j < FrSplitInput.count; ++j)
                if (FrSplitInput.connected[j]) { owner = j; break; }
            GameSettings.Paws = TRUE; selectPlayer(owner);
            g_SoundEngine.PauseAll();
            g_MusicManager.Pause();
            engine.MakeActive(nullptr); engine.NextState(70); g_pMenuHeader->SetNextMenu(&pauseMenu);
            g_Controllers[i].dwMenuInput = MENU_INPUT_CODE_NONE;
            return;
        }
    }
}
void FrSplitReturnFrontend() {
    if (!FrSplitInput.active) return;
    FrSplitInput.racing = false;
    if (g_bShowWinLoseSequence) { g_pActiveStateEngine = nullptr; return; }
    for (int i = 0; i < FrSplitInput.count; ++i) slots[i].stage = 2;
    g_bShowWinLoseSequence = FALSE;
    FrSplitInput.joining = false;
    engine.MakeActive(nullptr); engine.NextState(30); g_pMenuHeader->SetNextMenu(&modes);
}

// Scripted integration fixtures use the production session, physics and render paths.
void FrSplitTestAction(const char* action) {
    static char sessionNames[4][MAX_PLAYER_NAME]{};
    static long sessionCars[4]{};
    int n = 0, testMode = 0, requestedBots = 2;
    char testTrack[128]{};
    if (!strcmp(action, "SPLIT_CHECK_LAYOUT_SWITCH")) {
        auto* h = g_pMenuHeader;
        const auto x = h->m_XPos, y = h->m_YPos;
        const auto index = h->activeMenu->CurrentItemIndex;
        for (int i = 0; i < 2; ++i) {
            if (!FrHandleRouteGuideSettings(h, MENU_INPUT_RIGHT) ||
                h->m_State != MENU_STATE_PROCESSING || h->pendingMenu != h->activeMenu ||
                h->m_XPos != x || h->m_YPos != y || h->activeMenu->CurrentItemIndex != index)
                throw std::runtime_error("Split layout toggle restarted or moved its menu");
        }
    } else if (!strcmp(action, "SPLIT_CHECK_AUDIO_RESUMED")) {
        if (GameSettings.Paws || (RegistrySettings.MusicOn && g_MusicManager.GetStatus() != MM_PLAYING))
            throw std::runtime_error("Split resume did not restore music");
    } else if (sscanf(action, "SPLIT_CHECK_HUD_PREVIEW:%d", &n) == 1) {
        if (!GameSettings.Paws || !FrHudSettingsPreviewActive() || FrSplitHudLayout != n)
            throw std::runtime_error("Split pause HUD layout preview is not active");
    } else if (sscanf(action, "SPLIT_HUD169:%d", &n) == 1) {
        FrSplitVertical = 0;
        FrSplitHudLayout = std::clamp(n, 0, 2);
    } else if (sscanf(action, "SPLIT_SETUP:%d:%d:%d:%127s", &n, &testMode, &requestedBots, testTrack) >= 2) {
        initMenus(); engine.MakeActive(nullptr); startSession();
        FrSplitInput.joining = true;
        for (int i = 0; i < std::clamp(n, 2, 4); ++i) {
            FrSplitJoin(i); FrSplitInput.connected[i] = true;
            slots[i].stage = 3;
            gTitleScreenVars.PlayerData[i].iCarNum = i;
            strcpy(sessionNames[i], gTitleScreenVars.PlayerData[i].nameEnter);
            sessionCars[i] = i;
        }
        mode = (testMode == 1 || testMode == 4) ? GAMETYPE_CHAMPIONSHIP : testMode == 2 ? GAMETYPE_NETWORK_BATTLETAG : testMode == 3 ? GAMETYPE_TRAINING : GAMETYPE_SINGLE;
        cup = 1; cupRound = 0; bots = requestedBots; seconds = 30;
        if (testMode == 4) { FrCustomTest(); cup = CUSTOM_CUP; }
        gTitleScreenVars.iLevelNum = testMode == 2 ? LEVEL_NEIGHBOURHOOD_BATTLE : testMode == 3 ? LEVEL_STUNT_ARENA : 0;
        if (testTrack[0]) {
            const int level = GetLevelNum(testTrack);
            if (level < 0) throw std::runtime_error("Split test track missing");
            gTitleScreenVars.iLevelNum = level;
        }
        std::fill(std::begin(points), std::end(points), 0);
        launch();
    } else if (!strcmp(action, "SPLIT_FIELD_CARS")) {
        if (!FrSplitInput.racing || FrSplitInput.count != 2) throw std::runtime_error("Field fixture needs two players");
        seconds = 300;
        for (int i = 0; i < 2; ++i) {
            FrVector3 pos{{12000, 0, 27500 + i * 200.f}}, target{{0, 0, pos.v[Z]}};
            FrMatrix3 matrix;
            BuildLookMatrixForward(&pos, &target, &matrix);
            SetCarPos(&locals[i]->car, &pos, &matrix);
            SetVecZero(&locals[i]->car.Body->Centre.Vel);
            SetVecZero(&locals[i]->car.Body->AngVel);
            UpdateObjectGrid(locals[i]->ownedObject);
        }
    } else if (sscanf(action, "SPLIT_JOIN:%d", &n) == 1) {
        FrSplitJoin(n);
        for (int i = 0; i < FrSplitInput.count; ++i) FrSplitInput.connected[i] = true;
    } else if (!strcmp(action, "SPLIT_CHECK_COLLISION_OFF")) {
        if (!FrSplitInput.racing || FrSplitInput.carCollisions || FrSplitInput.count < 2)
            throw std::runtime_error("Collision menu option did not reach the race");
        auto pos = locals[0]->car.Body->Centre.Pos;
        auto matrix = locals[0]->car.Body->Centre.WMatrix;
        pos.v[X] += 20;
        SetCarPos(&locals[1]->car, &pos, &matrix);
        auto& moved = locals[1]->car;
        for (int i = 0; i < moved.NBodySpheres; ++i) {
            VecMulMat(&moved.BodySphere[i].Pos, &matrix, &moved.CollSphere[i].Pos);
            VecPlusEqVec(&moved.CollSphere[i].Pos, &pos);
            AddPosRadToBBox(&moved.BBox, &moved.CollSphere[i].Pos, moved.CollSphere[i].Radius);
        }
        locals[0]->car.Body->Stacked = locals[1]->car.Body->Stacked = FALSE;
        UpdateObjectGrid(locals[1]->ownedObject);
        COL_DoObjectCollisions();
        if (CarCollMatrix[locals[0]->Slot][locals[1]->Slot].Status & CARS_COLLIDED)
            throw std::runtime_error("Ghost cars still collide");
        for (int i = 0; i < FrSplitInput.count; ++i)
            if (!locals[i]->car.Body->CollSkin.AllowWorldColls || !locals[i]->car.Body->CollSkin.AllowObjColls)
                throw std::runtime_error("Ghost option disabled track or prop collision");
        FrSplitInput.carCollisions = true;
        COL_DoObjectCollisions();
        if (!(CarCollMatrix[locals[0]->Slot][locals[1]->Slot].Status & CARS_COLLIDED))
            throw std::runtime_error("Collision On did not restore car contact");
        FrSplitInput.carCollisions = false;
        puts("PASS split collision: overlapping cars pass through with Off and collide with On");
    } else if (sscanf(action, "SPLIT_PRESS:%d", &n) == 1 && n >= 0 && n < FrSplitInput.count) {
        g_Controllers[n].dwMenuInput = MENU_INPUT_CODE_A_BUTTON;
    } else if (sscanf(action, "SPLIT_PAUSE:%d", &n) == 1 && n >= 0 && n < FrSplitInput.count) {
        g_Controllers[n].dwMenuInput = MENU_INPUT_CODE_START_BUTTON;
    } else if (!strcmp(action, "SPLIT_STUNT_OPTIONS")) {
        if (mode != GAMETYPE_TRAINING || g_pMenuHeader->activeMenu != &options || optionCount() != 5)
            throw std::runtime_error("Stunt settings menu is incorrect");
        options.CurrentItemIndex = 0;
        seconds = 30;
        handleOptions(g_pMenuHeader, MENU_INPUT_LEFT);
        if (seconds != 30) throw std::runtime_error("Stunt time minimum is incorrect");
        for (int t = 60; t <= 300; t += 30) {
            handleOptions(g_pMenuHeader, MENU_INPUT_RIGHT);
            if (seconds != t) throw std::runtime_error("Stunt time step is incorrect");
        }
        handleOptions(g_pMenuHeader, MENU_INPUT_RIGHT);
        if (seconds != 300) throw std::runtime_error("Stunt time maximum is incorrect");
        seconds = 120;
    } else if (!strcmp(action, "SPLIT_STUNT_TRACKS")) {
        int arenas = 0;
        for (long i = 0; i < GameSettings.LevelNum; ++i) if (IsLevelSelectable(i)) {
            if (GetLevelInfo(i)->TrackType != TRACK_TYPE_TRAINING)
                throw std::runtime_error("Stunt selector contains a racing track");
            ++arenas;
        }
        if (!arenas) throw std::runtime_error("Stunt selector is empty");
    } else if (!strcmp(action, "SPLIT_STUNT_PLAY")) {
        if (!FrSplitStuntActive() || TotalStarNum < 2 || bots || GameSettings.Paws)
            throw std::runtime_error("Stunt arena session was not initialized");
        const auto savedStars = StarList;
        float effectVelocity[3]{};
        if (FrSplitStuntStarAge(locals[0], 0, effectVelocity) != -1.f)
            throw std::runtime_error("Uncollected star already fading");
        for (auto* obj = OBJ_ObjectHead; obj; obj = obj->next) if (obj->Type == OBJECT_TYPE_STAR) {
            const auto box = obj->body.CollSkin.BBox;
            const auto otherBox = locals[0]->car.BBox;
            locals[0]->car.BBox.XMin += 100000; locals[0]->car.BBox.XMax += 100000;
            obj->body.CollSkin.BBox = locals[1]->car.BBox;
            AI_StarHandler(obj);
            obj->body.CollSkin.BBox = box; locals[0]->car.BBox = otherBox;
        }
        if (!locals[1]->RaceFinishTime || locals[0]->RaceFinishTime || finished)
            throw std::runtime_error("Collecting every star must finish only that player");
        const auto effectTime = TotalRaceTime;
        if (FrSplitStuntStarAge(locals[1], 0, effectVelocity) != 0.f ||
            effectVelocity[1] != -64.f || FrSplitStuntStarAge(locals[0], 0, effectVelocity) != -1.f)
            throw std::runtime_error("Star fade is not independent for each viewport");
        TotalRaceTime += 500;
        if (FrSplitStuntStarAge(locals[1], 0, effectVelocity) != .5f)
            throw std::runtime_error("Star fade lost its one-second animation");
        TotalRaceTime += 500;
        if (FrSplitStuntStarAge(locals[1], 0, effectVelocity) != 1.f)
            throw std::runtime_error("Star fade did not finish after one second");
        TotalRaceTime = effectTime;
        FrSplitCollectStar(locals[0], 0); FrSplitCollectStar(locals[0], 0);
        if (stuntScores[0] != 1 || stuntScores[1] != TotalStarNum ||
            memcmp(&savedStars, &StarList, sizeof(StarList)))
            throw std::runtime_error("Star collection is not independent or modified saved progress");
        if (locals[1]->car.Body->CollSkin.AllowObjColls || locals[1]->car.RenderFlag != CAR_RENDER_GHOST)
            throw std::runtime_error("Completed stunt player is not a ghost");
    } else if (!strcmp(action, "SPLIT_STUNT_TIMEOUT")) {
        stuntElapsed = seconds;
    } else if (!strcmp(action, "SPLIT_STUNT_RESULTS")) {
        if (!FrSplitStuntResultsVisible() || g_pMenuHeader->activeMenu ||
            locals[1]->RaceFinishPos != 0 || locals[0]->RaceFinishPos != 1 || slots[1].wins != 1)
            throw std::runtime_error("Stunt ranking does not match collected stars");
    } else if (!strcmp(action, "SPLIT_CHECK_GHOSTS")) {
        if (finished && GameSettings.Paws) throw std::runtime_error("Split results froze the race");
        for (auto* p = PLR_PlayerHead; p; p = p->next)
            if (p->RaceFinishTime && (p->car.RenderFlag != CAR_RENDER_GHOST || p->car.Body->CollSkin.AllowObjColls))
                throw std::runtime_error("Finished racer or bot can still collide");
    } else if (!strcmp(action, "SPLIT_CHECK_RESULTS_DELAY")) {
        if (!finished) throw std::runtime_error("Results delay requires a finished race");
        const auto savedElapsed = resultsElapsed;
        const auto savedStep = RealTimeStep;
        const auto savedInput = g_Controllers[0].dwMenuInput;
        const auto savedQuit = GameLoopQuit;
        resultsElapsed = 0;
        RealTimeStep = 0;
        g_Controllers[0].dwMenuInput = MENU_INPUT_CODE_A_BUTTON;
        if (mode == GAMETYPE_CHAMPIONSHIP || FrSplitRaceResultsVisible()) engine.Process();
        else handleResults(g_pMenuHeader, MENU_INPUT_SELECT);
        if (GameLoopQuit != savedQuit || FrChampionshipTableLeaving() || FrSplitResultsCanContinue())
            throw std::runtime_error("Early confirm skipped split results");
        resultsElapsed = 2.99f;
        if (FrSplitResultsCanContinue()) throw std::runtime_error("Results unlocked before three seconds");
        resultsElapsed = 3.f;
        if (!FrSplitResultsCanContinue()) throw std::runtime_error("Results did not unlock after three seconds");
        resultsElapsed = savedElapsed;
        RealTimeStep = savedStep;
        g_Controllers[0].dwMenuInput = savedInput;
    } else if (!strcmp(action, "SPLIT_EDIT_TOGETHER")) {
        if (FrSplitInput.count != 4) throw std::runtime_error("Four editors required");
        for (int i = 0; i < 4; ++i)
            if (slots[i].stage != 1) throw std::runtime_error("Name editors are not independent");
        FrSplitNameChar(1); FrSplitNameChar('K');
        if (strcmp(gTitleScreenVars.PlayerData[0].nameEnter, "K") ||
            strcmp(gTitleScreenVars.PlayerData[1].nameEnter, "Player2"))
            throw std::runtime_error("Keyboard name input leaked between players");
        for (int i = 0; i < 4; ++i) g_Controllers[i].dwMenuInput = MENU_INPUT_CODE_START_BUTTON;
    } else if (!strcmp(action, "SPLIT_CARS_TOGETHER")) {
        for (int i = 0; i < 4; ++i) {
            if (slots[i].stage != 2) throw std::runtime_error("Car selectors are not simultaneous");
            g_Controllers[i].dwMenuInput = i % 2 ? MENU_INPUT_CODE_RIGHT : MENU_INPUT_CODE_LEFT;
        }
    } else if (!strcmp(action, "SPLIT_PREVIEWS")) {
        for (int i = 0; i < FrSplitInput.count; ++i)
            FrCheckLocalCarPreview(i, gTitleScreenVars.PlayerData[i].iCarNum, slots[i].skin);
    } else if (!strcmp(action, "SPLIT_READY_ALL")) {
        for (int i = 0; i < FrSplitInput.count; ++i) g_Controllers[i].dwMenuInput = MENU_INPUT_CODE_A_BUTTON;
    } else if (!strcmp(action, "SPLIT_CHECK_EDITORS")) {
        if (gTitleScreenVars.PlayerData[0].iCarNum == gTitleScreenVars.PlayerData[1].iCarNum)
            throw std::runtime_error("Car navigation was shared");
        for (int i = 0; i < 4; ++i) g_Controllers[i].dwMenuInput = MENU_INPUT_CODE_A_BUTTON;
    } else if (!strcmp(action, "SPLIT_BATTLE_PLAY")) {
        auto* carrier = locals[FrSplitInput.count - 1];
        auto* star = FrGetActiveBattleStar();
        if (!star || mode != GAMETYPE_NETWORK_BATTLETAG || !bots)
            throw std::runtime_error("Split Battle Tag fixture needs an active star and a bot");
        decltype(carrier->car.BBox) boxes[MAX_NUM_PLAYERS];
        for (auto* p = PLR_PlayerHead; p; p = p->next) {
            boxes[p->Slot] = p->car.BBox;
            if (p != carrier) { p->car.BBox.XMin += 100000; p->car.BBox.XMax += 100000; }
        }
        star->body.CollSkin.BBox = carrier->car.BBox;
        AI_StarHandler(star);
        for (auto* p = PLR_PlayerHead; p; p = p->next) p->car.BBox = boxes[p->Slot];
        if (!FoxObj || FoxObj->player != carrier)
            throw std::runtime_error("Second/third split player could not collect the battle star");
        auto* bot = &Players[StartData.LocalNum];
        const auto botWorld = bot->car.BodyWorldPos, botCentre = bot->car.Body->Centre.Pos;
        bot->car.BodyWorldPos = carrier->car.BodyWorldPos;
        bot->car.BodyWorldPos.v[X] += 1;
        bot->car.Body->Centre.Pos = carrier->car.Body->Centre.Pos;
        bot->car.Body->Centre.Pos.v[X] += 1;
        for (auto* p = PLR_PlayerHead; p; p = p->next) p->car.FoxReturnTimer = 100;
        carrier->car.FoxReturnTimer = bot->car.FoxReturnTimer = 0;
        AI_FoxHandler(FoxObj);
        if (FoxObj->player != bot) throw std::runtime_error("Split bot could not steal the star from a local player");
        carrier->car.FoxReturnTimer = bot->car.FoxReturnTimer = 0;
        AI_FoxHandler(FoxObj);
        if (FoxObj->player != carrier) throw std::runtime_error("Split local player could not steal the star from a bot");
        bot->car.BodyWorldPos = botWorld; bot->car.Body->Centre.Pos = botCentre;
        for (auto* p = PLR_PlayerHead; p; p = p->next) p->car.FoxReturnTimer = 0;
        carrier->car.FoxReturnTimer = 3;
        carrier->BombTagTimer = 1;
        extern unsigned long FrWallTimerDiff;
        const auto wall = FrWallTimerDiff; FrWallTimerDiff = 1;
        AI_FoxHandler(FoxObj); FrWallTimerDiff = wall;
        if (!carrier->RaceFinishTime) throw std::runtime_error("Split star timer did not finish the round");
        puts("PASS split Battle Tag: local star collection, bot steals, local steals, timer victory");
    } else if (!strcmp(action, "SPLIT_BATTLE_LAST_HUMAN")) {
        if (finished || FrSplitInput.count != 2 || !bots ||
            locals[1]->RaceFinishPos != 0 || locals[0]->RaceFinishTime)
            throw std::runtime_error("Battle ended while the last human could still compete with bots");
        locals[0]->BombTagTimer = 0;
        SetPlayerFinished(locals[0], TotalRaceTime);
        for (int i = 0; i < StartData.PlayerNum; ++i)
            if (!Players[i].RaceFinishTime || !FinishTable[i].Time || !FinishTable[i].Player)
                throw std::runtime_error("Battle auto-finish omitted a participant");
        for (int i = 2; i < StartData.PlayerNum; ++i)
            if (FinishTable[i - 1].Player->BombTagTimer > FinishTable[i].Player->BombTagTimer)
                throw std::runtime_error("Battle auto-finish changed the live timer order");
    } else if (!strcmp(action, "SPLIT_BATTLE_COMPLETE")) {
        if (finished || !locals[FrSplitInput.count - 1]->RaceFinishTime)
            throw std::runtime_error("Battle ended before the remaining players finished");
        // Bots are deliberately ordered opposite their slots. Finishing only
        // the humans must complete them in live timer order, without duplicates.
        auto* last = &Players[StartData.LocalNum];
        for (int i = StartData.LocalNum; i < StartData.PlayerNum; ++i)
            Players[i].BombTagTimer = (StartData.PlayerNum - i) * 10000;
        for (int i = 0; i < StartData.LocalNum; ++i)
            if (!Players[i].RaceFinishTime) Players[i].BombTagTimer = 5000;
        for (int i = 0; i < StartData.PlayerNum; ++i)
            if (Players[i].type == PLAYER_LOCAL && !Players[i].RaceFinishTime)
                SetPlayerFinished(&Players[i], TotalRaceTime);
        if (!last->RaceFinishTime || last->RaceFinishPos != StartData.PlayerNum - 1 ||
            last->RaceFinishTime != TotalRaceTime)
            throw std::runtime_error("Last Battle Tag participant did not finish at the current time");
        for (int i = 0; i < StartData.PlayerNum; ++i)
            if (!FinishTable[i].Time || !FinishTable[i].Player)
                throw std::runtime_error("Battle results omitted a player or bot");
        for (int i = 0; i < StartData.PlayerNum; ++i)
            for (int j = 0; j < i; ++j)
                if (FinishTable[i].Player == FinishTable[j].Player)
                    throw std::runtime_error("Battle results duplicated a bot");
    } else if (!strcmp(action, "SPLIT_FINISH") || !strcmp(action, "SPLIT_FINISH_LAST")) {
        if (!FrSplitInput.racing) throw std::runtime_error("Split race not running");
        if (!strcmp(action, "SPLIT_FINISH_LAST"))
            for (int i = FrSplitInput.count; i < StartData.PlayerNum; ++i) SetPlayerFinished(&Players[i], 50000 + i * 100);
        for (int i = FrSplitInput.count - 1; i >= 0; --i)
            if (!locals[i]->RaceFinishTime) SetPlayerFinished(locals[i], 60000 + (FrSplitInput.count - i) * 1000);
    } else if (!strcmp(action, "SPLIT_CHECK_CUP_TABLE")) {
        if (!FrSplitChampionshipTableVisible() || ChampionshipEndMode != CHAMPIONSHIP_END_QUALIFIED ||
            g_pMenuHeader->activeMenu || CupTable.QualifyFlag != CUP_QUALIFY_YES)
            throw std::runtime_error("Split championship table was replaced by a retry/results menu");
        for (int i = 0; i < StartData.PlayerNum; ++i)
            if (CupTable.Player[i].Points + CupTable.Player[i].NewPoints != points[i])
                throw std::runtime_error("Split animated championship points mismatch");
    } else if (!strcmp(action, "SPLIT_CHECK_PODIUM")) {
        if (!g_bShowWinLoseSequence || !FrSplitInput.active || !CupTable.CupCompleted)
            throw std::runtime_error("Split championship podium did not start");
    } else if (!strcmp(action, "SPLIT_CHECK_NO_NAME_CHEATS")) {
        if (!FrSplitInput.active) throw std::runtime_error("Split session required");
        const char* names[] = {"carnival", "tracker", "sadist", "makeitgood", "tvtime", "drinkme", "changeling", "urco"};
        long* flags[] = {&AllCars, &AllTracks, &AllWeapons, &AllowEditors, &AllowAllCameras, &SnailMode, &ChangeCars, &AllowUFO};
        for (int i = 0; i < 8; ++i) {
            const long saved = *flags[i];
            char name[32]; strcpy(name, names[i]);
            if (CheckNameCheats(name) || *flags[i] != saved || strcmp(name, names[i]))
                throw std::runtime_error("Split name activated a cheat or changed the entered name");
        }
        puts("PASS split: all name cheats ignored");
    } else if (!strcmp(action, "SPLIT_CHECK_RATING")) {
        if (!FrSplitInput.racing || FrSplitInput.carRating != CAR_RATING_ROOKIE)
            throw std::runtime_error("Split rating option was not applied");
        for (int i = 0; i < StartData.PlayerNum; ++i)
            if (!FrSplitCarAllowed(StartData.PlayerData[i].CarType))
                throw std::runtime_error("Split player or bot bypassed the car rating");
        for (int i = 0; i < FrSplitInput.count; ++i) {
            int car = gTitleScreenVars.PlayerData[i].iCarNum;
            for (int n = 0; n < NCarTypes; ++n) {
                car = nextAllowedCar(car, n % 2 ? -1 : 1);
                if (!FrSplitCarAllowed(car)) throw std::runtime_error("Split car selection escaped rating");
            }
        }
    } else if (!strcmp(action, "SPLIT_CHECK_CAPACITY")) {
        if (StartData.PlayerNum != MAX_RACE_CARS || bots != MAX_RACE_CARS - FrSplitInput.count)
            throw std::runtime_error("Split race did not clamp oversized bot field");
        int count = 0;
        for (auto* p = PLR_PlayerHead; p; p = p->next) {
            if (p->Slot < 0 || TPAGE_CAR_START + p->Slot >= TPAGE_FONT)
                throw std::runtime_error("Split car texture overlaps UI textures");
            ++count;
        }
        if (count != MAX_RACE_CARS) throw std::runtime_error("Split field size mismatch");
        if (AddPlayerToStartData(PLAYER_CPU, MAX_RACE_CARS, 0, 0, 0, CTRL_TYPE_CPU_AI, 0, "Overflow"))
            throw std::runtime_error("Race start data allowed texture capacity overflow");
        puts("PASS split capacity: oversized bot request clamped, 16 cars, disjoint UI texture slots");
    } else if (!strcmp(action, "SPLIT_CHECK_START")) {
        if (!CountdownTime || CountdownTime >= 3000)
            throw std::runtime_error("Split race countdown is missing");
        for (int i = 0; i < FrSplitInput.count; ++i)
            if (cameras[i]->Type != CAM_SWEEP || cameras[i]->Timer <= 0)
                throw std::runtime_error("Split player's start camera is not sweeping");
    } else if (sscanf(action, "SPLIT_RESET:%d", &n) == 1) {
        if (n < 0 || n >= FrSplitInput.count) throw std::runtime_error("Invalid reset player");
        StartCarReposition(locals[n]);
    } else if (!strcmp(action, "SPLIT_CHECK_LOCAL_FADE")) {
        if (GetFadeEffect() != FADE_UP_DONE)
            throw std::runtime_error("Split reset changed the shared screen fade");
    } else if (!strcmp(action, "SPLIT_CHECK")) {
        if (mode == GAMETYPE_CHAMPIONSHIP && cup == CUSTOM_CUP) FrCustomCheckRace(cupRound);
        if (!FrSplitInput.racing || StartData.LocalNum != FrSplitInput.count)
            throw std::runtime_error("Split local player count mismatch");
        if (mode == GAMETYPE_CHAMPIONSHIP &&
            (StartData.Laps != CupData[cup].Level[cupRound].Laps ||
             StartData.Mirrored != CupData[cup].Level[cupRound].Mir ||
             StartData.Reversed != CupData[cup].Level[cupRound].Rev ||
             StartData.PlayerNum != (bots ? 8 : FrSplitInput.count)))
            throw std::runtime_error("Split championship did not apply cup rules and bot toggle");
        if (mode == GAMETYPE_NETWORK_BATTLETAG && StartData.PlayerNum > StartData.LocalNum) {
            const auto ai = FrGetBattleBotStats();
            if (!ai.nodes || !FrIsBattleBot(&Players[StartData.LocalNum]))
                throw std::runtime_error("Split Battle Tag bots were not initialized");
        }
        auto* extraCamera = AddCamera(0, 0, 0, 0, CAMERA_FLAG_SECONDARY);
        if (!extraCamera) throw std::runtime_error("Split camera allocation exhausted unexpectedly");
        for (int i = 0; i < FrSplitInput.count; ++i) {
            if (cameras[i] == extraCamera || cameras[i]->Flag == CAMERA_FLAG_FREE || cameras[i]->Object != locals[i]->ownedObject)
                throw std::runtime_error("Split player camera was reused or followed the wrong object");
            for (int j = 0; j < i; ++j)
                if (cameras[i] == cameras[j]) throw std::runtime_error("Split players share a camera slot");
        }
        long FrWeaponCameraAllowed();
        if (FrWeaponCameraAllowed()) throw std::runtime_error("Split screen enabled the weapon inset camera");
        SetCameraFollow(extraCamera, locals[0]->ownedObject, CAM_FOLLOW_WATCH);
        DetachObjectFromCamera(extraCamera);
        extraCamera->CalcCamLook(extraCamera); // Detached projectile: the reported crash path.
        RemoveCamera(extraCamera);
        for (int i = 0; i < FrSplitInput.count; ++i) {
            if (!locals[i] || locals[i]->type != PLAYER_LOCAL || !cameras[i] || FrSplitPlayerIndex(locals[i]) != i)
                throw std::runtime_error("Split player/camera/controller assignment mismatch");
            if (i && cameras[i] == cameras[0]) throw std::runtime_error("Split cameras are shared");
        }
        MENU_INPUT_CODE_CONTROLLER savedPads[4];
        std::copy(g_Controllers, g_Controllers + 4, savedPads);
        const auto yaw = FrYawSteeringEnabled;
        FrYawSteeringEnabled = 0;
        for (int i = 0; i < 4; ++i) {
            g_Controllers[i] = {};
            g_Controllers[i].bAnalogButtons[FV_GAMEPAD_RIGHT_TRIGGER] = (i + 1) * 40;
        }
        for (int i = 0; i < FrSplitInput.count; ++i) {
            const auto controls = locals[i]->controls;
            const auto autoRight = locals[i]->car.AutoRightTime;
            void FrReadRaceControl(FrPlayer*);
            FrReadRaceControl(locals[i]);
            if (locals[i]->controls.dy != -(i + 1) * 40 * CTRL_RANGE_MAX / 255)
                throw std::runtime_error("Split physics input is shared between players");
            locals[i]->controls = controls; locals[i]->car.AutoRightTime = autoRight;
        }
        FrYawSteeringEnabled = yaw;
        std::copy(savedPads, savedPads + 4, g_Controllers);
        extern void FrToggleRaceStandings(); extern long FrRaceStandingsVisible();
        FrToggleRaceStandings();
        if (FrRaceStandingsVisible()) throw std::runtime_error("Split standings must stay hidden");
        printf("PASS split: %d local players, independent cameras, standings disabled\n", FrSplitInput.count);
    } else if (!strncmp(action, "SPLIT_COAST_", 12)) {
        static FrVector3 positions[4];
        static unsigned long physicsTime;
        if (!finished || GameSettings.Paws) throw std::runtime_error("Split results are not running");
        if (!strcmp(action, "SPLIT_COAST_BEGIN")) {
            physicsTime = TotalRacePhysicsTime;
            for (int i = 0; i < FrSplitInput.count; ++i)
                positions[i] = locals[i]->ownedObject->body.Centre.Pos;
        } else {
            if (physicsTime == TotalRacePhysicsTime) throw std::runtime_error("Results stopped physics");
            for (int i = 0; i < FrSplitInput.count; ++i)
                if (!memcmp(&positions[i], &locals[i]->ownedObject->body.Centre.Pos, sizeof(FrVector3)))
                    throw std::runtime_error("Finished local car stopped moving");
        }
    } else if (!strncmp(action, "SPLIT_FREEZE_", 13)) {
        static FrVector3 positions[4];
        static CAMERA paused[4];
        static unsigned long raceTime, countdownTime;
        if (!GameSettings.Paws) throw std::runtime_error("Split pause fixture is not paused");
        if (g_MusicManager.GetStatus() != MM_PAUSED)
            throw std::runtime_error("Split pause did not pause music");
        if (!strcmp(action, "SPLIT_FREEZE_BEGIN")) {
            raceTime = TotalRaceTime;
            countdownTime = CountdownTime;
            for (int i = 0; i < FrSplitInput.count; ++i) {
                positions[i] = locals[i]->ownedObject->body.Centre.Pos; paused[i] = *cameras[i];
            }
        } else {
            if (raceTime != TotalRaceTime) throw std::runtime_error("Split race clock advanced while paused");
            if (countdownTime != CountdownTime) throw std::runtime_error("Split countdown advanced while paused");
            for (int i = 0; i < FrSplitInput.count; ++i)
                if (memcmp(&positions[i], &locals[i]->ownedObject->body.Centre.Pos, sizeof(FrVector3)) ||
                    memcmp(&paused[i], cameras[i], sizeof(CAMERA)))
                    throw std::runtime_error("Split pause did not freeze all players and cameras");
            puts("PASS split: all player positions, cameras and race time frozen");
        }
    } else if (!strcmp(action, "SPLIT_CHECK_LOBBY")) {
        if (!FrSplitInput.active || FrSplitInput.racing || g_pMenuHeader->activeMenu != &modes ||
            slots[FrSplitInput.count - 1].wins != 1)
            throw std::runtime_error("Split game mode menu did not retain session wins");
        for (int i = 0; i < FrSplitInput.count; ++i)
            if (strcmp(sessionNames[i], gTitleScreenVars.PlayerData[i].nameEnter) ||
                sessionCars[i] != gTitleScreenVars.PlayerData[i].iCarNum)
                throw std::runtime_error("Split podium changed player names or selected cars");
        printf("PASS split: returned to game mode selection with wins, names and cars retained\n");
    } else if (!strcmp(action, "SPLIT_CHECK_LEFT")) {
        if (FrSplitInput.active || FrSplitInput.count) throw std::runtime_error("Split session still active after exit");
        for (auto& s : slots) if (s.wins) throw std::runtime_error("Split wins survived session exit");
        printf("PASS split: confirmed session exit reset wins\n");
    }
}
