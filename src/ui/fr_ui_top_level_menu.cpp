#include "system/fr_system_content.h"
#include "race/fr_custom_championship.h"
#include "race/fr_replay_archive.h"
#include "race/fr_race_split_screen.h"
//-----------------------------------------------------------------------------
// File: fr_ui_top_level_menu.cpp
//
// Desc: UI implementation
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "network/fr_network_session.h"
#include "system/fr_system_graphics_device.h"
#include "level/fr_level_loader.h"
#include "ui/fr_ui_text.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_top_level_menu.h"
#include "ui/fr_ui_progress_table.h"
#include "ui/fr_ui_single_player_game.h"
#ifndef FREEVOLT_OFFLINE
#include "ui/fr_ui_live_sign_on.h"
#endif
#include "ui/fr_ui_race_difficulty.h"
#ifndef FREEVOLT_OFFLINE
#include "ui/fr_ui_select_connection.h"
#endif
#include "ui/fr_ui_confirm.h"
#ifndef FREEVOLT_OFFLINE
#include "ui/fr_ui_play_live.h"
#endif
#ifndef FREEVOLT_OFFLINE
#include "ui/fr_ui_system_link.h"
#endif
#include "ui/fr_ui_options.h"
#include "ui/fr_ui_show_message.h"
#include "platform/fr_platform_sdl_platform.h"
#include "ui/fr_ui_select_race_mode.h"
#include "ui/fr_ui_select_language.h"
#ifndef FREEVOLT_OFFLINE
#include "network/fr_network_downloads.h"
#endif
#ifndef FREEVOLT_OFFLINE
#include "system/fr_system_validation.h"
#endif
#ifndef FREEVOLT_OFFLINE
#include "network/fr_network_service_compat.h"
#endif

#define MENU_TOPLEVEL_XPOS 0
#define MENU_TOPLEVEL_YPOS 0

void CreateTopLevelMenu(FrMenuHeader* menuHeader, MENU* pMenu);
BOOL HandleTopLevelMenu(FrMenuHeader* menuHeader, DWORD dwInput);

//-----------------------------------------------------------------------------
// Top-level front end menu
//-----------------------------------------------------------------------------
extern MENU Menu_TopLevel = {
    TEXT_REVOLT,
    MENU_DEFAULT | MENU_CENTRE_X | MENU_CENTRE_Y, // Menu type
    CreateTopLevelMenu,                           // Create menu function
    HandleTopLevelMenu,                           // Menu input handler
    NULL,                                         // Menu draw function
    MENU_TOPLEVEL_XPOS,                           // X coord
    MENU_TOPLEVEL_YPOS,                           // Y Coord
};

#ifndef FREEVOLT_OFFLINE
void DrawTextWithReceivedInviteIcon(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem,
                                    int itemIndex) {
    NET_PLAYER* playerPointer = (NET_PLAYER*)menuItem->Data;
    FLOAT fX = menuHeader->m_XPos;
    FLOAT fY = menuHeader->m_YPos + MENU_TEXT_HEIGHT * itemIndex;

    long col = MENU_TEXT_RGB_NORMAL;
    if (menuHeader->highlightedMenuItem == menuItem) {
        col = MENU_TEXT_RGB_HILITE;
    }
    if (!(menuItem->ActiveFlags & MENU_ITEM_ACTIVE)) {
        if (menuHeader->highlightedMenuItem == menuItem)
            col = MENU_TEXT_RGB_MIDLITE;
        else
            col = MENU_TEXT_RGB_LOLITE;
    }

    // DrawMenuText( fX, fY, col, TEXT_TABLE( pMenuItem->TextIndex ), pMenuHeader->m_ItemTextWidth );
    FLOAT fTextWidth = g_pFont->GetTextWidth(TEXT_TABLE(menuItem->TextIndex));
    //$HACK: We're always telling the online APIs the user signed in on controller 0.
    if (IsLoggedIn(0)) {
        if (XOnlineGetNotification(0, XONLINE_NOTIFICATION_GAME_INVITE)) {
            DrawScreenSpaceQuad(fX + fTextWidth + 5.0f, fY - 2.0f, g_pGameInviteReceivedTexture);
        } else if (XOnlineGetNotification(0, XONLINE_NOTIFICATION_FRIEND_REQUEST)) {
            DrawScreenSpaceQuad(fX + fTextWidth + 5.0f, fY - 2.0f, g_pFriendReqReceivedTexture);
        }
    }
}

