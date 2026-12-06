#include "system/fr_system_content_errors.h"
#include <string>
#include <cstdio>
//-----------------------------------------------------------------------------
// File: fr_ui_show_message.cpp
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
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_show_message.h"

// temporary includes?
#include "race/fr_race_players.h" // for ui_TitleScreen.h to work

static VOID CreateInitialMessageMenu(FrMenuHeader* menuHeader, MENU* pMenu);
static BOOL HandleInitialMessageMenu(FrMenuHeader* menuHeader, DWORD dwInput);
static VOID DrawInitialMessage(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex);

static VOID CreateMessageMenu(FrMenuHeader* menuHeader, MENU* pMenu);
static BOOL HandleMessageMenu(FrMenuHeader* menuHeader, DWORD dwInput);
static VOID DrawMessage(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex);

static bool messageLeaving = false;
static DWORD messageExitStatus = STATEENGINE_COMPLETED;
CShowSimpleMessage g_ShowSimpleMessage;
CControllerRemoved g_ControllerRemoved;
WCHAR g_SimpleMessageBuffer[1024]; // Global buffer to be used for simple messages

//-----------------------------------------------------------------------------
// Initial Message menu (for bonus messages)
//-----------------------------------------------------------------------------
extern MENU Menu_InitialMessage = {
    TEXT_NONE,
    MENU_DEFAULT | MENU_CENTRE_X | MENU_CENTRE_Y, // Menu type
    CreateInitialMessageMenu,                     // Create menu function
    HandleInitialMessageMenu,                     // Input handler function
    NULL,                                         // Menu draw function
    0,                                            // X coord
    0,                                            // Y Coord
};

// Menu item
FrMenuItem MenuItem_InitialMessage = {
    TEXT_NONE,          // Text label index
    0,                  // Space needed to draw item data
    NULL,               // Data
    DrawInitialMessage, // Draw Function
};

//-----------------------------------------------------------------------------
// Name: CreateInitialMessageMenu()
// Desc:
//-----------------------------------------------------------------------------
void CreateInitialMessageMenu(FrMenuHeader* menuHeader, MENU* pMenu) {
    menuHeader->AddMenuItem(&MenuItem_InitialMessage);

    // Clear the message flag
    InitialMenuMessage = MENU_MESSAGE_NONE;
    menuHeader->m_ItemTextWidth = (FLOAT)(MENU_TEXT_WIDTH)*InitialMenuMessageWidth;

    menuHeader->activeMenu->dwFlags |= MENU_NOBOX;
}

//-----------------------------------------------------------------------------
// Name: HandleInitialMessageMenu()
// Desc:
//-----------------------------------------------------------------------------
BOOL HandleInitialMessageMenu(FrMenuHeader* menuHeader, DWORD dwInput) {
    switch (dwInput) {
        case MENU_INPUT_BACK:
        case MENU_INPUT_SELECT:
            menuHeader->SetNextMenu(NULL);
            return TRUE;
    }

    return FALSE;
}

//-----------------------------------------------------------------------------
// Message menu
//-----------------------------------------------------------------------------
extern MENU Menu_Message = {
    TEXT_NONE,
    MENU_ENTER_BOTTOM | MENU_EXIT_BOTTOM | MENU_CENTRE_X | MENU_CENTRE_Y, // Menu type
    CreateMessageMenu,                                                    // Create menu function
    HandleMessageMenu,                                                    // Input handler function
    NULL,                                                                 // Menu draw function
    0,                                                                    // X coord
    0,                                                                    // Y Coord
};

// Menu item
FrMenuItem MenuItem_Message = {
    TEXT_NONE,   // Text label index
    0,           // Space needed to draw item data
    NULL,        // Data
    DrawMessage, // Draw Function
};

//-----------------------------------------------------------------------------
// Name:
// Desc:
//-----------------------------------------------------------------------------
void CreateMessageMenu(FrMenuHeader* menuHeader, MENU* pMenu) {
    menuHeader->AddMenuItem(&MenuItem_Message);

    if (pMenu->ParentMenu)
        pMenu->TextIndex = pMenu->ParentMenu->TextIndex;
    else
        pMenu->TextIndex = TEXT_NONE;

    menuHeader->m_ItemTextWidth = (FLOAT)(MENU_TEXT_WIDTH)*InitialMenuMessageWidth;
    menuHeader->activeMenu->dwFlags |= MENU_NOBOX;
}

