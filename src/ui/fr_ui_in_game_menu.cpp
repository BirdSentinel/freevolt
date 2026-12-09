#include "camera/fr_camera_photo.h"
#include "race/fr_replay_archive.h"
#include "render/fr_render_hud_settings.h"
#include "nav/fr_nav_route_guide.h"
#include "input/fr_input_yaw_settings.h"
#include "camera/fr_camera_weapon_view.h"
#include "network/fr_network_session.h"
//-----------------------------------------------------------------------------
// File: fr_ui_in_game_menu.cpp
//
// Desc:
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include <vector>
#include <stdexcept>
#include "system/fr_system_engine.h"
#include "race/fr_race_offline_modes.h"
#include "vehicle/fr_vehicle_options.h"
#include "system/fr_system_globals.h"
#include "math/fr_math_geometry.h"
#include "render/fr_render_particles.h"
#include "render/fr_render_models.h"
#include "object/fr_object_antenna.h"
#include "physics/fr_physics_collision.h"
#include "physics/fr_physics_rigid_body.h"
#include "vehicle/fr_vehicle_car.h"
#include "vehicle/fr_vehicle_skins.h"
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
#include "race/fr_race_start_grid.h"
#include "object/fr_object_pickups.h"
#include "render/fr_render_hud.h"
#include "sound/fr_sound_effect_engine.h"
#include "sound/fr_sound_music.h"
#include "race/fr_race_loop.h"
#include "system/fr_system_configuration_reader.h"
#include "system/fr_system_settings.h"
#include "ui/fr_ui_text.h"

#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_confirm.h" // gConfirmMenuReturnVal
#include "ui/fr_ui_confirm_give_up.h"
#include "ui/fr_ui_in_game_menu.h"
#include "ui/fr_ui_best_times.h"
#include "ui/fr_ui_options.h"
#include "ui/fr_ui_show_message.h"

#ifdef ENABLE_STATISTICS
// Statistics disabled for July Consumer Beta
#include "network/fr_network_statistics.h"
#endif // ENABLE_STATISTICS

#define MENU_INGAME_XPOS 100
#define MENU_INGAME_YPOS 150

static void CreateInGameMenu(FrMenuHeader* menuHeader, MENU* menu);
static BOOL HandleInGameMenu(FrMenuHeader* menuHeader, DWORD dwInput);

static void CreateInGameOptionsMenu(FrMenuHeader* menuHeader, MENU* menu);

