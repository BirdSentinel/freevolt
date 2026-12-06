//-----------------------------------------------------------------------------
// File: fr_ui_race_difficulty.cpp
//
// Desc: UI implementation
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "ui/fr_ui_menu_draw.h"                    // DrawSpruBox
#include "system/fr_system_globals.h"              // TimeStep
#include "ui/fr_ui_text.h"                         // BeginTextState
#include "render/fr_render_hud.h"                  // SpeedUnits
#include "system/fr_system_configuration_reader.h" // WriteAllCarInfo
#include "level/fr_level_loader.h"                 // GAMETYPE

// re-volt specific
#include "ui/fr_ui_menu_text.h" // re-volt strings

// temporary includes?
#include "race/fr_race_players.h" // for ui_TitleScreen.h to work
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_race_difficulty.h"
#include "ui/fr_ui_confirm.h"
#include "ui/fr_ui_enter_name.h"

#define MENU_GAMEDIFFICULTY_XPOS 100
#define MENU_GAMEDIFFICULTY_YPOS 150

static void CreateGameDifficultyMenu(FrMenuHeader* menuHeader, MENU* menu);
static BOOL HandleGameDifficultyMenu(FrMenuHeader* menuHeader, DWORD dwInput);
static void DrawPlayDifficulty(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem, int itemIndex);

////////////////////////////////////////////////////////////////
//
// Game Difficulty
//
////////////////////////////////////////////////////////////////
extern MENU Menu_GameDifficulty = {
    TEXT_MODE,
    MENU_DEFAULT | MENU_CENTRE_X, // Menu type
    CreateGameDifficultyMenu,     // Create menu function
    HandleGameDifficultyMenu,     // Input handler function
    NULL,                         // Menu draw function
    MENU_GAMEDIFFICULTY_XPOS,     // X coord
    MENU_GAMEDIFFICULTY_YPOS,     // Y Coord
};

FrMenuItem MenuItem_Sim = {
    TEXT_MODE_SIMULATION, // Text label index
    0,                    // Space needed to draw item data
    NULL,                 // Data
    DrawPlayDifficulty,   // Draw Function
};
FrMenuItem MenuItem_Arc = {
    TEXT_MODE_ARCADE,   // Text label index
    0,                  // Space needed to draw item data
    NULL,               // Data
    DrawPlayDifficulty, // Draw Function
};
FrMenuItem MenuItem_Con = {
    TEXT_MODE_CONSOLE,  // Text label index
    0,                  // Space needed to draw item data
    NULL,               // Data
    DrawPlayDifficulty, // Draw Function
};
FrMenuItem MenuItem_Kids = {
    TEXT_MODE_KIDS,     // Text label index
    0,                  // Space needed to draw item data
    NULL,               // Data
    DrawPlayDifficulty, // Draw Function
};

void CreateGameDifficultyMenu(FrMenuHeader* menuHeader, MENU* menu) {
    Menu_GameDifficulty.CurrentItemIndex = gTitleScreenVars.playMode;

    menuHeader->AddMenuItem(&MenuItem_Sim);
    menuHeader->AddMenuItem(&MenuItem_Arc);
    menuHeader->AddMenuItem(&MenuItem_Con);

    if (GameSettings.GameType != GAMETYPE_NETWORK_BATTLETAG) {
        menuHeader->AddMenuItem(&MenuItem_Kids);
    } else {
        if (gTitleScreenVars.playMode == MODE_KIDS) {
            Menu_GameDifficulty.CurrentItemIndex = MODE_CONSOLE;
        }
    }
}

BOOL HandleGameDifficultyMenu(FrMenuHeader* menuHeader, DWORD dwInput) {
    switch (dwInput) {
        case MENU_INPUT_UP:
            return SelectPreviousMenuItem(menuHeader, menuHeader->activeMenu, NULL);

        case MENU_INPUT_DOWN:
            return SelectNextMenuItem(menuHeader, menuHeader->activeMenu, NULL);

        case MENU_INPUT_BACK:
            g_SelectDifficultyStateEngine.Return(STATEENGINE_TERMINATED);
            return TRUE;

        case MENU_INPUT_SELECT:
            gTitleScreenVars.playMode = Menu_GameDifficulty.CurrentItemIndex;
            g_SelectDifficultyStateEngine.Return(STATEENGINE_COMPLETED);
            return TRUE;
    }

    return FALSE;
}

////////////////////////////////////////////////////////////////
//
// Draw Play Difficulty
//
////////////////////////////////////////////////////////////////
void DrawPlayDifficulty(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex) {
    gTitleScreenVars.playMode = pMenu->CurrentItemIndex;
    swprintf(MenuBuffer, TEXT_TABLE(TEXT_SIMULATION_HELPSTRING + gTitleScreenVars.playMode));

    FLOAT fTextWidth = g_pFont->GetTextWidth(MenuBuffer);

    FLOAT xPos = (640.0f - fTextWidth) / 2;
    FLOAT yPos = menuHeader->m_YPos + 150;

    DrawNewSpruBox(gMenuWidthScale * (xPos - MENU_LEFT_PAD), gMenuHeightScale * (yPos - MENU_TOP_PAD),
                   gMenuWidthScale * (fTextWidth + MENU_LEFT_PAD + MENU_RIGHT_PAD),
                   gMenuHeightScale * (MENU_TEXT_HEIGHT + MENU_TOP_PAD + MENU_BOTTOM_PAD));

    BeginTextState();
    DrawMenuText(xPos, yPos, MENU_TEXT_RGB_CHOICE, MenuBuffer);
}

CSelectDifficultyStateEngine g_SelectDifficultyStateEngine;

//-----------------------------------------------------------------------------
// Name: Process()
// Desc: Main control function for the state engine
//-----------------------------------------------------------------------------
HRESULT CSelectDifficultyStateEngine::Process() {
    enum {
        RACEDIFFICULTY_STATE_BEGIN = STATEENGINE_STATE_BEGIN,
        RACEDIFFICULTY_STATE_MAINLOOP,
    };

    switch (m_State) {
        case RACEDIFFICULTY_STATE_BEGIN:
            g_pMenuHeader->SetNextMenu(&Menu_GameDifficulty);

            m_State = RACEDIFFICULTY_STATE_MAINLOOP;
            break;

        case RACEDIFFICULTY_STATE_MAINLOOP:
            // Nothing to do, as control is in the menus
            break;
    }

    // Handle the menus
    g_pMenuHeader->HandleMenus();

    return S_FALSE;
}