static FrMenuItem MenuItem_PlayLiveWithInviteIcon = {
    TEXT_PLAYLIVE,
    40.0f,
    NULL,
    DrawTextWithReceivedInviteIcon,
};

#endif
// Create Function
static FrMenuItem* replayMenuItem = nullptr;
void CreateTopLevelMenu(FrMenuHeader* menuHeader, MENU* pMenu) {
    // Re-enable auto demo running
    gTitleScreenVars.bAllowDemoToRun = TRUE;

    // disable online actions when returning from playlive menu
    gTitleScreenVars.bUseXOnline = false;

    // Show the Revolt logo
    //  g_bShowMenuLogo = TRUE;

    // add menu items
    menuHeader->AddMenuItem(TEXT_SINGLEPLAYER);
    menuHeader->AddMenuItem(TEXT_MULTIPLAYER);
#ifndef FREEVOLT_OFFLINE
    menuHeader->AddMenuItem(TEXT_MULTIPLAYER, MENU_ITEM_INACTIVE);
    menuHeader->AddMenuItem(TEXT_SYSTEMLINK);

    // pMenuHeader->AddMenuItem( TEXT_PLAYLIVE ); //$HEY: Don't move this to the top of the list!  Games
    // aren't going to do that, as it isn't very logical.  The UI specs should be updated.
    menuHeader->AddMenuItem(&MenuItem_PlayLiveWithInviteIcon);
#endif
    menuHeader->AddMenuItem(TEXT_OPTIONS);
    menuHeader->AddMenuItem(L"Extras");
    replayMenuItem = menuHeader->menuItems[menuHeader->menuItemCount - 1];
    menuHeader->AddMenuItem(TEXT_QUIT);

    //    // Add in temporary items to help localize languages and also to create
    //    // new user accounts
    // #if defined( USE_HARDCODED_TEXT )
    //    pMenuHeader->AddMenuItem( TEXT_LANGUAGE, MENU_ITEM_INACTIVE );
    // #else
    //    pMenuHeader->AddMenuItem( TEXT_LANGUAGE );
    // #endif

#ifndef FREEVOLT_OFFLINE
    // Separate the legacy sign-in actions from the main menu.
    menuHeader->AddMenuItem(TEXT_NONE, MENU_ITEM_INACTIVE);
    if (FALSE == g_LiveSignInStateEngine.PlayersSignedIn())
        menuHeader->AddMenuItem(TEXT_SIGNIN);
    else
        menuHeader->AddMenuItem(TEXT_SIGNOUT);
#endif

    ////$BUGBUG: This #ifdef is a temp addition for May02_TechBeta (and possibly future beta releases).
    //// Eventually, we shouldn't need to allow access to the OnlineDash from in-game.
    // #ifdef SHIPPING
    //     // Add a top-level menu item to get to the OnlineDash
    //     pMenuHeader->AddMenuItem( TEXT_ONLINEDASHBOARD );
    // #endif

    GameSettings.MultiType = MULTITYPE_NONE;

    // Fudge to reset the loading message because we don't want it at the start

    // Reset the time it takes to kick off the demo
    g_fTitleScreenTimer = 0.0f;
}

BOOL g_bQuit = FALSE; // $MD: yet another menu / state machine communication global

