//-----------------------------------------------------------------------------
// File: fr_ui_progress_table.cpp
//
// Desc: UI implementation
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------

#include "system/fr_system_content.h"
#include "system/fr_system_engine.h"
#include "ui/fr_ui_menu.h"            // MENU_DEFAULT
#include "ui/fr_ui_menu_draw.h"       // DrawSpruBox
#include "system/fr_system_globals.h" // TimeStep
#include "ui/fr_ui_text.h"            // BeginTextState
#include "render/fr_render_hud.h"     // DrawPanelSprite

// re-volt specific
#include "ui/fr_ui_menu_text.h" // re-volt strings

// temporary includes?
#include "race/fr_race_players.h" // for ui_TitleScreen.h to work
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_progress_table.h"

extern void FrPreviewStuntArena(long level);
extern long FrStuntPreviewFound, FrStuntPreviewTotal;
static long arenaFound = 0, arenaTotal = 0;

static VOID CreateProgressTableMenu(FrMenuHeader* menuHeader, MENU* pMenu);
static BOOL HandleProgressTableMenu(FrMenuHeader* menuHeader, DWORD dwInput);
static VOID DrawProgressTable(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem, int itemIndex);

#define MENU_PROGRESSTABLE_XPOS 0
#define MENU_PROGRESSTABLE_YPOS 0

////////////////////////////////////////////////////////////////
//
// Progress Table
//
////////////////////////////////////////////////////////////////
extern MENU Menu_ProgressTable = {
    TEXT_PROGRESSTABLE,
    MENU_DEFAULT | MENU_CENTRE_X, // Menu type
    CreateProgressTableMenu,      // Create menu function
    HandleProgressTableMenu,      // Menu input handler
    NULL,                         // Menu draw function
    MENU_PROGRESSTABLE_XPOS,      // X coord
    MENU_PROGRESSTABLE_YPOS,      // Y Coord
};

// ProgressTable - dummy menu item
FrMenuItem MenuItem_ProgressTableDummy = {
    TEXT_NONE,         // Text label index
    640,               // Space needed to draw item data
    NULL,              // Data (Menu to set up game and then run it)
    DrawProgressTable, // Draw Function
};

// Create
void CreateProgressTableMenu(FrMenuHeader* menuHeader, MENU* pMenu) {
    FrPreviewStuntArena(LEVEL_STUNT_ARENA);
    arenaFound = FrStuntPreviewFound;
    arenaTotal = FrStuntPreviewTotal;
    menuHeader->AddMenuItem(&MenuItem_ProgressTableDummy);
    menuHeader->activeMenu->dwFlags |= MENU_NOBOX;
}

BOOL HandleProgressTableMenu(FrMenuHeader* menuHeader, DWORD dwInput) {
    switch (dwInput) {
        case MENU_INPUT_BACK:
            g_ProgressTableStateEngine.Return(STATEENGINE_TERMINATED);
            return TRUE;
    }

    return FALSE;
}

/////////////////////////////////////////////////////////////////////
//
// Draw ProgressTable
//
/////////////////////////////////////////////////////////////////////

void DrawProgressTable(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex) {
    // Use the current dialog frame and font, with a compact grid that fits all
    // stock cup tracks without overlapping the footer or controller hints.
    const float x = menuHeader->m_XPos + 40, y = menuHeader->m_YPos + 108;
    DrawNewSpruBox(x, y, 560, 294);
    DrawNewSpruBox(x, y + 302, 560, 28);
    BeginTextState();
    auto text = [](float tx, float ty, long color, const WCHAR* value) {
        DumpTextReal(tx, ty, 7, 12, color, const_cast<WCHAR*>(value));
    };
    const float columns[] = {238, 308, 378, 448, 518};
    text(x + 12, y + 8, MENU_COLOR_CYAN, L"Tracks / Cups");
    text(x + 330, y + 8, MENU_COLOR_CYAN, L"Time trial");
    const WCHAR* headings[] = {L"Won race", L"Normal", L"Reverse", L"Mirror", L"Stars"};
    for (int column = 0; column < 5; ++column)
        text(x + columns[column] - 24, y + 23, MENU_COLOR_CYAN, headings[column]);
    auto mark = [&](float mx, float my, long completed) {
        text(mx - (completed ? 8 : 0), my,
             completed ? MENU_COLOR_CYAN : MENU_COLOR_GRAY, completed ? L"Yes" : L"-");
    };
    long cup = -1;
    float row = y + 43;
    // Rooftops is stored after the PC IDs, but displayed with the Silver tracks.
    const long tracks[] = {LEVEL_NEIGHBOURHOOD1, LEVEL_SUPERMARKET2, LEVEL_MUSEUM2, LEVEL_GARDEN1,
        LEVEL_ROOFTOPS, LEVEL_TOYWORLD1, LEVEL_GHOSTTOWN1, LEVEL_TOYWORLD2, LEVEL_NEIGHBOURHOOD2,
        LEVEL_CRUISE1, LEVEL_MUSEUM1, LEVEL_SUPERMARKET1, LEVEL_GHOSTTOWN2, LEVEL_CRUISE2};
    const float rowHeight = FrIsProgressTrack(LEVEL_ROOFTOPS) ? 13.f : 14.f;
    for (long i : tracks) {
        if (!FrIsProgressTrack(i)) continue;
        const LEVELINFO* level = GetLevelInfo(i);
        if (level->LevelClass != cup) {
            cup = level->LevelClass;
            text(x + 12, row, MENU_COLOR_CYAN, TEXT_TABLE(TEXT_COMPETE_CUP_DEFAULT + cup));
            mark(x + 190, row, IsCupCompleted(cup));
            row += rowHeight;
        }
        text(x + 20, row, MENU_COLOR_WHITE, level->strName);
        const long completed[] = {IsSecretWonSingleRace(i), IsSecretBeatTimeTrial(i),
            IsSecretBeatTimeTrialReverse(i), IsSecretBeatTimeTrialMirror(i),
            IsSecretFoundPractiseStars(i)};
        for (int column = 0; column < 5; ++column)
            mark(x + columns[column], row, completed[column]);
        row += rowHeight;
    }
    text(x + 12, y + 310, MENU_COLOR_CYAN, L"Stunt Arena - Stars collected:");
    WCHAR stars[64];
    swprintf_s(stars, L"%ld / %ld", arenaFound, arenaTotal);
    text(x + 420, y + 310, MENU_COLOR_WHITE, stars);
}

CProgressTableStateEngine g_ProgressTableStateEngine;

//-----------------------------------------------------------------------------
// Name: Process()
// Desc: Main control function for the state engine
//-----------------------------------------------------------------------------
HRESULT CProgressTableStateEngine::Process() {
    enum {
        PROGRESSTABLE_STATE_BEGIN = STATEENGINE_STATE_BEGIN,
        PROGRESSTABLE_STATE_MAINLOOP,
    };

    switch (m_State) {
        case PROGRESSTABLE_STATE_BEGIN:
            if (!FrStockContentComplete) { Return(STATEENGINE_TERMINATED); return S_FALSE; }
            g_pMenuHeader->SetNextMenu(&Menu_ProgressTable);
            g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_TROPHYALL);

            m_State = PROGRESSTABLE_STATE_MAINLOOP;
            break;

        case PROGRESSTABLE_STATE_MAINLOOP:
            // Nothing to do, as control is in menu code
            break;
    }

    // Handle active menus
    g_pMenuHeader->HandleMenus();

    return S_FALSE;
}
