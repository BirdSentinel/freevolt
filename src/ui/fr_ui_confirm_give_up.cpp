//-----------------------------------------------------------------------------
// File: fr_ui_confirm_give_up.cpp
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
#include "ui/fr_ui_text.h"            // BeginTextState

// re-volt specific
#include "ui/fr_ui_menu_text.h" // re-volt strings

// temporary includes?
#include "race/fr_race_players.h" // for ui_TitleScreen.h to work
#include "ui/fr_ui_title_screen.h"

bool gConfirmGiveup = FALSE;

void CreateConfirmGiveupMenu(FrMenuHeader* menuHeader, MENU* menu);
BOOL SetGiveup(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
BOOL UnsetGiveup(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
BOOL GiveupGoForward(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);

static void DrawConfirmGiveup(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem, int itemIndex);

////////////////////////////////////////////////////////////////
//
// Confirm give up try
//
////////////////////////////////////////////////////////////////
extern MENU Menu_ConfirmGiveup = {
    TEXT_GIVEUP_CHAMP,
    MENU_DEFAULT | MENU_CENTRE_X | MENU_CENTRE_Y, // Menu type
    CreateConfirmGiveupMenu,                      // Create menu function
    NULL,                                         // Input handler function
    NULL,                                         // Menu draw function
    0,                                            // X coord
    0,                                            // Y Coord
};

// Menu item
FrMenuItem MenuItem_ConfirmGiveup = {
    TEXT_NONE, // Text label index

    MENU_TEXT_WIDTH * 22, // Space needed to draw item data
    NULL,                 // Data

    DrawConfirmGiveup, // Draw Function

    NULL,            // Up Action
    NULL,            // Down Action
    SetGiveup,       // Left Action
    UnsetGiveup,     // Right Action
    MenuGoBack,      // Back Action
    GiveupGoForward, // Forward Action
};

// Create
void CreateConfirmGiveupMenu(FrMenuHeader* menuHeader, MENU* menu) {
    menuHeader->activeMenu->dwFlags |= MENU_NOBOX;
    gConfirmGiveup = FALSE;
    menuHeader->AddMenuItem(&MenuItem_ConfirmGiveup);
}

// utility
BOOL SetGiveup(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    gConfirmGiveup = TRUE;
    return TRUE;
}

BOOL UnsetGiveup(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    gConfirmGiveup = FALSE;
    return TRUE;
}

BOOL GiveupGoForward(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    if (gConfirmGiveup) {
        Players[0].RaceFinishPos = CRAZY_FINISH_POS;
        ChampionshipEndMode = CHAMPIONSHIP_END_GAVEUP;
        MenuGoForward(menuHeader, menu, menuItem);
    } else {
        MenuGoBack(menuHeader, menu, menuItem);
    }
    return TRUE;
}

////////////////////////////////////////////////////////////////
//
// Draw Confirm Giveup
//
////////////////////////////////////////////////////////////////
void DrawConfirmGiveup(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex) {
    if (CupTable.TriesLeft == 1)
        swprintf(MenuBuffer, TEXT_TABLE(TEXT_CONFIRM_GIVEUP_YOUHAVE_1_TRYLEFT));
    else
        swprintf(MenuBuffer, TEXT_TABLE(TEXT_CONFIRM_GIVEUP_YOUHAVE_N_TRIESLEFT), CupTable.TriesLeft);

    const float centre = menuHeader->m_XPos + menuHeader->m_XSize * .5f;
    const float top = menuHeader->m_YPos - 48.0f;
    DrawNewSpruBox(centre - 240.0f, top, 480.0f, 132.0f);
    BeginTextState();
    const float oldX = g_pFont->m_fXScaleFactor, oldY = g_pFont->m_fYScaleFactor;
    g_pFont->SetScaleFactors(1.0f, 1.0f);
    g_pFont->DrawText(centre, top + 18, MENU_TEXT_RGB_NORMAL, MenuBuffer,
                      MENU_FONT_CENTER_X | MENU_FONT_TRUNCATED, 440);
    g_pFont->DrawText(centre, top + 48, MENU_TEXT_RGB_HILITE, TEXT_TABLE(TEXT_ARE_YOU_SURE),
                      MENU_FONT_CENTER_X | MENU_FONT_TRUNCATED, 440);
    // Separate the choices by their measured engine glyph widths, not PC cells.
    const float yesWidth = g_pFont->GetTextWidth(TEXT_TABLE(TEXT_YES));
    const float noWidth = g_pFont->GetTextWidth(TEXT_TABLE(TEXT_NO));
    const float left = centre - (yesWidth + 40.0f + noWidth) * .5f;
    g_pFont->DrawText(left, top + 88, gConfirmGiveup ? MENU_TEXT_RGB_CHOICE : MENU_TEXT_RGB_NOTCHOICE,
                      TEXT_TABLE(TEXT_YES));
    g_pFont->DrawText(left + yesWidth + 40.0f, top + 88,
                      gConfirmGiveup ? MENU_TEXT_RGB_NOTCHOICE : MENU_TEXT_RGB_CHOICE, TEXT_TABLE(TEXT_NO));
    g_pFont->SetScaleFactors(oldX, oldY);
}