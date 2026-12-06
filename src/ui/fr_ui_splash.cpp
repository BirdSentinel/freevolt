//-----------------------------------------------------------------------------
// File: fr_ui_splash.cpp
//
// Desc: UI implementation
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "system/fr_system_graphics_device.h"
#include "system/fr_system_timing.h"
#include "ui/fr_ui_text.h"

#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_show_message.h"
#include "ui/fr_ui_splash_screen.h"
#include "ui/fr_ui_top_level_menu.h"

static VOID CreateSplashScreenMenu(FrMenuHeader* menuHeader, MENU* pMenu);
static BOOL HandleSplashScreenMenu(FrMenuHeader* menuHeader, DWORD dwInput);
static VOID DrawSplashScreenMenu(FrMenuHeader* menuHeader, MENU* pMenu);

static BOOL g_bUserHitStart = FALSE;

//-----------------------------------------------------------------------------
// SplashScreen menu
//-----------------------------------------------------------------------------
extern MENU Menu_SplashScreen = {
    TEXT_NONE,
    MENU_DEFAULT | MENU_NOBOX, // Menu type
    CreateSplashScreenMenu,    // Create menu function
    HandleSplashScreenMenu,    // Input handler function
    DrawSplashScreenMenu,      // Menu draw function
    0,                         // X coord
    0,                         // Y Coord
};

// Create Function
VOID CreateSplashScreenMenu(FrMenuHeader* menuHeader, MENU* pMenu) {
    // Reset the time it takes to kick off the demo
    g_fTitleScreenTimer = 0.0f;
    gTitleScreenVars.bAllowDemoToRun = TRUE;

    // Show the Revolt logo
    g_bShowMenuLogo = TRUE;
}

// Menu input handler
BOOL HandleSplashScreenMenu(FrMenuHeader* menuHeader, DWORD dwInput) {
    switch (dwInput) {
        case MENU_INPUT_SELECT:
            if (FALSE == g_bUserHitStart) {
                g_bUserHitStart = TRUE;
                return TRUE;
            }
    }

    return FALSE;
}

//-----------------------------------------------------------------------------
// Name: DrawSplashScreenMenu()
// Desc:
//-----------------------------------------------------------------------------
VOID DrawSplashScreenMenu(FrMenuHeader* menuHeader, MENU* pMenu) {
    DrawNewSpruBox(menuHeader->m_XPos + 320 - 220.0f, menuHeader->m_YPos + 400 - 5.0f, 440.0f, 37.0f);

    DWORD dwAlpha = ((long)(sinf((FLOAT)TIME2MS(TimerCurrent) / 200.0f) * 64.0f + 192.0f)) << 24L;

    BeginTextState();
    g_pFont->DrawText(menuHeader->m_XPos + 320, menuHeader->m_YPos + 400, dwAlpha | MENU_COLOR_WHITE,
                      TEXT_TABLE(TEXT_PRESSSTARTTOPLAY), MENU_FONT_CENTER_X);
}

//-----------------------------------------------------------------------------
// SplashScreen state engine
//-----------------------------------------------------------------------------
CSplashScreenStateEngine g_SplashScreenStateEngine;

