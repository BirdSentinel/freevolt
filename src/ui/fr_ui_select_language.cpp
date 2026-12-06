//-----------------------------------------------------------------------------
// File: fr_ui_select_language.cpp
//
// Desc:
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "system/fr_system_settings.h"
#include "ui/fr_ui_text.h"
#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_select_language.h"

static BOOL HandleLanguageMenu(FrMenuHeader* menuHeader, DWORD input);
static VOID DrawLanguageMenu(FrMenuHeader* menuHeader, MENU* pMenu);

//-----------------------------------------------------------------------------
// Language choice menu
//-----------------------------------------------------------------------------
extern MENU Menu_Language = {
    TEXT_LANGUAGE,
    MENU_DEFAULT | MENU_CENTRE_X | MENU_CENTRE_Y | MENU_NOBOX, // Menu type
    NULL,                                                      // Create menu function
    HandleLanguageMenu,                                        // Input handler function
    DrawLanguageMenu,                                          // Menu draw function
    0,                                                         // X coord
    0,                                                         // Y Coord
};

// Menu input handler
BOOL HandleLanguageMenu(FrMenuHeader* menuHeader, DWORD dwInput) {
    switch (dwInput) {
        case MENU_INPUT_UP:
            if (gTitleScreenVars.Language > 0)
                gTitleScreenVars.Language--;
            else
                gTitleScreenVars.Language = NUM_LANGUAGES - 1;
            return TRUE;

        case MENU_INPUT_DOWN:
            if (gTitleScreenVars.Language < NUM_LANGUAGES - 1)
                gTitleScreenVars.Language++;
            else
                gTitleScreenVars.Language = 0;
            return TRUE;

        case MENU_INPUT_BACK:
            menuHeader->m_strTitle = NULL;
            g_SelectLanguageStateEngine.Return(STATEENGINE_TERMINATED);
            return TRUE;

        case MENU_INPUT_SELECT:
            LANG_LoadStrings((LANGUAGE)gTitleScreenVars.Language);
            menuHeader->m_strTitle = NULL;
            g_SelectLanguageStateEngine.Return(STATEENGINE_COMPLETED);
            return TRUE;
    }

    return FALSE;
}

//-----------------------------------------------------------------------------
// Name: DrawLanguageMenu()
// Desc:
//-----------------------------------------------------------------------------
VOID DrawLanguageMenu(FrMenuHeader* menuHeader, MENU* pMenu) {
    FLOAT x = menuHeader->m_XPos - (MENU_TEXT_WIDTH * 4);
    FLOAT y = menuHeader->m_YPos - (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * 2;

    DrawNewSpruBox((x - 26.0f), (y - 22.0f), (MENU_TEXT_WIDTH * 8 + 52.0f),
                   ((MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * NUM_LANGUAGES + 48.0f));

    BeginTextState();

    for (long i = 0; i < NUM_LANGUAGES; i++) {
        DWORD color = (i == (signed)gTitleScreenVars.Language) ? MENU_TEXT_RGB_HILITE : MENU_TEXT_RGB_NORMAL;
        DrawMenuText(x, y + i * (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP), color, g_strLanguageNames[i]);
    }
}

CSelectLanguageStateEngine g_SelectLanguageStateEngine;

//-----------------------------------------------------------------------------
// Name: Process()
// Desc: Main control function for the state engine
//-----------------------------------------------------------------------------
HRESULT CSelectLanguageStateEngine::Process() {
    enum {
        SELECTLANGUAGE_STATE_BEGIN = STATEENGINE_STATE_BEGIN,
        SELECTLANGUAGE_STATE_MAINLOOP,
    };

    switch (m_State) {
        case SELECTLANGUAGE_STATE_BEGIN:
            // Initialize state
            GameSettings.GameType = GAMETYPE_NONE; // I don't think this is supposed to be here.  (It's
                                                   // handled elsewhere.)  Should verify.

            // Set the menu and camera settings
            g_pMenuHeader->SetNextMenu(&Menu_Language);
            g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_INIT);

            m_State = SELECTLANGUAGE_STATE_MAINLOOP;
            break;

        case SELECTLANGUAGE_STATE_MAINLOOP:
            // Nothing to do, as control is in the menus
            break;
    }

    // Handle the menus
    g_pMenuHeader->HandleMenus();

    return S_FALSE;
}