BOOL HandleTopLevelMenu(FrMenuHeader* menuHeader, DWORD dwInput) {
    switch (dwInput) {
        case MENU_INPUT_UP:
            return SelectPreviousMenuItem(menuHeader, menuHeader->activeMenu, NULL);

        case MENU_INPUT_DOWN:
            return SelectNextMenuItem(menuHeader, menuHeader->activeMenu, NULL);

        case MENU_INPUT_BACK:
            if (NULL != g_pActiveStateEngine->GetParent()) {
                g_TopLevelMenuStateEngine.Return(STATEENGINE_TERMINATED);
                return TRUE;
            }
            break;

        case MENU_INPUT_SELECT:
            if (menuHeader->highlightedMenuItem == replayMenuItem) { FrOpenExtras(menuHeader); return TRUE; }
            if (menuHeader->menuItems[menuHeader->activeMenu->CurrentItemIndex]->TextIndex ==
                TEXT_MULTIPLAYER) {
                FrOpenMultiplayerMenu();
                return TRUE;
            }
            switch (menuHeader->menuItems[menuHeader->activeMenu->CurrentItemIndex]->TextIndex) {
                case TEXT_REPLAY:
                    FrReplayOpenBrowser();
                    return TRUE;
#ifndef FREEVOLT_OFFLINE
                case TEXT_PLAYLIVE:
                    // Init variables
                    //                  g_bShowMenuLogo = FALSE;
                    gTitleScreenVars.bAllowDemoToRun = FALSE;
                    gTitleScreenVars.bUseXOnline = true;
                    g_pActiveStateEngine->Call(&g_PlayLiveStateEngine);
                    return TRUE;

#endif
                case TEXT_SINGLEPLAYER:
                    // Initialise variables
                    //                  g_bShowMenuLogo = FALSE;
                    gTitleScreenVars.bAllowDemoToRun = FALSE;
                    GameSettings.GameType = GAMETYPE_SINGLE;
                    GameSettings.RandomCars = gTitleScreenVars.RandomCars;
                    GameSettings.RandomTrack = gTitleScreenVars.RandomTrack;
                    gTitleScreenVars.iCurrentPlayer = 0;
                    gTitleScreenVars.numberOfPlayers = 1;

                    g_pActiveStateEngine->Call(&g_SinglePlayerGameStateEngine);
                    return TRUE;

#ifndef FREEVOLT_OFFLINE
                case TEXT_MULTIPLAYER:
                    // Initialise variables
                    //                  g_bShowMenuLogo = FALSE;
                    gTitleScreenVars.bAllowDemoToRun = FALSE;
                    GameSettings.GameType =
                        GAMETYPE_NETWORK_RACE; //$BUG: Is this right?  Recall that "TEXT_MULTIPLAYER"
                                               // indicates split-screen mode.
                    GameSettings.RandomCars = gTitleScreenVars.RandomCars;
                    GameSettings.RandomTrack = gTitleScreenVars.RandomTrack;
                    gTitleScreenVars.iCurrentPlayer = 0;
                    gTitleScreenVars.numberOfPlayers = 1;
                    gTitleScreenVars.bUseXOnline = false;

                    menuHeader->SetNextMenu(&Menu_Connection);
                    return TRUE;

                case TEXT_SYSTEMLINK:
                    // Init variables
                    //                  g_bShowMenuLogo = FALSE;
                    gTitleScreenVars.bAllowDemoToRun = FALSE;
                    gTitleScreenVars.bUseXOnline = false;

                    g_pActiveStateEngine->Call(&g_SystemLinkStateEngine);
                    return TRUE;

#endif
                case TEXT_OPTIONS:
                    //                  g_bShowMenuLogo = FALSE;
                    g_pActiveStateEngine->Call(&g_OptionsStateEngine);
                    return TRUE;

                // Temporary language option for localizing strings
                case TEXT_LANGUAGE:
                    //                  g_bShowMenuLogo = FALSE;
                    g_pActiveStateEngine->Call(&g_SelectLanguageStateEngine);
                    return TRUE;

                    // Temporary language option for signing on/off
#ifndef FREEVOLT_OFFLINE
                case TEXT_SIGNIN:
                    //                  g_bShowMenuLogo = FALSE;
                    // Call the Live Sign In state engine
                    gTitleScreenVars.bAllowDemoToRun = FALSE;
                    g_pActiveStateEngine->Call(&g_LiveSignInStateEngine);
                    return TRUE;

                case TEXT_SIGNOUT:
                    //                  g_bShowMenuLogo = FALSE;
                    gTitleScreenVars.bAllowDemoToRun = FALSE;
                    g_pActiveStateEngine->Call(&g_LiveSignOutStateEngine);
                    return TRUE;

#endif
                case TEXT_QUIT:
                    g_ShowSimpleMessage.Begin(NULL, TEXT_TABLE(TEXT_QUIT_GAME), TEXT_TABLE(TEXT_BUTTON_A_YES),
                                              TEXT_TABLE(TEXT_BUTTON_B_NO));
                    g_bQuit = TRUE;
                    return TRUE;

                    ////$BUGBUG: This #ifdef is a temp addition for May02_TechBeta (and possibly future beta
                    /// releases). / Eventually, we shouldn't need to allow access to the OnlineDash from
                    /// in-game.
                    // #ifdef SHIPPING
                    //                 case TEXT_ONLINEDASHBOARD:
                    //                     // Launch the account creation app on the Re-Volt disc
                    //                     LD_LAUNCH_DASHBOARD ld;
                    //                     ZeroMemory( &ld, sizeof(ld) );
                    //                     ld.dwReason = XLD_LAUNCH_DASHBOARD_NEW_ACCOUNT_SIGNUP;
                    //                     OutputDebugString( "Launching the online dash...\n" );
                    //                     XLaunchNewImage( NULL, PLAUNCH_DATA( &ld ) );
                    //                     return TRUE;
                    // #endif
            }
    }

    return FALSE;
}

