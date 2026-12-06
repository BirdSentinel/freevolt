//-----------------------------------------------------------------------------
// File: fr_ui_single_player_game.cpp
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "system/fr_system_settings.h"
#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_single_player_game.h"
#include "ui/fr_ui_race_difficulty.h"
#include "ui/fr_ui_enter_name.h"
#include "ui/fr_ui_select_car.h"
#include "ui/fr_ui_select_track.h"
#include "ui/fr_ui_race_overview.h"
#include "race/fr_race_offline_modes.h"

CSinglePlayerGameStateEngine g_SinglePlayerGameStateEngine;

//-----------------------------------------------------------------------------
// Name: Process()
// Desc: Main control function for the state engine
//-----------------------------------------------------------------------------
HRESULT CSinglePlayerGameStateEngine::Process() {
    enum {
        SINGLEPLAYERGAME_STATE_BEGIN = STATEENGINE_STATE_BEGIN,
        SINGLEPLAYERGAME_STATE_BACKOUT,
        SINGLEPLAYERGAME_STATE_SELECTMODE,
        SINGLEPLAYERGAME_STATE_POSTSELECTMODE,
        SINGLEPLAYERGAME_STATE_SELECTCUP,
        SINGLEPLAYERGAME_STATE_POSTSELECTCUP,
        SINGLEPLAYERGAME_STATE_SELECTDIFFICULTY,
        SINGLEPLAYERGAME_STATE_POSTSELECTDIFFICULTY,
        SINGLEPLAYERGAME_STATE_ENTERNAME,
        SINGLEPLAYERGAME_STATE_POSTENTERNAME,
        SINGLEPLAYERGAME_STATE_SELECTCAR,
        SINGLEPLAYERGAME_STATE_POSTSELECTCAR,
        SINGLEPLAYERGAME_STATE_SELECTTRACK,
        SINGLEPLAYERGAME_STATE_POSTSELECTTRACK,
        SINGLEPLAYERGAME_STATE_SETTINGS,
        SINGLEPLAYERGAME_STATE_POSTSETTINGS,
        SINGLEPLAYERGAME_STATE_RACEOVERVIEW,
        SINGLEPLAYERGAME_STATE_POSTRACEOVERVIEW,
        SINGLEPLAYERGAME_STATE_STARTGAME,
    };

    switch (m_State) {
        case SINGLEPLAYERGAME_STATE_BACKOUT:
            Return(STATEENGINE_TERMINATED);
            break;

        case SINGLEPLAYERGAME_STATE_BEGIN:
            // Initialise variables
            GameSettings.GameType = GAMETYPE_SINGLE;
            GameSettings.RandomCars = FALSE;
            GameSettings.RandomTrack = gTitleScreenVars.RandomTrack;
            gTitleScreenVars.iCurrentPlayer = 0;
            gTitleScreenVars.numberOfPlayers = 1;

            g_pMenuHeader->SetNextMenu(NULL);
            g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_RACE);
            // Fall through to next state

        case SINGLEPLAYERGAME_STATE_SELECTMODE:
            g_pActiveStateEngine->Call(&g_OfflineModeStateEngine);
            m_State = SINGLEPLAYERGAME_STATE_POSTSELECTMODE;
            break;
        case SINGLEPLAYERGAME_STATE_POSTSELECTMODE:
            if (g_OfflineModeStateEngine.GetStatus() == STATEENGINE_TERMINATED)
                return GotoState(SINGLEPLAYERGAME_STATE_BACKOUT);
        case SINGLEPLAYERGAME_STATE_SELECTDIFFICULTY:
            // Call the SelectDifficulty state engine
            g_pActiveStateEngine->Call(&g_SelectDifficultyStateEngine);
            m_State = SINGLEPLAYERGAME_STATE_POSTSELECTDIFFICULTY;
            break;

        case SINGLEPLAYERGAME_STATE_POSTSELECTDIFFICULTY:
            // If user backed out, go back a few states
            if (g_SelectDifficultyStateEngine.GetStatus() == STATEENGINE_TERMINATED)
                return GotoState(SINGLEPLAYERGAME_STATE_SELECTMODE);
            // Else, fall through to next state

        case SINGLEPLAYERGAME_STATE_ENTERNAME:
            // Call the EnterName state engine
            g_pActiveStateEngine->Call(&g_EnterNameStateEngine);
            m_State = SINGLEPLAYERGAME_STATE_POSTENTERNAME;
            break;

        case SINGLEPLAYERGAME_STATE_POSTENTERNAME:
            // If user backed out, go back a few states
            if (g_EnterNameStateEngine.GetStatus() == STATEENGINE_TERMINATED)
                return GotoState(SINGLEPLAYERGAME_STATE_SELECTDIFFICULTY);
            // Else, fall through to next state

        case SINGLEPLAYERGAME_STATE_SELECTCAR:
            if (GameSettings.GameType == GAMETYPE_CLOCKWORK)
                return GotoState(SINGLEPLAYERGAME_STATE_SELECTTRACK);
            // Call the SelectCar state engine
            g_pActiveStateEngine->Call(&g_SelectCarStateEngine);
            m_State = SINGLEPLAYERGAME_STATE_POSTSELECTCAR;
            break;

        case SINGLEPLAYERGAME_STATE_POSTSELECTCAR:
            // If user backed out, go back a few states
            if (g_SelectCarStateEngine.GetStatus() == STATEENGINE_TERMINATED)
                return GotoState(SINGLEPLAYERGAME_STATE_ENTERNAME);
            return GotoState(SINGLEPLAYERGAME_STATE_SELECTTRACK);

        case SINGLEPLAYERGAME_STATE_SELECTCUP:
            g_pActiveStateEngine->Call(&g_OfflineCupStateEngine);
            m_State = SINGLEPLAYERGAME_STATE_POSTSELECTCUP;
            break;
        case SINGLEPLAYERGAME_STATE_POSTSELECTCUP:
            if (g_OfflineCupStateEngine.GetStatus() == STATEENGINE_TERMINATED)
                return GotoState(SINGLEPLAYERGAME_STATE_SELECTCAR);
            return GotoState(SINGLEPLAYERGAME_STATE_RACEOVERVIEW);
        case SINGLEPLAYERGAME_STATE_SELECTTRACK:
            if (GameSettings.GameType == GAMETYPE_CHAMPIONSHIP)
                return GotoState(SINGLEPLAYERGAME_STATE_SELECTCUP);

            // Call the SelectTrack state engine
            g_pActiveStateEngine->Call(&g_SelectTrackStateEngine);
            m_State = SINGLEPLAYERGAME_STATE_POSTSELECTTRACK;
            break;

        case SINGLEPLAYERGAME_STATE_POSTSELECTTRACK:
            // If user backed out, go back a few states
            if (g_SelectTrackStateEngine.GetStatus() == STATEENGINE_TERMINATED) {
                if (GameSettings.RandomCars || GameSettings.GameType == GAMETYPE_CLOCKWORK)
                    return GotoState(SINGLEPLAYERGAME_STATE_ENTERNAME);
                else
                    return GotoState(SINGLEPLAYERGAME_STATE_SELECTCAR);
            }
            // Else, fall through to next state

        case SINGLEPLAYERGAME_STATE_SETTINGS:
            if(GameSettings.GameType!=GAMETYPE_SINGLE) return GotoState(SINGLEPLAYERGAME_STATE_RACEOVERVIEW);
            g_pActiveStateEngine->Call(&g_SingleRaceSettingsStateEngine);
            m_State=SINGLEPLAYERGAME_STATE_POSTSETTINGS;
            break;
        case SINGLEPLAYERGAME_STATE_POSTSETTINGS:
            if(g_SingleRaceSettingsStateEngine.GetStatus()==STATEENGINE_TERMINATED)
                return GotoState(SINGLEPLAYERGAME_STATE_SELECTTRACK);
            return GotoState(SINGLEPLAYERGAME_STATE_RACEOVERVIEW);

        case SINGLEPLAYERGAME_STATE_RACEOVERVIEW:
            // Call the SelectTrack state engine
            g_pActiveStateEngine->Call(&g_RaceOverviewStateEngine);
            m_State = SINGLEPLAYERGAME_STATE_POSTRACEOVERVIEW;
            break;

        case SINGLEPLAYERGAME_STATE_POSTRACEOVERVIEW:
            // If user backed out, go back a few states
            if (g_RaceOverviewStateEngine.GetStatus() == STATEENGINE_TERMINATED) {
                if(GameSettings.GameType==GAMETYPE_SINGLE) return GotoState(SINGLEPLAYERGAME_STATE_SETTINGS);
                if (GameSettings.GameType == GAMETYPE_CHAMPIONSHIP)
                    return GotoState(SINGLEPLAYERGAME_STATE_SELECTCUP);

                if (GameSettings.RandomTrack) {
                    if (GameSettings.RandomCars || GameSettings.GameType == GAMETYPE_CLOCKWORK)
                        return GotoState(SINGLEPLAYERGAME_STATE_ENTERNAME);
                    else
                        return GotoState(SINGLEPLAYERGAME_STATE_SELECTCAR);
                } else
                    return GotoState(SINGLEPLAYERGAME_STATE_SELECTTRACK);
            }
            // Else, fall through to next state

        case SINGLEPLAYERGAME_STATE_STARTGAME:
            // Start the game!
            g_bTitleScreenRunGame = TRUE;
            // Return( STATEENGINE_COMPLETED );
            g_pMenuHeader->SetNextMenu(NULL);

            // no state exists during race.
            // g_pActiveStateEngine->HandleExitToChild();
            g_pActiveStateEngine = NULL;
            // not sure we want to be touching g_pActiveStateEngine directly (isn't done anywhere else).
            // we're bypassing the HandleEnter**/HandleExit** functions here, which seems bad.
            break;
    }

    // Handle the menus
    g_pMenuHeader->HandleMenus();

    return S_FALSE;
}