static BOOL SelectPreviousTrack(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static BOOL SelectNextTrack(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static void MenuSaveReplay(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static void MenuSaveLocalPlayerCarInfo(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);

static void DrawNextTrack(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem, int itemIndex);

extern MENU Menu_InGameOptions;
static void CreateNewRaceMenu(FrMenuHeader*, MENU*);
static BOOL HandleNewRaceMenu(FrMenuHeader*, DWORD);
static void DrawNewRaceMenu(FrMenuHeader*, MENU*);
MENU FrNewRaceMenu = {(intptr_t)L"Next Race", MENU_NOBOX | MENU_ENTER_BOTTOM | MENU_EXIT_BOTTOM,
    CreateNewRaceMenu, HandleNewRaceMenu, DrawNewRaceMenu, 320, 0};
static long newRaceTrack, newRaceCar, newRaceCars, newRaceLaps, newRacePickups;
static bool newRaceStarting = FALSE;
static long newRaceMode;
static long newRaceMirror, newRaceReverse;
static bool NewRaceVariantAllowed(bool mirror, bool reverse) {
    return newRaceMode != GAMETYPE_TRAINING &&
        GetLevelInfo(newRaceTrack)->TrackType != TRACK_TYPE_BATTLE &&
        IsLevelTypeAvailable(newRaceTrack, mirror, reverse);
}
static void ValidateNewRaceVariants() {
    if (!NewRaceVariantAllowed(newRaceMirror != FALSE, newRaceReverse != FALSE)) {
        newRaceReverse = FALSE;
        if (!NewRaceVariantAllowed(newRaceMirror != FALSE, false)) newRaceMirror = FALSE;
    }
}
const WCHAR* FrNextRaceVariantLabel(long reverse) {
    const bool enabled = (reverse ? newRaceReverse : newRaceMirror) != FALSE;
    const bool allowed = NewRaceVariantAllowed(reverse ? newRaceMirror != FALSE : true,
                                               reverse ? true : newRaceReverse != FALSE);
    return reverse ? (enabled ? L"Reversed: On" : allowed ? L"Reversed: Off" : L"Reversed: N/A")
                   : (enabled ? L"Mirrored: On" : allowed ? L"Mirrored: Off" : L"Mirrored: N/A");
}
static FrMenuItem* nextSessionItem = nullptr;
static FrMenuItem* finishChampionshipItem = nullptr;
static FrMenuItem* photoItem = nullptr;
static bool SoloSetup(long mode) {
    return mode == GAMETYPE_TRIAL || mode == GAMETYPE_PRACTICE || mode == GAMETYPE_TRAINING;
}
static bool NextSessionTrack(long level) {
    return IsLevelSelectable(level) && IsLevelAvailable(level) && DoesLevelExist(level) &&
           (GameSettings.GameType != GAMETYPE_TRAINING || GetLevelInfo(level)->TrackType == TRACK_TYPE_TRAINING);
}
static bool MultipleStuntArenas() {
    int count = 0;
    for (long level = 0; level < GameSettings.LevelNum; ++level)
        if (NextSessionTrack(level) && ++count > 1) return true;
    return false;
}
static const WCHAR* NewSessionName(long mode) {
    return mode == GAMETYPE_TRIAL ? L"Next Time Trial" : mode == GAMETYPE_PRACTICE ? L"Next Practice"
           : mode == GAMETYPE_TRAINING ? L"Next Stunt Arena" : L"Next Race";
}
void FrDrawTrackPicturePanel(long level, FLOAT textBoxTop, FLOAT pictureHeight = 192);
static long newRaceSameCar, newRaceBotRating;
static int NextRaceStartRow() { return newRaceMode==GAMETYPE_SINGLE ? (newRaceSameCar?6:7) : 5; }
static void CreateNewRaceMenu(FrMenuHeader* h, MENU* menu) {
    newRaceMode = GameSettings.GameType;
    newRaceTrack = GetLevelNum(StartData.LevelDir);
    newRaceMirror = GameSettings.Mirrored;
    newRaceReverse = GameSettings.Reversed;
    ValidateNewRaceVariants();
    newRaceCar = StartData.PlayerData[StartData.LocalPlayerNum].CarType;
    newRaceCars = Min(StartData.PlayerNum, long(newRaceMode == GAMETYPE_CLOCKWORK ? MAX_NUM_PLAYERS : MAX_RACE_CARS));
    newRaceLaps = StartData.Laps;
    newRacePickups = GameSettings.AllowPickups;
    newRaceStarting = FALSE;
    newRaceSameCar=FrSingleSameCar; newRaceBotRating=FrSingleBotRating;
    menu->CurrentItemIndex = 0;
    for (int i = 0; i < (SoloSetup(newRaceMode) ? 3 : newRaceMode==GAMETYPE_SINGLE?8:6); ++i) h->AddMenuItem(L"");
    if(newRaceMode==GAMETYPE_SINGLE) h->menuItemCount=short(NextRaceStartRow()+1);
}
static BOOL HandleNewRaceMenu(FrMenuHeader* h, DWORD input) {
    if (newRaceStarting) return TRUE;
    const long row = SoloSetup(newRaceMode) && h->activeMenu->CurrentItemIndex == 2
                         ? 5 : h->activeMenu->CurrentItemIndex;
    if (input == MENU_INPUT_BACK) { h->SetNextMenu(&Menu_InGame); return TRUE; }
    if (row == 0 && (input == MENU_INPUT_X || input == MENU_INPUT_Y)) {
        long& value = input == MENU_INPUT_X ? newRaceMirror : newRaceReverse;
        const bool mirror = input == MENU_INPUT_X ? !newRaceMirror : newRaceMirror != FALSE;
        const bool reverse = input == MENU_INPUT_Y ? !newRaceReverse : newRaceReverse != FALSE;
        if (value || NewRaceVariantAllowed(mirror, reverse)) value = !value;
        return TRUE;
    }
    if (input == MENU_INPUT_UP) return SelectPreviousMenuItem(h, h->activeMenu, nullptr);
    if (input == MENU_INPUT_DOWN) return SelectNextMenuItem(h, h->activeMenu, nullptr);
    if (input == MENU_INPUT_LEFT || input == MENU_INPUT_RIGHT) {
        const long step = input == MENU_INPUT_LEFT ? -1 : 1;
        if (row == 0) {
            for (long tries = 0; tries < GameSettings.LevelNum; ++tries) {
                newRaceTrack = (newRaceTrack + step + GameSettings.LevelNum) % GameSettings.LevelNum;
                if (NextSessionTrack(newRaceTrack)) break;
            }
            ValidateNewRaceVariants();
        } else if (row == 1) newRaceCar = step > 0 ? NextValidCarType(newRaceCar) : PrevValidCarType(newRaceCar);
        else if (row == 2) newRaceCars = Max(StartData.LocalNum, Min(long(newRaceMode == GAMETYPE_CLOCKWORK ? MAX_NUM_PLAYERS : MAX_RACE_CARS), newRaceCars + step));
        else if (row == 3) newRaceLaps = Max(1L, Min(20L, newRaceLaps + step));
        else if (row == 4) newRacePickups = !newRacePickups;
        else if (newRaceMode==GAMETYPE_SINGLE && row==5) {
            newRaceSameCar=!newRaceSameCar; h->menuItemCount=short(NextRaceStartRow()+1);
        } else if(newRaceMode==GAMETYPE_SINGLE && row==6 && !newRaceSameCar) {
            newRaceBotRating=FrCycleBotRating(newRaceBotRating,step);
        }
        return TRUE;
    }
    if (input == MENU_INPUT_SELECT) {
        if (row != NextRaceStartRow()) {
            SelectNextMenuItem(h, h->activeMenu, nullptr);
            return TRUE;
        }
        strncpy(StartData.LevelDir, GetLevelInfo(newRaceTrack)->szDir, MAX_PATH);
        StartData.Laps = newRaceLaps;
        auto& player = StartData.PlayerData[StartData.LocalPlayerNum];
        if (player.CarType != newRaceCar) {
            player.CarType = newRaceCar;
            player.SkinNum = FrSelectedCarSkin(newRaceCar);
        }
        GameSettings.CarType = newRaceCar;
        if (!SoloSetup(newRaceMode)) gTitleScreenVars.pickUps = newRacePickups;
        GameSettings.RandomTrack = FALSE;
        ValidateNewRaceVariants();
        GameSettings.Mirrored = gTitleScreenVars.mirror = newRaceMirror;
        GameSettings.Reversed = gTitleScreenVars.reverse = newRaceReverse;
        GameSettings.GameType = StartData.GameType = newRaceMode;
        if (newRaceMode == GAMETYPE_TRAINING) {
            GameSettings.Mirrored = GameSettings.Reversed = FALSE;
            GameSettings.PlayMode = MODE_ARCADE;
        }
        if (SoloSetup(newRaceMode)) {
            // Preserve the local driver and the mode's start slot; no AI or pickups.
            const auto local = player;
            StartData.PlayerData[0] = local;
            StartData.LocalPlayerNum = 0;
            StartData.LocalNum = newRaceCars = 1;
            StartData.AllowPickups = GameSettings.AllowPickups = FALSE;
        }
        newRaceCars = Min(newRaceCars, long(newRaceMode == GAMETYPE_CLOCKWORK ? MAX_NUM_PLAYERS : MAX_RACE_CARS));
        while (StartData.PlayerNum < newRaceCars) {
            const long car = PickRandomCar();
            if (!AddPlayerToStartData(PLAYER_CPU, StartData.PlayerNum, car, 0, 0, CTRL_TYPE_CPU_AI, 0, CarInfo[car].Name)) break;
        }
        StartData.PlayerNum = newRaceCars;
        if(newRaceMode==GAMETYPE_SINGLE) {
            FrSingleSameCar=newRaceSameCar; FrSingleBotRating=newRaceBotRating;
            std::vector<long> used;
            for(int i=0;i<StartData.PlayerNum;++i)
                if(StartData.PlayerData[i].PlayerType!=PLAYER_CPU) used.push_back(StartData.PlayerData[i].CarType);
            for(int i=0;i<StartData.PlayerNum;++i) {
                auto& bot=StartData.PlayerData[i];
                if(bot.PlayerType!=PLAYER_CPU) continue;
                bot.CarType=newRaceSameCar ? newRaceCar : FrPickRaceBot(newRaceBotRating,newRaceCar,used.data(),long(used.size()));
                used.push_back(bot.CarType);
                bot.SkinNum=0;
                strncpy(bot.Name,CarInfo[bot.CarType].Name,sizeof(bot.Name)-1);
                bot.Name[sizeof(bot.Name)-1]=0;
            }
        }
        if (!SoloSetup(newRaceMode)) RandomizeStartingGrid();
        newRaceStarting = TRUE;
        h->SetNextMenu(NULL);
        return TRUE;
    }
    return FALSE;
}
static void DrawNewRaceMenu(FrMenuHeader* h, MENU*) {
    const float offset = h->m_YPos;
    const float top=newRaceMode==GAMETYPE_SINGLE?230.f:274.f;
    const int fields=SoloSetup(newRaceMode)?1:NextRaceStartRow()-1;
    FrDrawTrackPicturePanel(newRaceTrack, top+14+offset, newRaceMode==GAMETYPE_SINGLE?148.f:192.f);
    DrawNewSpruBox(gMenuWidthScale * 50, gMenuHeightScale * (top + offset),
                   gMenuWidthScale * 540, gMenuHeightScale * (66 + fields*22));
    BeginTextState();
    const long row = h->activeMenu->CurrentItemIndex;
    auto color = [&](int i) { return row == i ? MENU_TEXT_RGB_HILITE : MENU_TEXT_RGB_NORMAL; };
    WCHAR variantName[MAX_LEVEL_NAME + 16];
    swprintf(variantName, L"%s%s%s", GetLevelInfo(newRaceTrack)->strName,
             newRaceMirror ? L" (M)" : L"", newRaceReverse ? L" (R)" : L"");
    WCHAR* trackName = variantName;
    const float trackNameWidth = Min(360.f, g_pFont->GetTextWidth(trackName));
    DrawMenuTextWithArrows(row == 0, 320 - trackNameWidth * .5f, top+4 + offset,
                          color(0), trackName, 360);
    const WCHAR* labels[] = {L"Vehicle", L"Number of Vehicles", L"Number of Laps", L"Pickups", L"Bots use player vehicle", L"Bot vehicle rating"};
    for (int i = 1; i <= fields; ++i) {
        DrawMenuText(66, top+14 + i * 22 + offset, color(i), const_cast<WCHAR*>(labels[i - 1]));
        if (i == 1) swprintf(MenuBuffer, L"%S", CarInfo[newRaceCar].Name);
        else if (i == 4) swprintf(MenuBuffer, L"%s", newRacePickups ? L"On" : L"Off");
        else if(i==5) swprintf(MenuBuffer,L"%s",newRaceSameCar?L"On":L"Off");
        else if(i==6) swprintf(MenuBuffer,L"%s",FrBotRatingLabel(newRaceBotRating));
        else swprintf(MenuBuffer, L"%ld", i == 2 ? newRaceCars : newRaceLaps);
        DrawMenuTextWithArrows(row == i, 335.f, top+14 + i * 22 + offset,
                              MENU_TEXT_RGB_NORMAL, MenuBuffer, 210.f);
    }
    const WCHAR* start = newRaceMode == GAMETYPE_TRIAL ? L"Start Time Trial"
                         : newRaceMode == GAMETYPE_PRACTICE ? L"Start Practice"
                         : newRaceMode == GAMETYPE_TRAINING ? L"Start Stunt Arena" : L"Start race";
    g_pFont->DrawText(320, top + 35 + fields*22 + offset,
                      color(SoloSetup(newRaceMode) ? 2 : NextRaceStartRow()), const_cast<WCHAR*>(start), MENU_FONT_CENTER_X);
}

CInGameMenuStateEngine g_InGameMenuStateEngine;
void DrawTextWithReceivedInviteIcon(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem,
                                    int itemIndex);
extern FrMenuItem MenuItem_FriendsWithInviteIcon;

////////////////////////////////////////////////////////////////
//
// In Game Menu
//
////////////////////////////////////////////////////////////////
extern MENU Menu_InGame = {
    (intptr_t)L"Paused",
    MENU_DEFAULT | MENU_CENTRE_X | MENU_CENTRE_Y, // Menu type
    CreateInGameMenu,                             // Create menu function
    HandleInGameMenu,                             // Input handler function
    NULL,                                         // Menu draw function
    MENU_INGAME_XPOS,                             // X coord
    MENU_INGAME_YPOS,                             // Y Coord
};

static FrMenuItem MenuItem_StartNewRace = {
    TEXT_NEWRACE,         // Text label index
    0,
    NULL,                 // Data
    NULL,
};

static FrMenuItem MenuItem_StartNextRace = {
    TEXT_STARTNEXTRACE,   // Text label index
    MENU_TEXT_WIDTH * 18, // Space needed to draw item data
    NULL,                 // Data
    DrawNextTrack,        // Draw Function
};

// Create
void CreateInGameMenu(FrMenuHeader* menuHeader, MENU* menu) {
    if (GameSettings.GameType == GAMETYPE_TESTDRIVE) {
        photoItem = nextSessionItem = finishChampionshipItem = nullptr;
        menu->TextIndex = (intptr_t)L"Paused";
        menu->CurrentItemIndex = 0;
        menuHeader->AddMenuItem(L"Resume");
        menuHeader->AddMenuItem(TEXT_OPTIONS);
        menuHeader->AddMenuItem(L"Back to Editor");
        return;
    }
    menu->TextIndex = GameSettings.GameType == GAMETYPE_CHAMPIONSHIP &&
                              ChampionshipEndMode == CHAMPIONSHIP_END_MENU
                          ? TEXT_CHAMPIONSHIP : (intptr_t)L"Paused";
    if (fr_online::active()) {
        menu->CurrentItemIndex = 0;
        menuHeader->AddMenuItem(TEXT_RESUME_RACE);
        if (!fr_online::championshipInProgress()) menuHeader->AddMenuItem(L"Return to waiting room");
        menuHeader->AddMenuItem(TEXT_OPTIONS);
        menuHeader->AddMenuItem(L"Leave online");
        if (PLR_LocalPlayer->RaceFinishTime && !ReplayMode) menuHeader->AddMenuItem(TEXT_SAVE_REPLAY);
        return;
    }
    // Calc the menu item data width needed for displaying track names
    FLOAT fMaxLevelNamePixelWidth = 0;
    for (long level = 0; level < GameSettings.LevelNum; level++) {
        if (IsLevelSelectable(level) && IsLevelAvailable(level) && DoesLevelExist(level)) {
            FLOAT fLevelNamePixelWidth = g_pFont->GetTextWidth(GetLevelInfo(level)->strName);
            if (fLevelNamePixelWidth > fMaxLevelNamePixelWidth)
                fMaxLevelNamePixelWidth = fLevelNamePixelWidth;
        }
    }
    static WCHAR strRightArrow[3] = {0x0020, 0x2192, 0x0000};
    fMaxLevelNamePixelWidth += g_pFont->GetTextWidth(strRightArrow);
    MenuItem_StartNewRace.DataWidth = 0;
    nextSessionItem = nullptr;
    finishChampionshipItem = nullptr;
    MenuItem_StartNextRace.DataWidth = IsMultiPlayer() ? fMaxLevelNamePixelWidth : 0;
    MenuItem_StartNextRace.DrawFunc = IsMultiPlayer() ? DrawNextTrack : NULL;

    menu->CurrentItemIndex = 0;

    BOOL bLocalPlayerHasFinishedRace =
        (PLR_LocalPlayer->RaceFinishTime && (ChampionshipEndMode == CHAMPIONSHIP_END_FINISHED ||
                                             ChampionshipEndMode == CHAMPIONSHIP_END_WAITING_FOR_FINISH ||
                                             ChampionshipEndMode == CHAMPIONSHIP_END_QUALIFIED ||
                                             ChampionshipEndMode == CHAMPIONSHIP_END_FAILED));

    if (!bLocalPlayerHasFinishedRace && ChampionshipEndMode != CHAMPIONSHIP_END_MENU)
        menuHeader->AddMenuItem(TEXT_RESUME_RACE);

    // - mwetzel - taking out pointless "resume" option
    //  // Resume?
    //  if ((ChampionshipEndMode != CHAMPIONSHIP_END_MENU) &&
    //      (!ReachedEndOfReplay))
    //  {
    //          menuHeader->AddMenuItem( TEXT_RESUME_RACE );
    //  }
    //$END_MODIFICATIONS

    // continue / end championship
    if (ChampionshipEndMode == CHAMPIONSHIP_END_MENU ||
        (GameSettings.GameType == GAMETYPE_REPLAY && StartDataStorage.GameType == GAMETYPE_CHAMPIONSHIP)) {
        if (CupTable.QualifyFlag == CUP_QUALIFY_YES || CupTable.QualifyFlag == CUP_QUALIFY_TRIESLEFT) {
            // PT: Set the label to continue or end champion ship, depending if we are finished
            if (CupTable.QualifyFlag == CUP_QUALIFY_YES &&
                CupTable.RaceNum + 1 >= CupData[CupTable.CupType].NRaces) {
                menuHeader->AddMenuItem(L"Finish Championship");
                finishChampionshipItem = menuHeader->menuItems[menuHeader->menuItemCount - 1];
            } else
                menuHeader->AddMenuItem(TEXT_CONTINUE_CHAMP);
        } else
            menuHeader->AddMenuItem(TEXT_END_CHAMP);
    }

    // give up championship try?
    if (GameSettings.GameType == GAMETYPE_CHAMPIONSHIP &&
        ChampionshipEndMode == CHAMPIONSHIP_END_WAITING_FOR_FINISH && !Players[0].RaceFinishTime)
        menuHeader->AddMenuItem(TEXT_GIVEUP_CHAMP);

    // - mwetzel - taking out "restart race" option
    //  // Restart?
    //  //---------------------------
    //  if ((GameSettings.GameType != GAMETYPE_CHAMPIONSHIP) &&         // Not in championship
    //      (GameSettings.GameType != GAMETYPE_REPLAY || StartDataStorage.GameType != GAMETYPE_CHAMPIONSHIP)
    //      && // Not in championship replay (GameSettings.GameType != GAMETYPE_PRACTICE) &&             //
    //      not in practice (GameSettings.GameType != GAMETYPE_TRAINING) &&             // not in training
    //      (!IsMultiPlayer() || (IsServer() && !ReplayMode)) &&        // Not in multiplayer unless server
    //      !(ReplayMode && IsMultiPlayer())  // Not if replaying and was a multiplayer game
    //      )
    //  {
    //      menuHeader->AddMenuItem( TEXT_RESTART_RACE );
    //  }
    //$END_MODIFICATIONS

    // next track
    if (IsMultiPlayer() && IsServer() && !GameSettings.RandomTrack && !ReplayMode) {
        // TODO: Handle case for "if( GameSettings.RandomTrack == TRUE )"

        if (bLocalPlayerHasFinishedRace)
            menuHeader->AddMenuItem(&MenuItem_StartNextRace);
        else
            {
                menuHeader->AddMenuItem(NewSessionName(GameSettings.GameType));
                nextSessionItem = menuHeader->menuItems[menuHeader->menuItemCount - 1];
            }
    }

    if (!IsMultiPlayer() && !ReplayMode && GameSettings.GameType != GAMETYPE_CHAMPIONSHIP &&
        (GameSettings.GameType != GAMETYPE_TRAINING || MultipleStuntArenas())) {
        if (bLocalPlayerHasFinishedRace && GameSettings.GameType != GAMETYPE_TRAINING)
            menuHeader->AddMenuItem(&MenuItem_StartNextRace);
        else
            {
                menuHeader->AddMenuItem(NewSessionName(GameSettings.GameType));
                nextSessionItem = menuHeader->menuItems[menuHeader->menuItemCount - 1];
            }
    }

    // Players menu only available in multiplayer games
    if (IsMultiPlayer()) {
        menuHeader->AddMenuItem(TEXT_PLAYERS);
    }

    // Friends only available if the player is logged in

    // Replay
    if (PLR_LocalPlayer->RaceFinishTime && !ReplayMode && FrReplayRecordingAllowed()) menuHeader->AddMenuItem(TEXT_SAVE_REPLAY);
    if (FrReplayCanSave() && !ReplayMode && !IsMultiPlayer() && FrReplayRecordingAllowed()) {
        if (PLR_LocalPlayer->RaceFinishTime != 0) {
            menuHeader->AddMenuItem(TEXT_VIEW_REPLAY);
        }
    } else if (ReplayMode) {
        menuHeader->AddMenuItem(TEXT_RESTART_REPLAY);
    }

    // In-game best times
    if (GameSettings.GameType == GAMETYPE_TRIAL) {
        menuHeader->AddMenuItem(TEXT_BESTTRIALTIMES);
    }
    // In-game options
    menuHeader->AddMenuItem(TEXT_OPTIONS);
    photoItem = nullptr;
    if (FrPhotoAvailable()) {
        menuHeader->AddMenuItem(L"Photo mode");
        photoItem = menuHeader->menuItems[menuHeader->menuItemCount - 1];
    }

#ifdef SHIPPING
    // Don't allow save options for shipping versions.
#else
    // Save Replay for Game Gauge (in Dev mode)
    if (Version == VERSION_DEV && !PLR_LocalPlayer->RaceFinishTime && !FrReplayCanSave() && FrReplayRecordingAllowed()) {
        menuHeader->AddMenuItem(TEXT_SAVE_REPLAY);
    }
#endif // SHIPPING

    // Quit
    menuHeader->AddMenuItem(TEXT_QUIT_RACE);
}

HRESULT CInGameMenuStateEngine::Process() {
    switch (m_State) {
        case INGAMEMENU_STATE_BEGIN:
            GameSettings.Paws = TRUE;

#ifdef OLD_AUDIO
            PauseAllSfx();
#else
            g_SoundEngine.PauseAll();
            g_MusicManager.Pause();
#endif // OLD_AUDIO
       // - might actually want this, depending on how we implement vibration
       //                        SetSafeAllJoyForces();
       //$END_REMOVAL

            if (GameSettings.GameType == GAMETYPE_CHAMPIONSHIP && PLR_LocalPlayer->RaceFinishTime &&
                !AllPlayersFinished) {
                ForceAllCarFinish();
            } else {
                g_pMenuHeader->ClearMenuHeader();
                g_pMenuHeader->SetNextMenu(&Menu_InGame);
            }

            m_State = INGAMEMENU_STATE_MAINLOOP;
            return S_OK;

        case INGAMEMENU_STATE_MAINLOOP:
            if (newRaceStarting && !g_pMenuHeader->activeMenu) {
                newRaceStarting = FALSE;
                return GotoState(INGAMEMENU_STATE_RESTARTRACE);
            }
            // Nothing to do, as control is in the menus
            break;

        case INGAMEMENU_STATE_POSTCONFIRMRESTART:
            // If user choose not to quite, return to mainloop
            if (g_ShowSimpleMessage.GetStatus() == STATEENGINE_TERMINATED)
                return GotoState(INGAMEMENU_STATE_MAINLOOP);
            // Else, fall through to next state

        case INGAMEMENU_STATE_RESTARTRACE:
            GameLoopQuit = GAMELOOP_QUIT_RESTART;
            SetFadeEffect(FADE_DOWN);
            Return();
            break;

        case INGAMEMENU_STATE_POSTCONFIRMQUIT:
            // If user choose not to quit, return to mainloop
            if (g_ShowSimpleMessage.GetStatus() == STATEENGINE_TERMINATED)
                return GotoState(INGAMEMENU_STATE_MAINLOOP);
            // Else, fall through to next state

        case INGAMEMENU_STATE_QUITRACE:
            // g_pMenuHeader->ClearMenuHeader();
            g_pMenuHeader->SetNextMenu(NULL);

//
#ifdef ENABLE_STATISTICS
            // Statistics disabled for July Consumer Beta
            // Do work specific to XOnline networking
            if (gTitleScreenVars.bUseXOnline) {
                // Updated Number of Started Races/Battles Statistics
                StatsLocalPlayersExitingMatch();
            }
#endif // ENABLE_STATISTICS

            GameLoopQuit = GAMELOOP_QUIT_FRONTEND;
            g_bShowWinLoseSequence = FALSE;
            ChampionshipEndMode = CHAMPIONSHIP_END_FINISHED;

            SetFadeEffect(FADE_DOWN);
            Return();
            break;

        case INGAMEMENU_STATE_EXIT:
            g_pMenuHeader->SetNextMenu(NULL);
            BOOL bLocalPlayerHasFinishedRace = (PLR_LocalPlayer->RaceFinishTime &&
                                                (ChampionshipEndMode == CHAMPIONSHIP_END_FINISHED ||
                                                 ChampionshipEndMode == CHAMPIONSHIP_END_WAITING_FOR_FINISH ||
                                                 ChampionshipEndMode == CHAMPIONSHIP_END_QUALIFIED ||
                                                 ChampionshipEndMode == CHAMPIONSHIP_END_FAILED));
            if (bLocalPlayerHasFinishedRace)
                SetConsoleMessage(TEXT_TABLE(TEXT_PRESS_START_TO_CONTINUE), NULL, MENU_COLOR_ORANGE,
                                  MENU_COLOR_WHITE, 10, CONSOLE_MESSAGE_FOREVER);
            GameSettings.Paws = FALSE;
#ifdef OLD_AUDIO
            ResumeAllSfx();
#else
            g_SoundEngine.ResumeAll();
            if (RegistrySettings.MusicOn)
                g_MusicManager.Play();
#endif // OLD_AUDIO

            Return();
            break;
    }

    // Handle the menus
    g_pMenuHeader->HandleMenus();

    return S_FALSE;
}

BOOL HandleInGameMenu(FrMenuHeader* menuHeader, DWORD dwInput) {
    if (GameSettings.GameType == GAMETYPE_TESTDRIVE && dwInput == MENU_INPUT_SELECT) {
        switch (menuHeader->activeMenu->CurrentItemIndex) {
        case 0:
            menuHeader->SetNextMenu(nullptr);
            g_InGameMenuStateEngine.NextState(CInGameMenuStateEngine::INGAMEMENU_STATE_EXIT);
            break;
        case 1:
            menuHeader->SetNextMenu(&Menu_InGameOptions);
            break;
        case 2:
            g_InGameMenuStateEngine.NextState(CInGameMenuStateEngine::INGAMEMENU_STATE_QUITRACE);
            break;
        }
        return TRUE;
    }
    if (dwInput == MENU_INPUT_SELECT && menuHeader->highlightedMenuItem == photoItem && FrPhotoAvailable()) { FrPhotoEnter(); return TRUE; }
    if (dwInput == MENU_INPUT_SELECT && menuHeader->highlightedMenuItem->TextIndex == TEXT_SAVE_REPLAY) {
        FrReplaySavePrompt(); return TRUE;
    }
    if (fr_online::active() && dwInput == MENU_INPUT_SELECT) {
        auto item = menuHeader->highlightedMenuItem->TextIndex;
        if (!fr_online::championshipInProgress() && menuHeader->activeMenu->CurrentItemIndex == 1) {
            fr_online::returnWaitingRoom();
            return TRUE;
        }
        if (menuHeader->activeMenu->CurrentItemIndex == (fr_online::championshipInProgress() ? 2 : 3)) {
            fr_online::leave();
            GameLoopQuit = GAMELOOP_QUIT_FRONTEND;
            return TRUE;
        }
        if (item == TEXT_RESUME_RACE) {
            menuHeader->SetNextMenu(NULL);
            g_InGameMenuStateEngine.NextState(CInGameMenuStateEngine::INGAMEMENU_STATE_EXIT);
            return TRUE;
        }
    }
    switch (menuHeader->highlightedMenuItem == nextSessionItem
                ? TEXT_NEWRACE : menuHeader->highlightedMenuItem == finishChampionshipItem
                ? TEXT_CONTINUE_CHAMP : menuHeader->highlightedMenuItem->TextIndex) {
        case TEXT_RESUME_RACE:
            if (dwInput == MENU_INPUT_SELECT) {
                menuHeader->SetNextMenu(NULL);
                g_InGameMenuStateEngine.NextState(CInGameMenuStateEngine::INGAMEMENU_STATE_EXIT);
                return TRUE;
            }
            break;
            // - mwetzel - taking out pointless "resume" option
            //      case TEXT_RESUME_RACE:
            //          if( dwInput == MENU_INPUT_SELECT )
            //          {
            //              //MenuGoForward( pMenuHeader, pMenuHeader->m_pMenu, pMenuHeader->m_pCurrentItem );
            //              g_InGameMenuStateEngine.NextState( CInGameMenuStateEngine::INGAMEMENU_STATE_EXIT);
            //              return TRUE;
            //          }
            //          break;
            //$END_MODIFICATIONS

        case TEXT_BESTTRIALTIMES:
            if (dwInput == MENU_INPUT_SELECT) {
                g_pActiveStateEngine->Call(&g_BestTimesStateEngine);
                return TRUE;
            }
            break;
        case TEXT_CONTINUE_CHAMP:
            if (dwInput == MENU_INPUT_SELECT) {
                // SetContinueChamp( pMenuHeader, pMenuHeader->m_pMenu, pMenuHeader->m_pCurrentItem );
                GameLoopQuit = GAMELOOP_QUIT_CHAMP_CONTINUE;
                SetFadeEffect(FADE_DOWN);

                ReplayMode = FALSE;
                RPL_RecordReplay = TRUE;

                RPL_InitReplayBuffer();

                // MenuGoForward(menuHeader, menu, menuItem);
                menuHeader->SetNextMenu(NULL);
                return TRUE;
            }
            break;

        case TEXT_END_CHAMP:
            if (dwInput == MENU_INPUT_SELECT) {
                // SetEndChamp( pMenuHeader, pMenuHeader->m_pMenu, pMenuHeader->m_pCurrentItem );
                GameLoopQuit = GAMELOOP_QUIT_FRONTEND;
                SetFadeEffect(FADE_DOWN);

                ReplayMode = FALSE;
                RPL_RecordReplay = TRUE;
                RPL_InitReplayBuffer();

                // MenuGoForward(menuHeader, menu, menuItem);
                menuHeader->SetNextMenu(NULL);
                return TRUE;
            }
            break;

        case TEXT_GIVEUP_CHAMP:
            if (dwInput == MENU_INPUT_SELECT) {
                // SetGiveUpChampTry( pMenuHeader, pMenuHeader->m_pMenu, pMenuHeader->m_pCurrentItem );
                menuHeader->SetNextMenu(&Menu_ConfirmGiveup);
                return TRUE;
            }
            break;

            // - mwetzel - taking out "restart race" option
            //      case TEXT_RESTART_RACE:
            //          if( dwInput == MENU_INPUT_SELECT )
            //          {
            //              //AskRestartRace( pMenuHeader, pMenuHeader->m_pMenu, pMenuHeader->m_pCurrentItem
            //              ); g_ShowSimpleMessage.Begin( -1, TEXT_MENU_CONFIRM_RESTART, TEXT_YES,
            //              TEXT_BUTTON_B_NO); g_InGameMenuStateEngine.NextState(
            //              CInGameMenuStateEngine::INGAMEMENU_STATE_POSTCONFIRMRESTART); return TRUE;
            //          }
            //          break;
            //$END_MODIFICATIONS

        case TEXT_RESTART_REPLAY:
            if (dwInput == MENU_INPUT_SELECT) {
                // SetRestartReplay( pMenuHeader, pMenuHeader->m_pMenu, pMenuHeader->m_pCurrentItem );
                Assert(ReplayMode);
                GameLoopQuit = GAMELOOP_QUIT_RESTART_REPLAY;

                // MenuGoForward(menuHeader, menu, menuItem);
                menuHeader->SetNextMenu(NULL);

                SetFadeEffect(FADE_DOWN);
                return TRUE;
            }
            break;

        case TEXT_VIEW_REPLAY:
            if (dwInput == MENU_INPUT_SELECT) {
                FrReplayViewCurrent();
                return TRUE;
            }
            break;

        case TEXT_OPTIONS:
            if (dwInput == MENU_INPUT_SELECT) {
                // MenuGoForward( pMenuHeader, pMenuHeader->m_pMenu, pMenuHeader->m_pCurrentItem );
                menuHeader->SetNextMenu(&Menu_InGameOptions);
                return TRUE;
            }
            break;

        case TEXT_QUIT_RACE:
            if (dwInput == MENU_INPUT_SELECT) {
                // AskQuitRace( pMenuHeader, pMenuHeader->m_pMenu, pMenuHeader->m_pCurrentItem );
                g_ShowSimpleMessage.Begin(NULL, TEXT_TABLE(TEXT_MENU_CONFIRM_QUIT),
                                          TEXT_TABLE(TEXT_BUTTON_A_YES), TEXT_TABLE(TEXT_BUTTON_B_NO));
                g_InGameMenuStateEngine.NextState(CInGameMenuStateEngine::INGAMEMENU_STATE_POSTCONFIRMQUIT);
                return TRUE;
            }
            break;

        case TEXT_SAVE_REPLAY:
            if (dwInput == MENU_INPUT_SELECT) {
                MenuSaveReplay(menuHeader, menuHeader->activeMenu, menuHeader->highlightedMenuItem);
                return TRUE;
            }
            break;

        case TEXT_NEWRACE:
            if (!IsMultiPlayer()) {
                if (dwInput == MENU_INPUT_SELECT) {
                    FrNewRaceMenu.TextIndex = (intptr_t)NewSessionName(GameSettings.GameType);
                    menuHeader->SetNextMenu(&FrNewRaceMenu);
                    return TRUE;
                }
                break;
            }
            switch (dwInput) {
                case MENU_INPUT_LEFT:
                    return SelectPreviousTrack(menuHeader, menuHeader->activeMenu,
                                               menuHeader->highlightedMenuItem);
                case MENU_INPUT_RIGHT:
                    return SelectNextTrack(menuHeader, menuHeader->activeMenu,
                                           menuHeader->highlightedMenuItem);
                case MENU_INPUT_SELECT:
                    // AskRestartRace( pMenuHeader, pMenuHeader->m_pMenu, pMenuHeader->m_pCurrentItem );
                    g_ShowSimpleMessage.Begin(NULL, TEXT_TABLE(TEXT_MENU_CONFIRM_RESTART),
                                              TEXT_TABLE(TEXT_BUTTON_A_YES), TEXT_TABLE(TEXT_BUTTON_B_NO));
                    g_InGameMenuStateEngine.NextState(
                        CInGameMenuStateEngine::INGAMEMENU_STATE_POSTCONFIRMRESTART);
                    return TRUE;
            }
            break;

        case TEXT_STARTNEXTRACE:
            if (!IsMultiPlayer()) {
                if (dwInput == MENU_INPUT_SELECT) {
                    FrNewRaceMenu.TextIndex = TEXT_STARTNEXTRACE;
                    menuHeader->SetNextMenu(&FrNewRaceMenu);
                    return TRUE;
                }
                break;
            }
            switch (dwInput) {
                case MENU_INPUT_LEFT:
                    return SelectPreviousTrack(menuHeader, menuHeader->activeMenu,
                                               menuHeader->highlightedMenuItem);
                case MENU_INPUT_RIGHT:
                    return SelectNextTrack(menuHeader, menuHeader->activeMenu,
                                           menuHeader->highlightedMenuItem);
                case MENU_INPUT_SELECT:
                    // AskRestartRace( pMenuHeader, pMenuHeader->m_pMenu, pMenuHeader->m_pCurrentItem );
                    g_ShowSimpleMessage.Begin(NULL, TEXT_TABLE(TEXT_MENU_CONFIRM_RESTART),
                                              TEXT_TABLE(TEXT_BUTTON_A_YES), TEXT_TABLE(TEXT_BUTTON_B_NO));
                    g_InGameMenuStateEngine.NextState(
                        CInGameMenuStateEngine::INGAMEMENU_STATE_POSTCONFIRMRESTART);
                    return TRUE;
            }
            break;
            //      case TEXT_SAVECURRENTCARINFO:
            //            if( dwInput == MENU_INPUT_SELECT )
            //            {
            //                MenuSaveLocalPlayerCarInfo( pMenuHeader, pMenuHeader->m_pMenu,
            //                pMenuHeader->m_pCurrentItem ); return TRUE;
            //            }
            //            break;
    }

    switch (dwInput) {
        case MENU_INPUT_UP:
            return SelectPreviousMenuItem(menuHeader, menuHeader->activeMenu,
                                          menuHeader->highlightedMenuItem);

        case MENU_INPUT_DOWN:
            return SelectNextMenuItem(menuHeader, menuHeader->activeMenu, menuHeader->highlightedMenuItem);

        case MENU_INPUT_BACK:
            // g_InGameMenuStateEngine.Return( STATEENGINE_TERMINATED );
            menuHeader->SetNextMenu(NULL);
            g_InGameMenuStateEngine.NextState(CInGameMenuStateEngine::INGAMEMENU_STATE_EXIT);
            return TRUE;

        case MENU_INPUT_SELECT:
            break;
    }

    return FALSE;
}

// Utility functions
// it seems this function is only reachable in VERSION_DEV.
void MenuSaveLocalPlayerCarInfo(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    int iChar, sLen;
    FILE* fp;
    FrVector3 dR;
    char filename[MAX_CAR_FILENAME];
    char dirname[MAX_CAR_FILENAME];
    int iCar = PLR_LocalPlayer->car.CarType;

    // Undo CoM changes
    CopyVec(&CarInfo[iCar].CoMOffset, &dR);
    NegateVec(&dR);
    MoveCarCoM(&CarInfo[iCar], &dR);

    // get the filename for this car's carinfo (assumes car has a MODEL 0)
    // changed "5" to "8" (to account for "cars\..." vs "D:\cars\...")
    //    sLen = strlen(CarInfo[iCar].ModelFile[0]);
    //    if (sLen <= 5) {
    //        DumpMessage("Warning", "Could not get car directory");
    //        return;                 // doesn't even have "cars\" at the start
    //    }
    //
    //    iChar = 5;
    //    while ((iChar < sLen) && (iChar < MAX_CAR_FILENAME - 1) && (CarInfo[iCar].ModelFile[0][iChar] !=
    //    '\\')) {
    //        dirname[iChar - 5] = CarInfo[iCar].ModelFile[0][iChar];
    //        iChar++;
    //    }
    //    dirname[iChar - 5] = '\0';
    sLen = strlen(CarInfo[iCar].ModelFile[0]);
    if (sLen <= 8) {
        DumpMessage("Warning", "Could not get car directory");
        return; // doesn't even have "D:\cars\" at the start
    }

    iChar = 8;
    while ((iChar < sLen) && (iChar < MAX_CAR_FILENAME - 1) && (CarInfo[iCar].ModelFile[0][iChar] != '\\')) {
        dirname[iChar - 8] = CarInfo[iCar].ModelFile[0][iChar];
        iChar++;
    }
    dirname[iChar - 8] = '\0';
    //$END_MODIFICATIONS

    //
    //    sprintf(filename, "Cars\\%s\\Parameters.txt", dirname);
    sprintf(filename, "D:\\Cars\\%s\\Parameters.txt", dirname);
    //$END_MODIFICATIONS

    // open the file
    fp = fopen(filename, "w");
    if (fp == NULL) {
        DumpMessage("Could not open file", filename);
        MoveCarCoM(&CarInfo[iCar], &CarInfo[iCar].CoMOffset);
        return;
    }

    // Write the info file
    if (!WriteOneCarInfo(&CarInfo[iCar], fp)) {
        DumpMessage("Error saving", filename);
        MoveCarCoM(&CarInfo[iCar], &CarInfo[iCar].CoMOffset);
        fclose(fp);
        return;
    }

    // Redo CoM changes
    MoveCarCoM(&CarInfo[iCar], &CarInfo[iCar].CoMOffset);

    fclose(fp);
}

void MenuSaveReplay(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    FILE* fp;

    fp = fopen("Replay.rpl", "wb");
    if (fp == NULL) {

        SetMenuMessage(TEXT_TABLE(TEXT_COULD_NOT_OPEN_FILE));

    } else {

        if (SaveReplayData(fp)) {
            SetMenuMessage(TEXT_TABLE(TEXT_SAVED_IN_REPLAY_FILE));
        } else {
            SetMenuMessage(TEXT_TABLE(TEXT_COULD_NOT_SAVE_REPLAY));
        }
        fclose(fp);
    }

    MenuGoForward(menuHeader, menu, menuItem);
}

BOOL SelectPreviousTrack(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    long level;
    LEVELINFO* li;

    // get current track
    level = GetLevelNum(StartData.LevelDir);
    if (level == -1)
        level = LEVEL_NEIGHBOURHOOD1;

    // Include installed custom tracks and avoid an unbounded empty search.
    long remaining = GameSettings.LevelNum;
    do {
        if (remaining-- <= 0)
            return FALSE;
        level--;
        if (level < 0)
            level = GameSettings.LevelNum - 1;
        li = GetLevelInfo(level);
    } while (!IsLevelSelectable(level) || !IsLevelAvailable(level) || !DoesLevelExist(level));

    // save name in start data
    strncpy(StartData.LevelDir, li->szDir, MAX_PATH);
    return TRUE;
}

BOOL SelectNextTrack(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    long level;
    LEVELINFO* li;

    // get current track
    level = GetLevelNum(StartData.LevelDir);
    if (level == -1)
        level = LEVEL_NEIGHBOURHOOD1;

    // Include installed custom tracks and avoid an unbounded empty search.
    long remaining = GameSettings.LevelNum;
    do {
        if (remaining-- <= 0)
            return FALSE;
        level++;
        if (level >= GameSettings.LevelNum)
            level = 0;
        li = GetLevelInfo(level);
    } while (!IsLevelSelectable(level) || !IsLevelAvailable(level) || !DoesLevelExist(level));

    // save name in start data
    strncpy(StartData.LevelDir, li->szDir, MAX_PATH);
    return TRUE;
}

////////////////////////////////////////////////////////////////
//
// In Game Options Menu
//
////////////////////////////////////////////////////////////////
static VOID CreateInGameSettingsMenu(FrMenuHeader* menuHeader, MENU* pMenu);
static BOOL HandleInGameSettingsMenu(FrMenuHeader* menuHeader, DWORD dwInput);

extern MENU Menu_InGameOptions = {
    TEXT_OPTIONS,
    MENU_DEFAULT | MENU_CENTRE_X | MENU_CENTRE_Y, // Menu type
    CreateInGameOptionsMenu,                      // Create menu function
    NULL,                                         // Input handler function
    NULL,                                         // Menu draw function
    MENU_INGAME_XPOS,                             // X coord
    MENU_INGAME_YPOS,                             // Y Coord
};

extern MENU Menu_InGameSettings = {
    TEXT_GAMESETTINGS,
    MENU_DEFAULT | MENU_CENTRE_X, // Menu type
    CreateInGameSettingsMenu,     // Create menu function
    HandleInGameSettingsMenu,     // Input handler function
    NULL,                         // Menu draw function
    100,                          // X coord
    110,                          // Room for the settings help dialog
};

FrMenuItem MenuItem_InGameGameSettings = {
    TEXT_GAMESETTINGS, // Text label index

    0,                    // Space needed to draw item data
    &Menu_InGameSettings, // Data
    NULL,                 // Draw Function

    SelectPreviousMenuItem, // Up Action
    SelectNextMenuItem,     // Down Action
    NULL,                   // Left Action
    NULL,                   // Right Action
    MenuGoBack,             // Back Action
    MenuGoForward,          // Forward Action
};

FrMenuItem MenuItem_InGameAudioSettings = {
    TEXT_AUDIOSETTINGS, // Text label index

    0,                   // Space needed to draw item data
    &Menu_AudioSettings, // Data
    NULL,                // Draw Function

    SelectPreviousMenuItem, // Up Action
    SelectNextMenuItem,     // Down Action
    NULL,                   // Left Action
    NULL,                   // Right Action
    MenuGoBack,             // Back Action
    MenuGoForward,          // Forward Action
};

extern MENU FrControlsMenu, FrVideoMenu;
FrMenuItem MenuItem_InGameControllerSettings = {
    TEXT_CONTROLLERSETTINGS, // Text label index

    0,               // Space needed to draw item data
    &FrControlsMenu, // Same desktop bindings as the frontend
    NULL,            // Draw Function

    SelectPreviousMenuItem, // Up Action
    SelectNextMenuItem,     // Down Action
    NULL,                   // Left Action
    NULL,                   // Right Action
    MenuGoBack,             // Back Action
    MenuGoForward,          // Forward Action
};

// Create
void CreateInGameOptionsMenu(FrMenuHeader* menuHeader, MENU* menu) {
    static FrMenuItem videoSettings = {
        TEXT_VIDEOSETTINGS, 0,    &FrVideoMenu, NULL,       SelectPreviousMenuItem,
        SelectNextMenuItem, NULL, NULL,         MenuGoBack, MenuGoForward,
    };
    menuHeader->AddMenuItem(&MenuItem_InGameGameSettings);
    menuHeader->AddMenuItem(&MenuItem_InGameAudioSettings);
    menuHeader->AddMenuItem(&videoSettings);
    menuHeader->AddMenuItem(&MenuItem_InGameControllerSettings);
}

extern FrMenuItem MenuItem_RandomCars;
extern FrMenuItem MenuItem_RandomTrack;
extern FrMenuItem MenuItem_Pickups;
extern FrMenuItem MenuItem_SpeedUnits;
extern FrMenuItem MenuItem_NumberOfCars;
extern FrMenuItem MenuItem_NumberOfLaps;

// Create Game settings menu
void CreateInGameSettingsMenu(FrMenuHeader* menuHeader, MENU* pMenu) {
    pMenu->CurrentItemIndex = 0;
    // Calc max data width for the menuitems
    MenuItem_RandomCars.DataWidth =
        CalcMaxStringWidth(2, &TEXT_TABLE(TEXT_ON)) + g_pFont->GetTextWidth(L" >");
    ;
    MenuItem_RandomTrack.DataWidth =
        CalcMaxStringWidth(2, &TEXT_TABLE(TEXT_ON)) + g_pFont->GetTextWidth(L" >");
    ;
    MenuItem_Pickups.DataWidth = CalcMaxStringWidth(2, &TEXT_TABLE(TEXT_ON)) + g_pFont->GetTextWidth(L" >");
    ;
    MenuItem_SpeedUnits.DataWidth =
        CalcMaxStringWidth(SPEED_NTYPES, &TEXT_TABLE(TEXT_MPH)) + g_pFont->GetTextWidth(L" >");
    ;

    if (PLR_LocalPlayer->RaceFinishTime) {
        // Race is finished, so allow options for the next race
        if (!IsMultiPlayer()) {
            // Single player, between-game options
            menuHeader->AddMenuItem(&MenuItem_NumberOfLaps);
            menuHeader->AddMenuItem(&MenuItem_Pickups);
            menuHeader->AddMenuItem(&MenuItem_SpeedUnits, MENU_ITEM_ACTIVE | MENU_ITEM_SELECTABLE | MENU_ITEM_VALUE_SELECTOR);
        } else if (IsServer()) {
            // Multiplayer host, between-game options
            menuHeader->AddMenuItem(&MenuItem_NumberOfLaps);
            menuHeader->AddMenuItem(&MenuItem_Pickups);
            menuHeader->AddMenuItem(&MenuItem_SpeedUnits, MENU_ITEM_ACTIVE | MENU_ITEM_SELECTABLE | MENU_ITEM_VALUE_SELECTOR);
        } else {
            // Multiplayer client, between-game options
            menuHeader->AddMenuItem(&MenuItem_SpeedUnits, MENU_ITEM_ACTIVE | MENU_ITEM_SELECTABLE | MENU_ITEM_VALUE_SELECTOR);
        }
    } else {
        // Ingame options
        menuHeader->AddMenuItem(&MenuItem_SpeedUnits, MENU_ITEM_ACTIVE | MENU_ITEM_SELECTABLE | MENU_ITEM_VALUE_SELECTOR);
    }
    FrAddRouteGuideSettings(menuHeader);
    FrAddWeaponCameraSetting(menuHeader);
    FrAddHudSettings(menuHeader);
    FrAddYawSteeringSetting(menuHeader);
    FrAddSplitLayoutSetting(menuHeader);
}

BOOL HandleInGameSettingsMenu(FrMenuHeader* menuHeader, DWORD dwInput) {
    if (FrHandleRouteGuideSettings(menuHeader, dwInput) || FrHandleWeaponCameraSetting(menuHeader, dwInput) ||
        FrHandleHudSettings(menuHeader, dwInput) || FrHandleYawSteeringSetting(menuHeader, dwInput))
        return TRUE;
    switch (menuHeader->highlightedMenuItem->TextIndex) {
        case TEXT_NUMBEROFCARS:
        case TEXT_NUMBEROFLAPS:
        case TEXT_UNITS:
            if (dwInput == MENU_INPUT_LEFT)
                return DecreaseSliderDataLong(menuHeader, menuHeader->activeMenu,
                                              menuHeader->highlightedMenuItem);
            if (dwInput == MENU_INPUT_RIGHT)
                return IncreaseSliderDataLong(menuHeader, menuHeader->activeMenu,
                                              menuHeader->highlightedMenuItem);
            break;

        case TEXT_RANDOM_CARS:
        case TEXT_RANDOM_TRACK:
        case TEXT_PICKUPS:
            if (dwInput == MENU_INPUT_LEFT)
                return ToggleMenuDataOff(menuHeader, menuHeader->activeMenu, menuHeader->highlightedMenuItem);
            if (dwInput == MENU_INPUT_RIGHT)
                return ToggleMenuDataOn(menuHeader, menuHeader->activeMenu, menuHeader->highlightedMenuItem);
            break;
    }

    switch (dwInput) {
        case MENU_INPUT_UP:
            return SelectPreviousMenuItem(menuHeader, menuHeader->activeMenu,
                                          menuHeader->highlightedMenuItem);

        case MENU_INPUT_DOWN:
            return SelectNextMenuItem(menuHeader, menuHeader->activeMenu, menuHeader->highlightedMenuItem);

        case MENU_INPUT_BACK:
            return MenuGoBack(menuHeader, menuHeader->activeMenu, menuHeader->highlightedMenuItem);
    }

    return FALSE;
}

////////////////////////////////////////////////////////////////
//
// Draw Next Track
//
////////////////////////////////////////////////////////////////
void DrawNextTrack(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex) {
    LEVELINFO* pLevelInfo = GetLevelInfo(GetLevelNum(StartData.LevelDir));
    if (NULL == pLevelInfo)
        return;

    FLOAT xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;
    FLOAT yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    DrawMenuTextWithArrows((menuItem == menuHeader->highlightedMenuItem) ? TRUE : FALSE, xPos, yPos,
                           MENU_TEXT_RGB_NORMAL, pLevelInfo->strName, menuHeader->m_ItemDataWidth);
}

void FrTestPauseTrackSelection() {
    const auto savedMode = GameSettings.GameType;
    char savedDir[MAX_PATH];
    memcpy(savedDir, StartData.LevelDir, MAX_PATH);
    for (long mode : {GAMETYPE_SINGLE, GAMETYPE_TRIAL, GAMETYPE_PRACTICE, GAMETYPE_CLOCKWORK}) {
        GameSettings.GameType = mode;
        std::vector<long> expected;
        for (long i = 0; i < GameSettings.LevelNum; ++i)
            if (IsLevelSelectable(i) && IsLevelAvailable(i) && DoesLevelExist(i))
                expected.push_back(i);
        if (expected.empty())
            continue;
        strcpy(StartData.LevelDir, GetLevelInfo(expected.back())->szDir);
        for (long i : expected)
            if (!SelectNextTrack(NULL, NULL, NULL) || GetLevelNum(StartData.LevelDir) != i)
                throw std::runtime_error("Pause New Race skipped an available track");
        SelectNextTrack(NULL, NULL, NULL);
        for (auto i = expected.rbegin(); i != expected.rend(); ++i)
            if (!SelectPreviousTrack(NULL, NULL, NULL) || GetLevelNum(StartData.LevelDir) != *i)
                throw std::runtime_error("Pause New Race reverse/wrap selection failed");
    }
    GameSettings.GameType = savedMode;
    memcpy(StartData.LevelDir, savedDir, MAX_PATH);
    printf("Pause track catalog selection passed (%ld installed tracks)\n", GameSettings.LevelNum);
}
