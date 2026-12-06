#include "race/fr_custom_championship.h"
//-----------------------------------------------------------------------------
// File: fr_ui_select_track.cpp
//
// Desc:
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include <filesystem>
#include <stdexcept>
#include <string>
#include <map>
#include <vector>
#include <cmath>
#include "race/fr_race_backdrop.h"
#include "system/fr_system_engine.h"
#include "system/fr_system_asset_scope.h"
#include "render/fr_render_frame.h"
#include "level/fr_level_multiplayer_catalogue.h"
#include "system/fr_system_globals.h"
#include "math/fr_math_geometry.h"
#include "render/fr_render_particles.h"
#include "render/fr_render_models.h"
#include "object/fr_object_antenna.h"
#include "physics/fr_physics_collision.h"
#include "physics/fr_physics_rigid_body.h"
#include "vehicle/fr_vehicle_car.h"
#include "vehicle/fr_vehicle_controls.h"
#include "object/fr_object_registry.h"
#include "render/fr_render_lighting.h"
#include "object/fr_object_factory.h"
#include "race/fr_race_players.h"
#include "nav/fr_nav_dispatch.h"
#include "nav/fr_nav_player_setup.h"
#include "editor/fr_editor_object.h"
#include "render/fr_render_objects.h"
#include "physics/fr_physics_motion.h"
#include "system/fr_system_timing.h"
#include "render/fr_render_visibility.h"
#include "render/fr_render_sparks.h"
#include "physics/fr_physics_force_fields.h"
#include "object/fr_object_weapons.h"
#include "input/fr_input_device.h"
#include "ui/fr_ui_menu_draw.h"
#include "race/fr_race_start_grid.h"
#include "object/fr_object_pickups.h"
#include "sound/fr_sound_effect_engine.h"
#include "system/fr_system_settings.h"
#include "ui/fr_ui_text.h"
#include "race/fr_race_cheats.h"

#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_select_track.h"
#include "ui/fr_ui_race_overview.h"
#include "ui/fr_ui_waiting_room.h"
#include "network/fr_network_session.h"
static const BOOL g_bHasSubscription = FALSE; // Offline build.

static void CreateTrackSelectMenu(FrMenuHeader* menuHeader, MENU* pMenu);
static BOOL HandleTrackSelectMenu(FrMenuHeader* menuHeader, DWORD dwInput);
static void DrawTrackSelectMenu(FrMenuHeader* menuHeader, MENU* pMenu);
static long carouselLevel = -1;
static float carouselOffset = 0;

#define MENU_TRACKSELECT_XPOS 320.0f
#define MENU_TRACKSELECT_YPOS 350.0f

////////////////////////////////////////////////////////////////
//
// Track Select Menu
//
////////////////////////////////////////////////////////////////
extern MENU Menu_TrackSelect = {
    TEXT_SELECTTRACK,
    MENU_DEFAULT | MENU_NOBOX, // Menu type
    CreateTrackSelectMenu,     // Create menu function
    HandleTrackSelectMenu,     // Input handler function
    DrawTrackSelectMenu,       // Menu draw function
    MENU_TRACKSELECT_XPOS,     // X coord
    MENU_TRACKSELECT_YPOS,     // Y Coord
};

// Create
void CreateTrackSelectMenu(FrMenuHeader* menuHeader, MENU* pMenu) {
    // Don't draw a default box
    menuHeader->activeMenu->dwFlags = MENU_NOBOX |
        (FrBackdropRacing ? MENU_ENTER_BOTTOM | MENU_EXIT_BOTTOM : MENU_DEFAULT);
    pMenu->YPos = FrBackdropRacing ? 0.f : MENU_TRACKSELECT_YPOS;
    carouselLevel = -1;
    carouselOffset = 0;
}

