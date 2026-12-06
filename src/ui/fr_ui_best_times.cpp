//-----------------------------------------------------------------------------
// File: fr_ui_best_times.cpp
//
// Desc: UI implementation
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h" // TimeStep
#include "system/fr_system_timing.h"  // SaveTrackTimes
#include "level/fr_level_loader.h"    // GAMETYPE_*
#include "race/fr_race_players.h"     // for ui_TitleScreen.h to work
#include "ui/fr_ui_text.h"            // DrawMenuText
#include "ui/fr_ui_menu.h"            // MENU_DEFAULT
#include "ui/fr_ui_menu_draw.h"       // DrawSpruBox
#include "ui/fr_ui_menu_text.h"       // re-volt strings
#include "ui/fr_ui_confirm.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_enter_name.h"
#include "ui/fr_ui_select_track.h"
#include "ui/fr_ui_best_times.h"

static VOID CreateBestTimesMenu(FrMenuHeader* menuHeader, MENU* pMenu);
static BOOL HandleBestTimesMenu(FrMenuHeader* menuHeader, DWORD dwInput);
static VOID DrawBestTimes(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex);

#define MENU_BESTTIMES_XPOS 100
#define MENU_BESTTIMES_YPOS 110

////////////////////////////////////////////////////////////////
//
// Best Times menu
//
////////////////////////////////////////////////////////////////
static MENU Menu_BestTimes = {
    TEXT_BESTTRIALTIMES,
    MENU_DEFAULT | MENU_CENTRE_X, // Menu type
    CreateBestTimesMenu,          // Create menu function
    HandleBestTimesMenu,          // Input handler function
    NULL,                         // Menu draw function
    MENU_BESTTIMES_XPOS,          // X coord
    MENU_BESTTIMES_YPOS,          // Y Coord
};

// Best Times - select level
static FrMenuItem MenuItem_BestTimesLevel = {
    TEXT_NONE,     // Track name is centred in the box
    400,           // Space needed to draw item data
    NULL,          // Data (Menu to set up game and then run it)
    DrawBestTimes, // Draw Function
};

// Best Times - select level In-Game
static FrMenuItem MenuItem_BestTimesLevelInGame = {
    TEXT_NONE,     // Text label index
    400,           // Space needed to draw item data
    NULL,          // Data (Menu to set up game and then run it)
    DrawBestTimes, // Draw Function
};

// Create
void CreateBestTimesMenu(FrMenuHeader* menuHeader, MENU* pMenu) {
    if (GameSettings.Level == LEVEL_FRONTEND) {
        menuHeader->AddMenuItem(&MenuItem_BestTimesLevel);
    } else {
        menuHeader->AddMenuItem(&MenuItem_BestTimesLevelInGame);
    }
}

BOOL HandleBestTimesMenu(FrMenuHeader* menuHeader, DWORD dwInput) {
    if (GameSettings.Level == LEVEL_FRONTEND) {
        switch (dwInput) {
            case MENU_INPUT_LEFT:
                TrackSelectPrevTrack();
                return TRUE;
            case MENU_INPUT_RIGHT:
                TrackSelectNextTrack();
                return TRUE;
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
#endif // SHIPPING
        }
    }

    switch (dwInput) {
        case MENU_INPUT_BACK:
            g_BestTimesStateEngine.Return(STATEENGINE_TERMINATED);
            return TRUE;
    }

    return FALSE;
}