//-----------------------------------------------------------------------------
// Name:
// Desc:
//-----------------------------------------------------------------------------
BOOL HandleMessageMenu(FrMenuHeader* menuHeader, DWORD dwInput) {
    assert(dynamic_cast<CShowSimpleMessage*>(g_pActiveStateEngine) != NULL);

    switch (dwInput) {
        case MENU_INPUT_BACK:
            messageExitStatus = STATEENGINE_TERMINATED;
            messageLeaving = true;
            menuHeader->SetNextMenu(NULL);
            return TRUE;
        case MENU_INPUT_SELECT:
            messageExitStatus = STATEENGINE_COMPLETED;
            messageLeaving = true;
            menuHeader->SetNextMenu(NULL);
            return TRUE;
    }

    return FALSE;
}

//-----------------------------------------------------------------------------
// Name: DrawInitialMessage()
// Desc: Draw menu message
//-----------------------------------------------------------------------------
void DrawInitialMessage(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex) {
    int iLine, sLen;
    FLOAT xPos, yPos, xSize, ySize;

    xPos = menuHeader->m_XPos;
    yPos = menuHeader->m_YPos;
    xSize = (FLOAT)(MENU_TEXT_WIDTH)*InitialMenuMessageWidth;
    ySize = (FLOAT)(MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * InitialMenuMessageCount;

    DrawSpruBox(gMenuWidthScale * (xPos - MENU_TEXT_GAP), gMenuHeightScale * (yPos - MENU_TEXT_GAP),
                gMenuWidthScale * (xSize + 2 * MENU_TEXT_GAP), gMenuHeightScale * (ySize + 2 * MENU_TEXT_GAP),
                SPRU_COL_RANDOM, 0);

    BeginTextState();

    for (iLine = 0; iLine < InitialMenuMessageCount; iLine++) {
        sLen = wcslen(InitialMenuMessageLines[iLine]);

        xPos = (menuHeader->m_XPos + (xSize - (FLOAT)(MENU_TEXT_WIDTH)*sLen) / 2);

        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_HILITE, InitialMenuMessageLines[iLine]);
        yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
    }

    // See if its time to move on
    InitialMenuMessageTimer += TimeStep;
    if (InitialMenuMessageTimer > InitialMenuMessageMaxTime) {
        InitialMenuMessageTimer = ZERO;
        MenuGoForward(menuHeader, pMenu, menuItem);
    }
}

//-----------------------------------------------------------------------------
// Name:
// Desc:
//-----------------------------------------------------------------------------
void DrawMessage(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex) {
    if (dynamic_cast<CShowSimpleMessage*>(g_pActiveStateEngine) == NULL ||
        ((CShowSimpleMessage*)g_pActiveStateEngine)->m_strMessage == NULL)
        return;

    if (menuHeader->m_strTitle)
        menuHeader->m_strTitle = (WCHAR*)((CShowSimpleMessage*)g_pActiveStateEngine)->MenuTitle();

    FLOAT xPos = menuHeader->m_XPos;
    FLOAT yPos = menuHeader->m_YPos;
    FLOAT xSize;
    FLOAT ySize;

    FLOAT fWidth1 = g_pFont->GetTextWidth(((CShowSimpleMessage*)g_pActiveStateEngine)->m_strTitle);
    FLOAT fWidth2 = g_pFont->GetTextWidth(((CShowSimpleMessage*)g_pActiveStateEngine)->m_strMessage);
    FLOAT fMaxWidth = Max(fWidth1, fWidth2);

    FLOAT fMessageWidth;
    FLOAT fMessageHeight;
    g_pFont->GetTextExtent(((CShowSimpleMessage*)g_pActiveStateEngine)->m_strMessage, &fMessageWidth,
                           &fMessageHeight);

    xSize = fMaxWidth;
    ySize = fMessageHeight;

    if (((CShowSimpleMessage*)g_pActiveStateEngine)->m_strTitle)
        ySize += 40;

    xPos = xPos - xSize / 2;
    yPos = yPos - ySize / 2;

    DrawNewSpruBoxWithTabs(xPos - 20, yPos - MENU_BOTTOM_PAD, xSize + 40, ySize + 2 * MENU_BOTTOM_PAD);

    BeginTextState();

    if (((CShowSimpleMessage*)g_pActiveStateEngine)->m_strTitle) {
        g_pFont->DrawText(xPos + xSize / 2, yPos, MENU_TEXT_RGB_NORMAL,
                          ((CShowSimpleMessage*)g_pActiveStateEngine)->m_strTitle, MENU_FONT_CENTER_X);
        yPos += 40;
    }

    ((CShowSimpleMessage*)g_pActiveStateEngine)->DrawBody(xPos + xSize / 2, yPos);
    yPos += fMessageHeight;
    yPos += 20;

    // Action labels are drawn with the active device's icons in the footer.
}