BOOL HandleTrackSelectMenu(FrMenuHeader* menuHeader, DWORD dwInput) {
    switch (dwInput) {
//$BUGBUG: This #ifdef is a temp workaround for May02_TechBeta (and possibly future beta releases).
/// Eventually, we should support track mirroring and reversing.
#if defined(SHIPPING) && !defined(FREEVOLT_OFFLINE)
        // Don't let user mirror or reverse track
#else
        case MENU_INPUT_UP:
            TrackSelectMirrorTrack();
            return TRUE;

        case MENU_INPUT_DOWN:
            TrackSelectReverseTrack();
            return TRUE;
#endif

        case MENU_INPUT_LEFT:
            TrackSelectPrevTrack();
            return TRUE;

        case MENU_INPUT_RIGHT:
            TrackSelectNextTrack();
            return TRUE;

        case MENU_INPUT_BACK:
            g_SelectTrackStateEngine.Return(STATEENGINE_TERMINATED);
            return TRUE;

        case MENU_INPUT_SELECT:
            if (FrSelectingFrontend ||
                IsLevelTypeAvailable(gTitleScreenVars.iLevelNum, gTitleScreenVars.mirror,
                                     gTitleScreenVars.reverse)) {
                g_SelectTrackStateEngine.Return(STATEENGINE_COMPLETED);
                return TRUE;
            }
            break;
    }

    return FALSE;
}

void TrackSelectMirrorTrack() {
    if (FrSelectingFrontend || GameSettings.GameType == GAMETYPE_TRAINING)
        return;
    if (GetLevelInfo(gTitleScreenVars.iLevelNum)->TrackType == TRACK_TYPE_BATTLE)
        return;

    gTitleScreenVars.mirror = !gTitleScreenVars.mirror;

    LoadTrackTimes(gTitleScreenVars.iLevelNum, gTitleScreenVars.mirror, gTitleScreenVars.reverse);
}

void TrackSelectReverseTrack() {
    if (FrSelectingFrontend || GameSettings.GameType == GAMETYPE_TRAINING)
        return;
    if (GetLevelInfo(gTitleScreenVars.iLevelNum)->TrackType == TRACK_TYPE_BATTLE)
        return;
    if (!gTitleScreenVars.reverse && !DoesLevelReverseExist(gTitleScreenVars.iLevelNum))
        return;

    gTitleScreenVars.reverse = !gTitleScreenVars.reverse;

    LoadTrackTimes(gTitleScreenVars.iLevelNum, gTitleScreenVars.mirror, gTitleScreenVars.reverse);
}

void TrackSelectPrevTrack() {
    LEVELINFO* pLevelInfo;

    // Select previous allowed level
    do {
        gTitleScreenVars.iLevelNum--;
        if (gTitleScreenVars.iLevelNum < 0)
            gTitleScreenVars.iLevelNum = GameSettings.LevelNum - 1;

        pLevelInfo = GetLevelInfo(gTitleScreenVars.iLevelNum);
        gTrackScreenLevelNum = gTitleScreenVars.iLevelNum;
    } while (!IsLevelSelectable(gTitleScreenVars.iLevelNum));

    if (GameSettings.GameType == GAMETYPE_TRAINING && !FrSelectingFrontend)
        FrPreviewStuntArena(gTitleScreenVars.iLevelNum);
    // Setup info
    strncpy(StartData.LevelDir, pLevelInfo->szDir, MAX_PATH);
    strncpy(RegistrySettings.LevelDir, pLevelInfo->szDir, MAX_PATH);

    // Load level image and best times
    LoadTrackTimes(gTitleScreenVars.iLevelNum, gTitleScreenVars.mirror, gTitleScreenVars.reverse);

    // (Make sure directory exists
    if (!DoesLevelExist(gTitleScreenVars.iLevelNum))
        SetLevelUnavailable(gTitleScreenVars.iLevelNum);
}

