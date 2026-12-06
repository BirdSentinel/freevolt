#include "race/fr_custom_championship.h"
#include "level/fr_level_multiplayer_catalogue.h"
//-----------------------------------------------------------------------------
// File: fr_ui_race_overview.cpp
//
// Desc: UI implementation
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------

#include "system/fr_system_engine.h"
#include "ui/fr_ui_menu.h"            // MENU_DEFAULT
#include "ui/fr_ui_menu_draw.h"       // DrawSpruBox
#include "system/fr_system_globals.h" // TimeStep
#include "level/fr_level_loader.h"    // GAMETYPE_*
#include "ui/fr_ui_text.h"            // BeginTextState

// re-volt specific
#include "ui/fr_ui_menu_text.h" // re-volt strings

// temporary includes?
#include "race/fr_race_players.h" // for ui_TitleScreen.h to work
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_race_overview.h"

static void CreateOverviewMenu(FrMenuHeader* menuHeader, MENU* pMenu);
static BOOL HandleOverviewMenu(FrMenuHeader* menuHeader, DWORD dwInput);
static void DrawOverview(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem, int itemIndex);
static DWORD overviewExitStatus = STATEENGINE_PROCESSING;

#define MENU_OVERVIEW_XPOS 100
#define MENU_OVERVIEW_YPOS 150

////////////////////////////////////////////////////////////////
//
// Selection Overview
//
////////////////////////////////////////////////////////////////
extern MENU Menu_Overview = {
    TEXT_SUMMARY,
    MENU_DEFAULT,       // Menu type
    CreateOverviewMenu, // Create menu function
    HandleOverviewMenu, // Input handler function
    NULL,               // Menu draw function
    MENU_OVERVIEW_XPOS, // X coord
    MENU_OVERVIEW_YPOS, // Y Coord
};

// Display Pre-Race Summary of selections
FrMenuItem MenuItem_RaceOverview = {
    TEXT_NONE,            // Text label index
    MENU_TEXT_WIDTH * 34, // Space needed to draw item data
    NULL,                 // Data
    DrawOverview,         // Draw Function
};

// Create
void CreateOverviewMenu(FrMenuHeader* menuHeader, MENU* menu) {
    overviewExitStatus = STATEENGINE_PROCESSING;
    menuHeader->activeMenu->dwFlags |= MENU_NOBOX;

    menuHeader->AddMenuItem(&MenuItem_RaceOverview);
}

BOOL HandleOverviewMenu(FrMenuHeader* menuHeader, DWORD dwInput) {
    switch (dwInput) {
        case MENU_INPUT_BACK:
            if (GameSettings.GameType == GAMETYPE_SINGLE) {
                // A menu-to-menu return keeps the title bar on screen.
                g_RaceOverviewStateEngine.Return(STATEENGINE_TERMINATED);
                return TRUE;
            }
            overviewExitStatus = STATEENGINE_TERMINATED;
            menuHeader->SetNextMenu(NULL);
            return TRUE;

        case MENU_INPUT_SELECT:
            // Overview is just a GUI confirmation screen,
            // the calling state engine will control what needs to happen to prepare and start the race.
            overviewExitStatus = STATEENGINE_COMPLETED;
            menuHeader->SetNextMenu(NULL);
            return TRUE;
    }

    return FALSE;
}

////////////////////////////////////////////////////////////////
//
// Draw Overview
//
////////////////////////////////////////////////////////////////
extern long GameModeTextIndex[];