//-----------------------------------------------------------------------------
// Name: Process()
// Desc: Main control function for the state engine
//-----------------------------------------------------------------------------
HRESULT CSplashScreenStateEngine::Process() {
    enum {
        SPLASHSCREEN_STATE_BEGIN = STATEENGINE_STATE_BEGIN,
        SPLASHSCREEN_STATE_INITIALMESSAGE,
        SPLASHSCREEN_STATE_ENTER_MAINLOOP,
        SPLASHSCREEN_STATE_MAINLOOP,
        SPLASHSCREEN_STATE_SIGNIN,
        SPLASHSCREEN_STATE_GOTOTOPLEVELMENU,
    };

    switch (m_State) {
        // The SplashScreen was just activated
        case SPLASHSCREEN_STATE_BEGIN:
            // No pending menus are allowing before here
            g_pMenuHeader->ClearMenuHeader();

            // If there's a message waiting to appear, deal with that first
            if (InitialMenuMessage != MENU_MESSAGE_NONE) {
                // Show Bonus Message for a while
                SetBonusMenuMessage();
                InitMenuMessage(5.0f);
                g_pMenuHeader->SetNextMenu(&Menu_InitialMessage);
                m_State = SPLASHSCREEN_STATE_INITIALMESSAGE;
            } else {
                // Display the top level menu
                g_pMenuHeader->SetNextMenu(&Menu_SplashScreen);
                g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_INIT);

                m_State = SPLASHSCREEN_STATE_ENTER_MAINLOOP;
            }
            break;

        // The user is viewing an initial message
        case SPLASHSCREEN_STATE_INITIALMESSAGE:
            // Wait till the user is done with the initial message
            if (g_pMenuHeader->activeMenu)
                break;

            // Then, go back to the first state
            m_State = SPLASHSCREEN_STATE_BEGIN;
            break;

        case SPLASHSCREEN_STATE_ENTER_MAINLOOP:
            // Reset the flag for whether the user has yet to hit the start button
            g_bUserHitStart = FALSE;

            m_State = SPLASHSCREEN_STATE_MAINLOOP;
            break;

        // The user is somewhere within the toplevel menu
        case SPLASHSCREEN_STATE_MAINLOOP:
            // Advance to the menu or to sign in, when the user hits start
            if (g_bUserHitStart) {
                // If the above falls through, don't try to sign in players, but
                // just proceed to the top level menu
                m_State = SPLASHSCREEN_STATE_GOTOTOPLEVELMENU;
            }
            break;

        case SPLASHSCREEN_STATE_GOTOTOPLEVELMENU:
            g_bShowMenuLogo = FALSE;
            gTitleScreenVars.bAllowDemoToRun = FALSE;

            // Set the next state to be the mainloop, in case we return
            // from the top level menu
            m_State = SPLASHSCREEN_STATE_ENTER_MAINLOOP;

            // Advance to the top level menu
            g_pActiveStateEngine->Call(&g_TopLevelMenuStateEngine);
            g_pActiveStateEngine->Process();
            return S_FALSE;
    }

    // Handle the menus
    g_pMenuHeader->HandleMenus();

    return S_FALSE;
}

void InitMenuMessage(FLOAT timeOut) {
    int iChar, sWidth;
    WCHAR c;

    InitialMenuMessageTimer = ZERO;
    InitialMenuMessageMaxTime = timeOut;

    // Count the lines and get max width
    iChar = 0;
    sWidth = 0;
    InitialMenuMessageWidth = 0;
    InitialMenuMessageCount = 0;
    InitialMenuMessageLines[0] = &InitialMenuMessageString[0];

    while ((c = InitialMenuMessageString[iChar++]) != L'\0') {
        sWidth++;

        // New line
        if (c == L'\n') {
            // Count lines and store pointer to start of line
            InitialMenuMessageCount++;
            InitialMenuMessageString[iChar - 1] = L'\0';
            InitialMenuMessageLines[InitialMenuMessageCount] = &InitialMenuMessageString[iChar];

            // Store max width
            if (sWidth > InitialMenuMessageWidth)
                InitialMenuMessageWidth = sWidth;

            sWidth = 0;
            continue;
        }
    }
}
void SetBonusMenuMessage() {
    // Build the message string
    switch (InitialMenuMessage) {
        case MENU_MESSAGE_NEWCARS:
            swprintf(InitialMenuMessageString, TEXT_TABLE(TEXT_BONUS_NEWCARS));
            break;

        case MENU_MESSAGE_REVERSE:
            swprintf(InitialMenuMessageString, TEXT_TABLE(TEXT_BONUS_REVERSE),
                     TEXT_TABLE(TEXT_BRONZE_CUP + CupTable.CupType - 1));
            break;

        case MENU_MESSAGE_MIRROR:
            swprintf(InitialMenuMessageString, TEXT_TABLE(TEXT_BONUS_MIRROR),
                     TEXT_TABLE(TEXT_BRONZE_CUP + CupTable.CupType - 1));
            break;

        case MENU_MESSAGE_REVMIR:
            swprintf(InitialMenuMessageString, TEXT_TABLE(TEXT_BONUS_REVMIR),
                     TEXT_TABLE(TEXT_BRONZE_CUP + CupTable.CupType - 1));
            break;

        case MENU_MESSAGE_COCKWORK:
            swprintf(InitialMenuMessageString, TEXT_TABLE(TEXT_BONUS_COCKWORK));
            break;
    }
}