void TrackSelectNextTrack() {
    LEVELINFO* pLevelInfo;

    do {
        gTitleScreenVars.iLevelNum++;
        if (gTitleScreenVars.iLevelNum >= GameSettings.LevelNum)
            gTitleScreenVars.iLevelNum = 0;

        pLevelInfo = GetLevelInfo(gTitleScreenVars.iLevelNum);
        gTrackScreenLevelNum = gTitleScreenVars.iLevelNum;
    } while (!IsLevelSelectable(gTitleScreenVars.iLevelNum));

    if (GameSettings.GameType == GAMETYPE_TRAINING && !FrSelectingFrontend)
        FrPreviewStuntArena(gTitleScreenVars.iLevelNum);
    // Setup Info
    pLevelInfo = GetLevelInfo(gTitleScreenVars.iLevelNum);
    strncpy(StartData.LevelDir, pLevelInfo->szDir, MAX_PATH);
    strncpy(RegistrySettings.LevelDir, pLevelInfo->szDir, MAX_PATH);

    // Load level image and Best Times
    LoadTrackTimes(gTitleScreenVars.iLevelNum, gTitleScreenVars.mirror, gTitleScreenVars.reverse);

    // (Make sure directory exists
    if (!DoesLevelExist(gTitleScreenVars.iLevelNum))
        SetLevelUnavailable(gTitleScreenVars.iLevelNum);
}

/////////////////////////////////////////////////////////////////////
//
// Draw Track Name
//
/////////////////////////////////////////////////////////////////////
// Over a background race there is no frontend video screen: show the track picture as a 2D panel.
void FrDrawTrackPicturePanel(long level, FLOAT textBoxTop, FLOAT pictureHeight = 192) {
    struct CachedPicture { D3DTexture* texture = nullptr; unsigned used = 0; };
    static std::map<long, CachedPicture> pictures;
    static unsigned frame = 0;
    ++frame;
    std::vector<long> levels;
    int selected = 0, previous = -1;
    for (long i = 0; i < GameSettings.LevelNum; ++i) {
        if (!IsLevelSelectable(i)) continue;
        if (GameSettings.GameType == GAMETYPE_TRAINING && GetLevelInfo(i)->TrackType != TRACK_TYPE_TRAINING)
            continue;
        if (i == level) selected = int(levels.size());
        if (i == carouselLevel) previous = int(levels.size());
        levels.push_back(i);
    }
    if (levels.empty()) return;
    const int count = int(levels.size());
    if (carouselLevel != level) {
        if (previous >= 0) {
            int steps = selected - previous;
            if (steps > count / 2) steps -= count;
            if (steps < -count / 2) steps += count;
            carouselOffset += steps * 272.f;
            carouselOffset = Max(-544.f, Min(544.f, carouselOffset));
        }
        carouselLevel = level;
    }
    carouselOffset *= expf(-12.f * RealTimeStep);
    // Load the selected image first, then neighbours, at most one image per frame.
    const int priority[] = {0, -1, 1, -2, 2};
    for (int relative : priority) {
        const long id = levels[(selected + relative + count * 2) % count];
        auto found = pictures.find(id);
        if (found != pictures.end()) { found->second.used = frame; continue; }
        auto& entry = pictures[id];
        entry.used = frame;
        // Same sources as the frontend video screen (LoadTrackSelectTexture).
        const auto* info = GetLevelInfo(id);
        std::string path = info ? std::string("D:\\gfx\\") + info->szName + ".bmp" : "";
        if (info && !std::filesystem::exists(FrResolveAsset(path.c_str())))
            path = std::string(info->szDir) + "\\" + info->szName + ".bmp";
        if (path.empty() || !std::filesystem::exists(FrResolveAsset(path.c_str())))
            path = "D:\\gfx\\Acclaim.bmp";
        try {
            entry.texture = FrLoadBitmapTexture(path.c_str(), nullptr, false);
        } catch (const std::exception&) {
            entry.texture = nullptr;
        }
        break;
    }
    const FLOAT height = pictureHeight, width = height * 4.f / 3.f, pad = 8;
    const FLOAT y = textBoxTop - 14 - pad - height;
    DrawNewSpruBox(gMenuWidthScale * 40, gMenuHeightScale * (y - pad), gMenuWidthScale * 560,
                   gMenuHeightScale * (height + 2 * pad));
    const float scaleX = Min(1.f, FrHorizontalScale()), scaleY = Min(1.f, 1.f / FrHorizontalScale());
    FrSetSceneScissor(320 + (48 * gMenuWidthScale - 320) * scaleX,
                      240 + (y * gMenuHeightScale - 240) * scaleY,
                      320 + (592 * gMenuWidthScale - 320) * scaleX,
                      240 + ((y + height) * gMenuHeightScale - 240) * scaleY);
    for (int relative = -2; relative <= 2; ++relative) {
        if (count == 1 && relative != 0) continue;
        const long id = levels[(selected + relative + count * 2) % count];
        const float offset = relative * 272.f + carouselOffset;
        const float scale = 1.f - .2f * Min(1.f, fabsf(offset) / 272.f);
        const float imageWidth = width * scale, imageHeight = height * scale;
        const float x = 320 + offset - imageWidth * .5f;
        const float imageY = y + (height - imageHeight) * .5f;
        auto found = pictures.find(id);
        if (found == pictures.end() || !found->second.texture) continue;
        found->second.used = frame;
        DrawMenuImage(found->second.texture, gMenuWidthScale * x, gMenuHeightScale * imageY,
                      gMenuWidthScale * imageWidth, gMenuHeightScale * imageHeight);
    }
    FrClearSceneScissor();
    while (pictures.size() > 7) {
        auto oldest = pictures.begin();
        for (auto it = pictures.begin(); it != pictures.end(); ++it)
            if (it->second.used < oldest->second.used) oldest = it;
        if (oldest->second.texture) oldest->second.texture->Release();
        pictures.erase(oldest);
    }
}