/////////////////////////////////////////////////////////////////////
//
// Draw Best Times
//
/////////////////////////////////////////////////////////////////////
void DrawBestTimes(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex) {
    int j;
    FLOAT xPos, yPos;
    LEVELINFO* levelInfo;
    long col;
    bool avail;

    // Draw the current level for which the times are shown
    levelInfo = GetLevelInfo(gTitleScreenVars.iLevelNum);
    if (levelInfo == NULL)
        return;
    avail =
        IsLevelTypeAvailable(gTitleScreenVars.iLevelNum, gTitleScreenVars.mirror, gTitleScreenVars.reverse);

    // Choose text colour
    if (avail)
        col = MENU_TEXT_RGB_CHOICE;
    else
        col = MENU_TEXT_RGB_LOLITE;

    xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;
    yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    // Show the selected/current track in both frontend and pause menu.
    {
        swprintf(MenuBuffer, L"%s", levelInfo->strName);

        if (gTitleScreenVars.mirror) {
            wcscat(MenuBuffer, L" ");
            wcscat(MenuBuffer, TEXT_TABLE(TEXT_MIRROR_ABREV_PARENTHESIS));
        }
        if (gTitleScreenVars.reverse) {
            wcscat(MenuBuffer, L" ");
            wcscat(MenuBuffer, TEXT_TABLE(TEXT_REVERSE_ABREV_PARENTHESIS));
        }

        g_pFont->DrawText(menuHeader->m_XPos + menuHeader->m_XSize * .5f, yPos, col, MenuBuffer,
                          MENU_FONT_CENTER_X | MENU_FONT_TRUNCATED, menuHeader->m_ItemDataWidth);
    }

    // Draw the table of best times
    xPos = 100;
    // yPos -= (MAX_RECORD_TIMES * (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) + 2 * MENU_TEXT_GAP);
    yPos += 60;

    DrawNewSpruBox(80, yPos - 16, 480, MAX_RECORD_TIMES * 22 + 32);

    BeginTextState();

    if (avail)
        col = MENU_TEXT_RGB_NORMAL;
    else
        col = MENU_TEXT_RGB_LOLITE;

    for (j = 0; j < MAX_RECORD_TIMES; j++) {
        // PC record table: time, player and car. Use measured engine-font columns
        // instead of padding a proportional font with fixed character spaces.
        const bool empty = TrackRecords.RecordLap[j].Time == MAX_LAP_TIME;
        if (empty)
            wcscpy(MenuBuffer, L"--:--:---");
        else
            swprintf(MenuBuffer, L"%02d:%02d:%03d", MINUTES(TrackRecords.RecordLap[j].Time),
                     SECONDS(TrackRecords.RecordLap[j].Time), THOUSANDTHS(TrackRecords.RecordLap[j].Time));
        DrawMenuText(xPos, yPos, col, MenuBuffer, 120);
        swprintf(MenuBuffer, L"%.16S", empty ? "--" : TrackRecords.RecordLap[j].Player);
        DrawMenuText(xPos + 132, yPos, col, MenuBuffer, 150);
        swprintf(MenuBuffer, L"%.16S", empty ? "--" : TrackRecords.RecordLap[j].Car);
        DrawMenuText(xPos + 300, yPos, col, MenuBuffer, 140);
        yPos += 22;
    }
}

CBestTimesStateEngine g_BestTimesStateEngine;

//-----------------------------------------------------------------------------
// Name: Process()
// Desc: Main control function for the state engine
//-----------------------------------------------------------------------------
HRESULT CBestTimesStateEngine::Process() {
    enum {
        BESTTIMES_STATE_BEGIN = STATEENGINE_STATE_BEGIN,
        BESTTIMES_STATE_MAINLOOP,
    };

    switch (m_State) {
        case BESTTIMES_STATE_BEGIN:
            // Initialise
            gTitleScreenVars.iCurrentPlayer = 0;
            gTitleScreenVars.numberOfPlayers = 1;

            if (GameSettings.Level == LEVEL_FRONTEND) {
                GameSettings.GameType = GAMETYPE_TRIAL;
            } else {
                SaveTrackTimes();
            }

            // Make sure level is valid
            if (GameSettings.Level == LEVEL_FRONTEND) {
                TrackSelectPrevTrack();
                TrackSelectNextTrack();
            } else {
                gTitleScreenVars.iLevelNum = GameSettings.Level;
                gTitleScreenVars.mirror = GameSettings.Mirrored;
                gTitleScreenVars.reverse = GameSettings.Reversed;
            }
            //          LoadTrackTimes( gTitleScreenVars.iLevelNum, gTitleScreenVars.mirror,
            //          gTitleScreenVars.reverse );
            //$END_REMOVAL

            // Set the best times menu and camera position
            g_pMenuHeader->SetNextMenu(&Menu_BestTimes);
            if (GameSettings.Level == LEVEL_FRONTEND)
                g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_BESTTIMES);

            m_State = BESTTIMES_STATE_MAINLOOP;
            break;

        case BESTTIMES_STATE_MAINLOOP:
            // Nothing to do, as control is in menu code
            break;
    }

    // Handle active menus
    g_pMenuHeader->HandleMenus();

    return S_FALSE;
}
