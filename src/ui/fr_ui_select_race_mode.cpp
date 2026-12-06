//-----------------------------------------------------------------------------
// File: fr_ui_select_race_mode.cpp
//
// Desc: UI implementation
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h" // TimeStep
#include "race/fr_race_cheats.h"      // AllowEditors
#include "level/fr_level_loader.h"    // GAMETYPE_*
#include "race/fr_race_players.h"     // for ui_TitleScreen.h to work
#include "ui/fr_ui_text.h"            // DrawMenuText
#include "ui/fr_ui_menu.h"            // MENU_DEFAULT
#include "ui/fr_ui_menu_draw.h"       // DrawSpruBox
#include "ui/fr_ui_menu_text.h"       // re-volt strings
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_race_difficulty.h"
#include "ui/fr_ui_enter_name.h"
#include "ui/fr_ui_select_connection.h"
#include "ui/fr_ui_select_race_mode.h"
#include "race/fr_race_progression.h"

static void CreateStartRaceMenu(FrMenuHeader* menuHeader, MENU* menu);

static BOOL SetRaceChampionship(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static BOOL SetRaceSingle(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static BOOL SetRaceClockwork(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static BOOL SetRaceConsoleMulti(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static BOOL SetRaceTrial(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static BOOL SetRaceBattle(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static BOOL SetRacePractice(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static BOOL SetRaceTraining(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static BOOL SetRaceMultiPlayer(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static BOOL SelectPrevEditMode(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static BOOL SelectNextEditMode(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static BOOL SetRaceCalcStats(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);

static BOOL SetLoadReplay(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);

static void CreateMultiTypeMenu(FrMenuHeader* menuHeader, MENU* pMenu);
static BOOL HandleMultiTypeMenu(FrMenuHeader* menuHeader, DWORD dwInput);

static void DrawEditMode(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem, int itemIndex);

#define MENU_STARTRACE_XPOS 100
#define MENU_STARTRACE_YPOS 150

#define MENU_TOPLEVEL_XPOS 0
#define MENU_TOPLEVEL_YPOS 0

#define MENU_MULTITYPE_XPOS 100
#define MENU_MULTITYPE_YPOS 150

WCHAR* EditMenuText[] = {
    L"None",
    L"Lights",
    L"Vizibox",
    L"Objects",
    L"Instances",
    L"AI Nodes",
    L"Track Zones",
    L"Triggers",
    L"Camera Nodes",
    L"Farce Fields",
    L"Erm, nothing to see here",
    L"Pos Nodes",
};

/////////////////////////////////////////////////////////////////////
//
//  Start Race Menu
//
/////////////////////////////////////////////////////////////////////
extern MENU Menu_StartRace = {
    TEXT_SELECTRACE,
    MENU_DEFAULT | MENU_CENTRE_X, // Menu type
    CreateStartRaceMenu,          // Create menu function
    NULL,                         // Input handler function
    NULL,                         // Menu draw function
    MENU_STARTRACE_XPOS,          // X coord
    MENU_STARTRACE_YPOS,
};

// Start Race - ChampionShip
FrMenuItem MenuItem_SelectChampionship = {
    TEXT_CHAMPIONSHIP, // Text label index

    0,                    // Space needed to draw item data
    &Menu_GameDifficulty, // Data
    NULL,                 // Draw Function

    SelectPreviousMenuItem, // Up Action
    SelectNextMenuItem,     // Down Action
    NULL,                   // Left Action
    NULL,                   // Right Action
    MenuGoBack,             // Back Action
    SetRaceChampionship,    // Forward Action
};

// Start Race - Single Race
FrMenuItem MenuItem_SelectSingleRace = {
    TEXT_SINGLERACE, // Text label index

    0,                    // Space needed to draw item data
    &Menu_GameDifficulty, // Data
    NULL,                 // Draw Function

    SelectPreviousMenuItem, // Up Action
    SelectNextMenuItem,     // Down Action
    NULL,                   // Left Action
    NULL,                   // Right Action
    MenuGoBack,             // Back Action
    SetRaceSingle,          // Forward Action
};

// Start Race - Clockwork Race
FrMenuItem MenuItem_SelectClockworkRace = {
    TEXT_CLOCKWORKRACE, // Text label index

    0,                    // Space needed to draw item data
    &Menu_GameDifficulty, // Data
    NULL,                 // Draw Function

    SelectPreviousMenuItem, // Up Action
    SelectNextMenuItem,     // Down Action
    NULL,                   // Left Action
    NULL,                   // Right Action
    MenuGoBack,             // Back Action
    SetRaceClockwork,       // Forward Action
};

// Start Race - Time Trial
FrMenuItem MenuItem_SelectTrial = {
    TEXT_TIMETRIAL, // Text label index

    0,                    // Space needed to draw item data
    &Menu_GameDifficulty, // Data
    NULL,                 // Draw Function

    SelectPreviousMenuItem, // Up Action
    SelectNextMenuItem,     // Down Action
    NULL,                   // Left Action
    NULL,                   // Right Action
    MenuGoBack,             // Back Action
    SetRaceTrial,           // Forward Action
};

// Start Race - Bomb Tag

// Start Race - Practice
FrMenuItem MenuItem_SelectPractice = {
    TEXT_PRACTICE, // Text label index

    0,                    // Space needed to draw item data
    &Menu_GameDifficulty, // Data
    NULL,                 // Draw Function

    SelectPreviousMenuItem, // Up Action
    SelectNextMenuItem,     // Down Action
    NULL,                   // Left Action
    NULL,                   // Right Action
    MenuGoBack,             // Back Action
    SetRacePractice,        // Forward Action
};

// Start Race - Training
FrMenuItem MenuItem_SelectTraining = {
    TEXT_TRAINING, // Text label index

    0, // Space needed to draw item data
    //&Menu_GameDifficulty,                     // Data
    &Menu_EnterName, // No difficulty choice on stunt track// Data
    NULL,            // Draw Function

    SelectPreviousMenuItem, // Up Action
    SelectNextMenuItem,     // Down Action
    NULL,                   // Left Action
    NULL,                   // Right Action
    MenuGoBack,             // Back Action
    SetRaceTraining,        // Forward Action
};

// Start Race - Calculate car stats
FrMenuItem MenuItem_SelectCalcStats = {
    TEXT_CALCSTATS, // Text label index

    0,    // Space needed to draw item data
    NULL, // Data
    NULL, // Draw Function

    SelectPreviousMenuItem, // Up Action
    SelectNextMenuItem,     // Down Action
    NULL,                   // Left Action
    NULL,                   // Right Action
    MenuGoBack,             // Back Action
    SetRaceCalcStats,       // Forward Action
};

// Start Race - Multi player PC ONLY
FrMenuItem MenuItem_SelectMultiPlayer = {
    TEXT_MULTIPLAYER, // Text label index

    0,                // Space needed to draw item data
    &Menu_Connection, // Data
    NULL,             // Draw Function

    SelectPreviousMenuItem, // Up Action
    SelectNextMenuItem,     // Down Action
    NULL,                   // Left Action
    NULL,                   // Right Action
    MenuGoBack,             // Back Action
    SetRaceMultiPlayer,     // Forward Action
};

// Edit Mode
FrMenuItem MenuItem_EditMode = {
    TEXT_EDITMODE, // Text label index

    MENU_DATA_WIDTH_TEXT, // Space needed to draw item data
    &Menu_EnterName,      // Data
    DrawEditMode,         // Draw Function

    SelectPreviousMenuItem, // Up Action
    SelectNextMenuItem,     // Down Action
    SelectPrevEditMode,     // Left Action
    SelectNextEditMode,     // Right Action
    MenuGoBack,             // Back Action
    SetRaceTrial,           // Forward Action
};

// Load a Replay
FrMenuItem MenuItem_LoadReplay = {
    TEXT_LOAD_REPLAY, // Text label index

    0,    // Space needed to draw item data
    NULL, // Data
    NULL, // Draw Function

    SelectPreviousMenuItem, // Up Action
    SelectNextMenuItem,     // Down Action
    SelectPrevEditMode,     // Left Action
    SelectNextEditMode,     // Right Action
    MenuGoBack,             // Back Action
    SetLoadReplay,          // Forward Action
};

// Create Function
void CreateStartRaceMenu(FrMenuHeader* menuHeader, MENU* menu) {
    // Initialise variables
    gTitleScreenVars.iCurrentPlayer = 0;
    gTitleScreenVars.numberOfPlayers = 1;
    GameSettings.RandomCars = FALSE;
    GameSettings.RandomTrack = FALSE;

    // Add menu items
    menuHeader->AddMenuItem(&MenuItem_SelectSingleRace);
    menuHeader->AddMenuItem(&MenuItem_SelectChampionship);
    menuHeader->AddMenuItem(&MenuItem_SelectTrial);
    menuHeader->AddMenuItem(&MenuItem_SelectPractice);
    menuHeader->AddMenuItem(&MenuItem_SelectTraining);

    if (Version == VERSION_DEV) {
        menuHeader->AddMenuItem(&MenuItem_SelectCalcStats);
        menuHeader->AddMenuItem(&MenuItem_LoadReplay);
    }

    if (FrTrainingCompleted() || Version == VERSION_DEV) {
        menuHeader->AddMenuItem(&MenuItem_SelectClockworkRace);
    }

    if (AllowEditors || Version == VERSION_DEV) {
        menuHeader->AddMenuItem(&MenuItem_EditMode);
    }
}

// Utility

BOOL SetLoadReplay(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    GameSettings.GameType = GAMETYPE_REPLAY;
    g_bTitleScreenRunGame = TRUE;
    return TRUE;
}

BOOL SetRaceChampionship(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {

    GameSettings.GameType = GAMETYPE_CHAMPIONSHIP;
    MenuGoForward(menuHeader, menu, menuItem);
    return TRUE;
}

BOOL SetRaceSingle(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {

    GameSettings.GameType = GAMETYPE_SINGLE;
    GameSettings.RandomCars = gTitleScreenVars.RandomCars;
    GameSettings.RandomTrack = gTitleScreenVars.RandomTrack;
    MenuGoForward(menuHeader, menu, menuItem);
    return TRUE;
}

BOOL SetRaceClockwork(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    if (!FrTrainingCompleted() && Version != VERSION_DEV)
        return FALSE;
    GameSettings.GameType = GAMETYPE_CLOCKWORK;
    GameSettings.RandomTrack = gTitleScreenVars.RandomTrack;
    MenuGoForward(menuHeader, menu, menuItem);
    return TRUE;
}

BOOL SetRaceTrial(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {

    GameSettings.GameType = GAMETYPE_TRIAL;
    MenuGoForward(menuHeader, menu, menuItem);
    return TRUE;
}

BOOL SetRaceBattle(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    GameSettings.GameType = GAMETYPE_NETWORK_BATTLETAG;
    MenuGoForward(menuHeader, menu, menuItem);
    return TRUE;
}

BOOL SetRacePractice(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {

    GameSettings.GameType = GAMETYPE_PRACTICE;
    MenuGoForward(menuHeader, menu, menuItem);
    return TRUE;
}

BOOL SetRaceTraining(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {

    gTrackScreenLevelNum = gTitleScreenVars.iLevelNum = LEVEL_STUNT_ARENA;

    GameSettings.GameType = GAMETYPE_TRAINING;
    MenuGoForward(menuHeader, menu, menuItem);
    return TRUE;
}

BOOL SetRaceCalcStats(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    GameSettings.GameType = GAMETYPE_CALCSTATS;
    g_bTitleScreenRunGame = TRUE;
    MenuGoForward(menuHeader, menu, menuItem);
    return TRUE;
}

BOOL SetRaceMultiPlayer(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    GameSettings.GameType = GAMETYPE_NETWORK_RACE;
    GameSettings.RandomCars = gTitleScreenVars.RandomCars;
    GameSettings.RandomTrack = gTitleScreenVars.RandomTrack;
    MenuGoForward(menuHeader, menu, menuItem);
    return TRUE;
}

BOOL SelectPrevEditMode(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    EditMode--;
    if (EditMode < 0)
        EditMode = EDIT_NUM - 1;
    if (EditMode == EDIT_NUM)
        EditMode = 0;
    return TRUE;
}

BOOL SelectNextEditMode(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    EditMode++;
    if (EditMode < 0)
        EditMode = EDIT_NUM - 1;
    if (EditMode == EDIT_NUM)
        EditMode = 0;
    return TRUE;
}

////////////////////////////////////////////////////////////////
//
// Multi player game type menu
//
////////////////////////////////////////////////////////////////
extern MENU Menu_MultiType = {
    TEXT_GAMETYPE,
    MENU_DEFAULT,        // Menu type
    CreateMultiTypeMenu, // Create menu function
    HandleMultiTypeMenu, // Input handler function
    NULL,                // Menu draw function
    MENU_MULTITYPE_XPOS, // X coord
    MENU_MULTITYPE_YPOS, // Y Coord
};

// Create
void CreateMultiTypeMenu(FrMenuHeader* menuHeader, MENU* pMenu) {
    // Add menu items
    menuHeader->AddMenuItem(TEXT_SINGLERACE);
    menuHeader->AddMenuItem(TEXT_BATTLETAG, MENU_ITEM_INACTIVE);
}

BOOL HandleMultiTypeMenu(FrMenuHeader* menuHeader, DWORD dwInput) {
    switch (dwInput) {
        case MENU_INPUT_UP:
            return SelectPreviousMenuItem(menuHeader, menuHeader->activeMenu, NULL);

        case MENU_INPUT_DOWN:
            return SelectNextMenuItem(menuHeader, menuHeader->activeMenu, NULL);

        case MENU_INPUT_BACK:
            GameSettings.GameType = GAMETYPE_NONE;
            g_SelectRaceModeStateEngine.Return(STATEENGINE_TERMINATED);
            return TRUE;

        case MENU_INPUT_SELECT:
            if (menuHeader->highlightedMenuItem->TextIndex == TEXT_SINGLERACE)
                GameSettings.GameType = GAMETYPE_NETWORK_RACE;

            if (menuHeader->highlightedMenuItem->TextIndex == TEXT_BATTLETAG)
                GameSettings.GameType = GAMETYPE_NETWORK_BATTLETAG;

            g_SelectRaceModeStateEngine.Return(STATEENGINE_COMPLETED);
            return TRUE;
    }

    return FALSE;
}

void SetRaceMultiPlayerTypeBattle(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {}

// back to connection menu
void MenuGoBackCloseSession(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {

    // go back
    MenuGoBack(menuHeader, menu, menuItem);
}

////////////////////////////////////////////////////////////////
//
// DrawEditMode
//
////////////////////////////////////////////////////////////////
void DrawEditMode(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex) {
    FLOAT xPos, yPos;

    xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;
    yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    DrawMenuText(xPos, yPos, MENU_TEXT_RGB_NORMAL, EditMenuText[EditMode], menuHeader->m_ItemDataWidth);
}

CSelectRaceModeStateEngine g_SelectRaceModeStateEngine;

//-----------------------------------------------------------------------------
// Name: Process()
// Desc: Main control function for the state engine
//-----------------------------------------------------------------------------
HRESULT CSelectRaceModeStateEngine::Process() {
    enum {
        SELECTRACEMODE_STATE_BEGIN = STATEENGINE_STATE_BEGIN,
        SELECTRACEMODE_STATE_MAINLOOP,
    };

    switch (m_State) {
        case SELECTRACEMODE_STATE_BEGIN:
            // Initialize state
            GameSettings.GameType = GAMETYPE_NONE;

            // Set the menu and camera settings
            g_pMenuHeader->SetNextMenu(&Menu_MultiType);
            g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_MULTI);

            m_State = SELECTRACEMODE_STATE_MAINLOOP;
            break;

        case SELECTRACEMODE_STATE_MAINLOOP:
            // Nothing to do, as control is in the menus
            break;
    }

    // Handle the menus
    g_pMenuHeader->HandleMenus();

    return S_FALSE;
}