//-----------------------------------------------------------------------------
// TopLevel Menu state engine
//-----------------------------------------------------------------------------
CTopLevelMenuStateEngine g_TopLevelMenuStateEngine;

//-----------------------------------------------------------------------------
// Name: Process()
// Desc: Main control function for the state engine
//-----------------------------------------------------------------------------
HRESULT CTopLevelMenuStateEngine::Process() {
    enum {
        TOPLEVELMENU_STATE_BEGIN = STATEENGINE_STATE_BEGIN,
        TOPLEVELMENU_STATE_INITIALMESSAGE,
        TOPLEVELMENU_STATE_SELECTLANGUAGE,
        TOPLEVELMENU_STATE_QUIT,
        TOPLEVELMENU_STATE_MAINLOOP,
    };

    switch (m_State) {
        // The Top Level menu was just activated
        case TOPLEVELMENU_STATE_BEGIN:
            // Display the top level menu
            g_pMenuHeader->SetNextMenu(&Menu_TopLevel);
            g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_START);
            /*
                        // On the first time here, have the user select a language
                        static BOOL bFirstTime = TRUE;
                        if( bFirstTime )
                        {
                            bFirstTime = FALSE;
                            // Select a language
                            g_pActiveStateEngine->Call( &g_SelectLanguageStateEngine );
                        }
            */
            g_bQuit = FALSE;

            // $MD: added message for corrupted content
            // We had to remove these messages from
            // consumer beta because of the wording
#ifndef FREEVOLT_OFFLINE
            if (g_bHadCorruptContent) {
                // $LOCALIZE
                g_ShowSimpleMessage.Begin(TEXT_TABLE(TEXT_CORRUPT_CONTENT),
                                          TEXT_TABLE(TEXT_CORRUPT_CONTENT_REDOWNLOAD),
                                          TEXT_TABLE(TEXT_BUTTON_A_CONTINUE), NULL);
                g_bHadCorruptContent = FALSE;
            } else if (g_bSigFailure) {
                // $LOCALIZE
                g_ShowSimpleMessage.Begin(TEXT_TABLE(TEXT_CORRUPT_FILES),
                                          TEXT_TABLE(TEXT_CORRUPT_FILES_MAY_HAVE_LOST),
                                          TEXT_TABLE(TEXT_BUTTON_A_CONTINUE), NULL);
                g_bSigFailure = FALSE;
            }

            else
#endif
                m_State = TOPLEVELMENU_STATE_MAINLOOP;
            break;

        // The user is viewing an initial message
        case TOPLEVELMENU_STATE_INITIALMESSAGE:
            // Wait till the user is done with the initial message
            if (g_pMenuHeader->activeMenu)
                break;

            // Then, go back to the first state
            m_State = TOPLEVELMENU_STATE_BEGIN;
            break;

        // The user is somewhere within the toplevel menu
        case TOPLEVELMENU_STATE_MAINLOOP:
            // This should never happen, but if the top level menu goes away,
            // bring it back.
            if (g_pMenuHeader->pendingMenu == NULL) {
                g_pMenuHeader->SetNextMenu(&Menu_TopLevel);
                g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_START);
            }

            if (g_bQuit) {
                m_State = TOPLEVELMENU_STATE_QUIT;
                g_bQuit = FALSE;
            }

            break;

        case TOPLEVELMENU_STATE_QUIT:

            if (g_ShowSimpleMessage.GetStatus() == STATEENGINE_COMPLETED) {
                FrRequestDesktopQuit();

                // just in case, go back to main loop
                // The SDL desktop loop exits through its normal cleanup path.
                m_State = TOPLEVELMENU_STATE_MAINLOOP;
            } else
                m_State = TOPLEVELMENU_STATE_MAINLOOP;
            break;
    }

    // Handle the menus
    g_pMenuHeader->HandleMenus();

    return S_FALSE;
}