void DrawTrackSelectMenu(FrMenuHeader* menuHeader, MENU* menu) {
    LEVELINFO* pLevelInfo = GetLevelInfo(gTitleScreenVars.iLevelNum);
    const FLOAT menuY = menuHeader->m_YPos + (FrBackdropRacing ? MENU_TRACKSELECT_YPOS : 0);
    if (FrBackdropRacing)
        FrDrawTrackPicturePanel(gTitleScreenVars.iLevelNum, menuY - MENU_TOP_PAD);

    FLOAT fMaxItemWidth = Max(CalcMaxStringWidth(1, &gTitleScreen_Text[TEXT_LENGTH]),
                              CalcMaxStringWidth(1, &gTitleScreen_Text[TEXT_DIFFICULTY]));

    FLOAT fMaxDataWidth = CalcMaxStringWidth(4, &gTitleScreen_Text[TEXT_EASY]);

    FLOAT fTextWidth;
    swprintf(MenuBuffer, L"%d %s", 99999, gTitleScreen_Text[TEXT_METERS]);
    fTextWidth = g_pFont->GetTextWidth(MenuBuffer);
    if (fTextWidth > fMaxDataWidth)
        fMaxDataWidth = fTextWidth;

    FLOAT fMaxWidth = fMaxItemWidth + 20 + fMaxDataWidth;
    for (int i = 0; i < GameSettings.LevelNum; i++) {
        if (IsLevelSelectable(i) && GetLevelInfo(i)) {
            swprintf(MenuBuffer, L"%s %s%s", GetLevelInfo(i)->strName,
                     TEXT_TABLE(TEXT_MIRROR_ABREV_PARENTHESIS), TEXT_TABLE(TEXT_REVERSE_ABREV_PARENTHESIS));
            fMaxWidth = Max(fMaxWidth, g_pFont->GetTextWidth(MenuBuffer));
        }
    }

    FLOAT xPos1 = menuHeader->m_XPos - (fMaxWidth) / 2;
    FLOAT yPos = menuY;
    FLOAT xPos2 = xPos1 + fMaxItemWidth + 20;

    DrawNewSpruBox(gMenuWidthScale * (xPos1 - MENU_LEFT_PAD), gMenuHeightScale * (yPos - MENU_TOP_PAD),
                   gMenuWidthScale * (fMaxWidth + MENU_LEFT_PAD + MENU_RIGHT_PAD),
                   gMenuHeightScale *
                       (MENU_TEXT_HEIGHT * 3 + MENU_TEXT_VSKIP * 2 + MENU_TOP_PAD + MENU_BOTTOM_PAD));

    BeginTextState();

    // Track Name
    // $MD: $LOCALIZE
    swprintf(MenuBuffer, L"%s %s%s %s", pLevelInfo->strName,
             (gTitleScreenVars.mirror) ? TEXT_TABLE(TEXT_MIRROR_ABREV_PARENTHESIS) : L"",
             (gTitleScreenVars.reverse) ? TEXT_TABLE(TEXT_REVERSE_ABREV_PARENTHESIS) : L"",
             (pLevelInfo->ObtainFlags & LEVEL_ONLINEONLY) ? L"Online" : L"");

    long color = MENU_TEXT_RGB_LOLITE;

    if (IsLevelTypeAvailable(gTitleScreenVars.iLevelNum, gTitleScreenVars.mirror, gTitleScreenVars.reverse))
        color = MENU_TEXT_RGB_CHOICE;

    g_pFont->DrawText(menuHeader->m_XPos, yPos, color, MenuBuffer, MENU_FONT_CENTER_X);
    yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP * 2;

    if (FrSelectingFrontend) {
        g_pFont->DrawText(menuHeader->m_XPos, yPos, MENU_TEXT_RGB_NORMAL, L"Frontend", MENU_FONT_CENTER_X);
        return;
    }
    if (pLevelInfo->TrackType == TRACK_TYPE_TRAINING) {
        if (fr_online::contentUnlocked())
            swprintf(MenuBuffer, L"%s: %ld", TEXT_TABLE(TEXT_PROGRESS_STARS), FrStuntPreviewTotal);
        else
            swprintf(MenuBuffer, L"%s: %ld / %ld", TEXT_TABLE(TEXT_PROGRESS_STARS), FrStuntPreviewFound,
                     FrStuntPreviewTotal);
        g_pFont->DrawText(menuHeader->m_XPos, yPos, MENU_TEXT_RGB_NORMAL, MenuBuffer, MENU_FONT_CENTER_X);
        return;
    }
    // Track Length
    DrawMenuText(xPos1, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_LENGTH));
    if ((pLevelInfo->TrackType == TRACK_TYPE_BATTLE) || (pLevelInfo->TrackType == TRACK_TYPE_TRAINING)) {
        DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL, L"n/a");
    } else if (pLevelInfo->Length != ZERO) {
        swprintf(MenuBuffer, L"%d %s", (int)pLevelInfo->Length, gTitleScreen_Text[TEXT_METERS]);
        DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL, MenuBuffer);
    } else {
        DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_TRACK_UNKNOWN));
    }
    yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;

    // Difficulty
    DrawMenuText(xPos1, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_DIFFICULTY));
    if (pLevelInfo->LevelClass < RACE_CLASS_BRONZE)
        DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_TRACK_UNKNOWN));
    else
        DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_EASY + pLevelInfo->LevelClass - 1));

    // If level not available, say so
    if (!IsLevelTypeAvailable(gTitleScreenVars.iLevelNum, gTitleScreenVars.mirror,
                              gTitleScreenVars.reverse)) {
        if (!(TIME2MS(TimerCurrent) & 128)) {
            swprintf(MenuBuffer, TEXT_TABLE(TEXT_TRACK_LOCKED));
            fTextWidth = g_pFont->GetTextWidth(MenuBuffer);
            FLOAT xPos = (640 - fTextWidth) / 2;
            FLOAT yPos = (480 - (FLOAT)(MENU_TEXT_HEIGHT)) / 2;
            DrawNewSpruBox(gMenuWidthScale * (xPos - MENU_TEXT_HSKIP) - 10,
                           gMenuHeightScale * (yPos - MENU_TEXT_VSKIP) - 8,
                           gMenuWidthScale * (fTextWidth + MENU_TEXT_HSKIP * 2) + 20,
                           gMenuHeightScale * (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP * 2) + 25);

            BeginTextState();
            DrawMenuText(xPos, yPos, MENU_TEXT_RGB_HILITE, MenuBuffer);
        }
    }
}