void DrawOverview(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex) {
    FLOAT xPos, xPos2, yPos, ySize, xSize;
    LEVELINFO* levelInfo;

    levelInfo = GetLevelInfo(gTitleScreenVars.iLevelNum);
    xPos = menuHeader->m_XPos;
    yPos = menuHeader->m_YPos;

    FLOAT fItemWidth = 0.0f;
    fItemWidth = Max(fItemWidth, g_pFont->GetTextWidth(TEXT_TABLE(TEXT_LOADSCREEN_GAMEMODE)));
    fItemWidth = Max(fItemWidth, g_pFont->GetTextWidth(TEXT_TABLE(TEXT_RACERS)));
    fItemWidth = Max(fItemWidth, g_pFont->GetTextWidth(TEXT_TABLE(TEXT_LOADSCREEN_TRACK)));
    fItemWidth = Max(fItemWidth, g_pFont->GetTextWidth(TEXT_TABLE(TEXT_LENGTH)));
    fItemWidth = Max(fItemWidth, g_pFont->GetTextWidth(TEXT_TABLE(TEXT_NUMLAPS)));
    fItemWidth = Max(fItemWidth, g_pFont->GetTextWidth(TEXT_TABLE(TEXT_CAR)));

    FLOAT fDataWidth = 0.0f;
    fDataWidth = Max(fDataWidth, g_pFont->GetTextWidth(TEXT_TABLE(GameModeTextIndex[GameSettings.GameType])));
    fDataWidth = Max(fDataWidth, g_pFont->GetTextWidth(levelInfo->strName));
    swprintf(MenuBuffer, L"%S", CarInfo[gTitleScreenVars.PlayerData[0].iCarNum].Name);
    fDataWidth = Max(fDataWidth, g_pFont->GetTextWidth(MenuBuffer));

    const bool showRacers = GameSettings.GameType == GAMETYPE_SINGLE;
    const bool showTrack = GameSettings.GameType != GAMETYPE_TRAINING;
    const bool showLength = showTrack && GameSettings.GameType != GAMETYPE_NETWORK_BATTLETAG;
    const bool showLaps = GameSettings.GameType == GAMETYPE_SINGLE ||
                          GameSettings.GameType == GAMETYPE_CLOCKWORK ||
                          GameSettings.GameType == GAMETYPE_NETWORK_RACE;
    const bool showCar = GameSettings.GameType != GAMETYPE_DEMO && GameSettings.GameType != GAMETYPE_CLOCKWORK;
    const bool showFoundStar = GameSettings.GameType == GAMETYPE_PRACTICE;
    const bool showProgress = GameSettings.GameType == GAMETYPE_TRAINING;
    const int rowCount = 1 + showRacers + showTrack + showLength + showLaps + showCar + showFoundStar + showProgress;

    xSize = fItemWidth + fDataWidth + 20;
    ySize = GameSettings.GameType == GAMETYPE_CHAMPIONSHIP
                ? MENU_TEXT_HEIGHT * 5.f + MENU_TEXT_VSKIP * 10.f
                : MENU_TEXT_HEIGHT * FLOAT(rowCount) + MENU_TEXT_VSKIP * FLOAT(rowCount - 1);
    xPos += (640.f - xSize - MENU_LEFT_PAD - MENU_RIGHT_PAD) * .5f + MENU_LEFT_PAD - pMenu->XPos;
    yPos += (480.f - ySize - MENU_TOP_PAD - MENU_BOTTOM_PAD) * .5f + MENU_TOP_PAD - pMenu->YPos;
    xPos2 = xPos + fItemWidth + 20;

    DrawNewSpruBox(gMenuWidthScale * (xPos - MENU_LEFT_PAD), gMenuHeightScale * (yPos - MENU_TOP_PAD),
                   gMenuWidthScale * (xSize + MENU_LEFT_PAD + MENU_RIGHT_PAD),
                   gMenuHeightScale * (ySize + MENU_TOP_PAD + MENU_BOTTOM_PAD));

    BeginTextState();

    if (GameSettings.GameType == GAMETYPE_CHAMPIONSHIP) {
        swprintf(MenuBuffer, L"%s", (gTitleScreenVars.CupType == CUSTOM_CUP ? FrCustomCupName() : TEXT_TABLE(TEXT_BRONZECUP + gTitleScreenVars.CupType - 1)));
        // DrawMenuText(xPos, yPos, 1.0, MENU_TEXT_RGB_NORMAL,MENU_MAIN_ALPHA, MenuBuffer,0);
        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_HILITE, MenuBuffer);
        yPos += MENU_TEXT_HEIGHT + 4 * MENU_TEXT_VSKIP;

        if (gTitleScreenVars.CupType == CUSTOM_CUP) {
            swprintf(MenuBuffer, L"%d races - most points wins", CupData[CUSTOM_CUP].NRaces);
            DrawMenuText(xPos, yPos, MENU_TEXT_RGB_NORMAL, MenuBuffer); return;
        }
        // Finish 3rd or better
        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_CHAMP_FINISH_RACE1));
        yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_CHAMP_FINISH_RACE2));
        yPos += MENU_TEXT_HEIGHT + 4 * MENU_TEXT_VSKIP;

        // Finish 1st to get next cup
        if (gTitleScreenVars.CupType != RACE_CLASS_SPECIAL) {
            DrawMenuText(xPos, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_CHAMP_FINISH_CHAMP1));
            yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
            DrawMenuText(xPos, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_CHAMP_FINISH_CHAMP2));
            yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
        } else {
            DrawMenuText(xPos, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_CHAMP_FINISH_CHAMP3));
            yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
            DrawMenuText(xPos, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_CHAMP_FINISH_CHAMP4));
            yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
        }
        return;
    }

    // Game mode
    DrawMenuText(xPos, yPos, MENU_TEXT_RGB_HILITE, TEXT_TABLE(TEXT_LOADSCREEN_GAMEMODE));
    if (GameModeTextIndex[GameSettings.GameType] != TEXT_NONE) {
        DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(GameModeTextIndex[GameSettings.GameType]));
    }
    yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;

    // Number of players / cpu cars
    if (showRacers) {
        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_HILITE, TEXT_TABLE(TEXT_RACERS));
        swprintf(MenuBuffer, L"%d (%d %s)", gTitleScreenVars.numberOfCars,
                 gTitleScreenVars.numberOfCars - gTitleScreenVars.numberOfPlayers,
                 TEXT_TABLE(TEXT_CPUOPPONENT));
        DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL, MenuBuffer);
        yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
    }

    // Track
    if (showTrack) {
        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_HILITE, TEXT_TABLE(TEXT_LOADSCREEN_TRACK));
        WCHAR strLevelName[80];
        if (GameSettings.RandomTrack)
            swprintf(strLevelName, L"%s", TEXT_TABLE(TEXT_RANDOM));
        else
            swprintf(strLevelName, L"%s", levelInfo->strName);

        swprintf(MenuBuffer, L"%s %s%s", strLevelName,
                 gTitleScreenVars.reverse ? TEXT_TABLE(TEXT_REVERSE_ABREV) : L"",
                 gTitleScreenVars.mirror ? TEXT_TABLE(TEXT_MIRROR_ABREV) : L"");
        DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL, MenuBuffer);
        yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
    }

    // Track Length
    if (showLength) {
        swprintf(MenuBuffer, L"%s:", TEXT_TABLE(TEXT_LENGTH));
        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_HILITE, MenuBuffer);
        swprintf(MenuBuffer, L"%ld%s", (long)levelInfo->Length, TEXT_TABLE(TEXT_METERS_ABREV));
        DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL, MenuBuffer);
        yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
    }

    // Number of Laps
    if (showLaps) {
        swprintf(MenuBuffer, L"%s:", TEXT_TABLE(TEXT_NUMLAPS));
        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_HILITE, MenuBuffer);
        swprintf(MenuBuffer, L"%ld", gTitleScreenVars.numberOfLaps);
        DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL, MenuBuffer);
        yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
    }

    // Players Car
    if (showCar) {
        swprintf(MenuBuffer, L"%s:", TEXT_TABLE(TEXT_CAR));
        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_HILITE, MenuBuffer);

        swprintf(MenuBuffer, L"%S", CarInfo[gTitleScreenVars.PlayerData[0].iCarNum].Name);
        DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL, MenuBuffer);
        yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
    }
    //           relevance of having won a race
    //    // Whether have completed
    //    if (GameSettings.GameType == GAMETYPE_SINGLE && gTitleScreenVars.iLevelNum < LEVEL_NCUP_LEVELS)
    //    {
    //        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_HILITE, TEXT_TABLE(TEXT_LOADSCREEN_WONRACE));
    //        DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL,
    //        IsSecretWonSingleRace(gTitleScreenVars.iLevelNum) ? TEXT_TABLE(TEXT_YES) : TEXT_TABLE(TEXT_NO));
    //        yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
    //    }
    //$END_REMOVAL

    if (showFoundStar) {
        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_HILITE, TEXT_TABLE(TEXT_LOADSCREEN_FOUNDSTAR));
        DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL,
                     IsSecretFoundPractiseStars(gTitleScreenVars.iLevelNum) ? TEXT_TABLE(TEXT_YES)
                                                                            : TEXT_TABLE(TEXT_NO));
        yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
    }

    if (showProgress) {
        swprintf(MenuBuffer, L"%s:", TEXT_TABLE(TEXT_PROGRESS_STARS));
        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_HILITE, MenuBuffer);
        swprintf(MenuBuffer, L"%ld %s %ld", FrStuntPreviewFound, TEXT_TABLE(TEXT_OF), FrStuntPreviewTotal);
        DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL, MenuBuffer);
        yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
    }
}

CRaceOverviewStateEngine g_RaceOverviewStateEngine;

//-----------------------------------------------------------------------------
// Name: Process()
// Desc: Main control function for the state engine
//-----------------------------------------------------------------------------
HRESULT CRaceOverviewStateEngine::Process() {
    enum {
        OVERVIEW_STATE_BEGIN = STATEENGINE_STATE_BEGIN,
        OVERVIEW_STATE_MAINLOOP,
    };

    switch (m_State) {
        case OVERVIEW_STATE_BEGIN:
            g_pMenuHeader->SetNextMenu(&Menu_Overview);

            if (GameSettings.GameType != GAMETYPE_CHAMPIONSHIP)
                g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_SUMMARY);
            else
                g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_TROPHYALL);

            m_State = OVERVIEW_STATE_MAINLOOP;
            break;

        case OVERVIEW_STATE_MAINLOOP:
            // Nothing to do, as control is in the menus
            break;
    }

    // Handle the menus
    g_pMenuHeader->HandleMenus();
    // Keep the frontend alive until the complete dialog has left the screen.
    if (overviewExitStatus != STATEENGINE_PROCESSING && !g_pMenuHeader->activeMenu)
        Return(overviewExitStatus);

    return S_FALSE;
}