//-----------------------------------------------------------------------------
// Name:
// Desc:
//-----------------------------------------------------------------------------
//$HACK(Apr02_GameBash) - don't push a ShowSimpleMessage on top of another one!
VOID CShowSimpleMessage::MakeActive(CStateEngine* pParent) {
    if (g_pActiveStateEngine == this) {
        // Super-duper hack.  If we use g_pActiveStateEngine,
        // then we get CStateEngine::Return, rather than
        // CUIStateEngine::Return( dwStatus )
        ((CShowSimpleMessage*)g_pActiveStateEngine)->Return();
    }

    // Note that g_pActiveStateEngine may have changed
    // due to the above Return() call, so we want to
    // use the new g_pActiveStateEngine, rather than
    // the passed in parent.
    CUIStateEngine::MakeActive(g_pActiveStateEngine);
}

//-----------------------------------------------------------------------------
// Name:
// Desc:
//-----------------------------------------------------------------------------
VOID CShowSimpleMessage::Begin(const WCHAR* strTitle, const WCHAR* strMessage, const WCHAR* strForward,
                               const WCHAR* strBackward) {
    Assert(strMessage != NULL);
    Assert((strForward != NULL) || (strBackward != NULL));

    messageLeaving = false;
    m_strTitle = strTitle;
    m_strMessage = strMessage;
    m_strForward = strForward;
    m_strBackward = strBackward;

    MakeActive();
}

//-----------------------------------------------------------------------------
// Name:
// Desc:
//-----------------------------------------------------------------------------
void CShowSimpleMessage::DrawBody(float centerX, float y) {
    g_pFont->DrawText(centerX, y, MENU_TEXT_RGB_NORMAL, m_strMessage, MENU_FONT_CENTER_X);
}

HRESULT CShowSimpleMessage::Process() {
    if (messageLeaving) {
        g_pMenuHeader->HandleMenus();
        if (g_pMenuHeader->activeMenu == NULL) {
            messageLeaving = false;
            Return(messageExitStatus);
        }
        return S_FALSE;
    }

    enum {
        SHOWMESSAGE_STATE_BEGIN = STATEENGINE_STATE_BEGIN,
        SHOWMESSAGE_STATE_MAINLOOP,
    };

    switch (m_State) {
        case SHOWMESSAGE_STATE_BEGIN:
            g_pMenuHeader->SetNextMenu(&Menu_Message);

            // The menu is gone, so advance to the next state
            m_State = SHOWMESSAGE_STATE_MAINLOOP;
            break;

        case SHOWMESSAGE_STATE_MAINLOOP:
            // Nothing to do, as control is in the menus
            break;
    }

    // Handle the menus
    g_pMenuHeader->HandleMenus();

    return S_FALSE;
}

//-----------------------------------------------------------------------------
// Name:
// Desc:
//-----------------------------------------------------------------------------
VOID CControllerRemoved::Begin(DWORD dwPort) {
    swprintf(m_strMessage, TEXT_TABLE(TEXT_RECONNECT_CONTROLLER_TO), dwPort + 1);

    CShowSimpleMessage::Begin(TEXT_TABLE(TEXT_RECONNECT_CONTROLLER), m_strMessage,
                              TEXT_TABLE(TEXT_BUTTON_A_CONTINUE), NULL);
}

namespace {
bool contentErrorPending = false;
const WCHAR contentErrorText[] = L"An error occurred while loading content.\nPlease check the log files for details.";
}
void FrReportContentError(const char* context,const char* detail) {
    const std::string message=std::string(context?context:"Content")+": "+(detail?detail:"Load failed");
    fprintf(stderr,"CONTENT ERROR: %s\n",message.c_str());
    fflush(stderr);
    // Every detail is logged, but a loading batch needs only one notification.
    // Errors arriving while that notification is open are covered by it too.
    if(g_pActiveStateEngine != &g_ShowSimpleMessage ||
       g_ShowSimpleMessage.m_strMessage != contentErrorText)
        contentErrorPending = true;
}
void FrShowPendingContentError() {
    if(!contentErrorPending || !g_pActiveStateEngine ||
       dynamic_cast<CShowSimpleMessage*>(g_pActiveStateEngine)) return;
    contentErrorPending = false;
    g_ShowSimpleMessage.Begin(L"Content error",contentErrorText,L"OK",nullptr);
}