// $MD: added
//-----------------------------------------------------------------------------
// Name: SetHasSubscriptionLevels
// Desc: Allows the use of "premium levels" if we have a subscription
// NOTE: g_bHasSubscription is set when you sign on and cleared when you sign off
//-----------------------------------------------------------------------------
VOID SetHasSubscriptionLevels() {
    for (int i = 0; i < GameSettings.LevelNum; i++) {
        LEVELINFO* pLevel = GetLevelInfo(i);
        if (pLevel->ObtainFlags & LEVEL_ONLINEONLY) {
            if (g_bHasSubscription)
                SetLevelSelectable(i);
            else
                SetLevelUnselectable(i);
        }
    }
}

CSelectTrackStateEngine g_SelectTrackStateEngine;

//-----------------------------------------------------------------------------
// Name: Process()
// Desc: Main control function for the state engine
//-----------------------------------------------------------------------------
HRESULT CSelectTrackStateEngine::Process() {
    enum {
        SELECTTRACK_STATE_BEGIN = STATEENGINE_STATE_BEGIN,
        SELECTTRACK_STATE_MAINLOOP,
    };

    switch (m_State) {
        case SELECTTRACK_STATE_BEGIN: {
            if (GameSettings.RandomTrack && !FrSelectingFrontend) {
                // User can't pick a track. Skip ahead.
                Return(STATEENGINE_COMPLETED);
                break;
            }

            // re-call car select func if 'AllTracks' true
            // if( AllTracks )
            //    InitDefaultLevels();

            // $MD: added subscription levels
            SetHasSubscriptionLevels();

            // Load level image and best times
            LoadTrackTimes(gTitleScreenVars.iLevelNum, gTitleScreenVars.mirror, gTitleScreenVars.reverse);

            gTitleScreenVars.iLevelNum = FrSelectingFrontend
                                             ? GetLevelNum(const_cast<char*>(FrFrontendName.c_str()))
                                             : GetLevelNum(RegistrySettings.LevelDir);
            if (gTitleScreenVars.iLevelNum == -1)
                gTitleScreenVars.iLevelNum = 0;
            LEVELINFO* pLevelInfo = GetLevelInfo(gTitleScreenVars.iLevelNum);
            strncpy(StartData.LevelDir, pLevelInfo->szDir, MAX_PATH);

            // Make sure directory exists
            if (!DoesLevelExist(gTitleScreenVars.iLevelNum))
                SetLevelUnavailable(gTitleScreenVars.iLevelNum);

            // get next then prev track to ensure valid level for game type - BKK 03/05/99
            // PT: Changed to Prev -> Next so it goes to the first ones when playing stunt or battle
            TrackSelectPrevTrack();
            TrackSelectNextTrack();

            // Make sure track isn't mirrored or reversed if its a battle track
            if (GetLevelInfo(gTitleScreenVars.iLevelNum)->TrackType == TRACK_TYPE_BATTLE) {
                gTitleScreenVars.mirror = FALSE;
                gTitleScreenVars.reverse = FALSE;
            }

            if (!DoesLevelReverseExist(gTitleScreenVars.iLevelNum)) {
                gTitleScreenVars.reverse = FALSE;
            }

            if (FrSelectingFrontend || GameSettings.GameType == GAMETYPE_TRAINING)
                gTitleScreenVars.mirror = gTitleScreenVars.reverse = FALSE;
            // Level number shown on the video screens
            gTrackScreenLevelNum = gTitleScreenVars.iLevelNum;

            // Set the track select menu and camera position
            g_pMenuHeader->SetNextMenu(&Menu_TrackSelect);
            g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_TRACK_SELECT);

            m_State = SELECTTRACK_STATE_MAINLOOP;
            break;
        }

        case SELECTTRACK_STATE_MAINLOOP:
            // Nothing to do, as control is in the menus
            break;
    }

    // Handle the menus
    g_pMenuHeader->HandleMenus();

    return S_FALSE;
}
