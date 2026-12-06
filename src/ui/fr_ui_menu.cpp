#include "editor/fr_editor_track_ui.h"
#include "race/fr_race_split_screen.h"
//-----------------------------------------------------------------------------
// File: fr_ui_menu.cpp
//
// Desc: UI implementation
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "ui/fr_ui_text.h"
#include "input/fr_input_device.h"
#include "math/fr_math_geometry.h"
#include "camera/fr_camera_camera.h"
#include "race/fr_race_players.h"
#include "system/fr_system_settings.h"
#include "sound/fr_sound_effect_engine.h"
#include "vehicle/fr_vehicle_controls.h"
#include "input/fr_input_gamepad.h"
#include "render/fr_render_objects.h"

#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_confirm.h"
#include <stdexcept>

extern BOOL g_bSplitScreen;

extern BOOL g_bShowMenuLogo = FALSE;

FrMenuHeader g_MenuHeader;
FrMenuHeader* g_pMenuHeader = &g_MenuHeader;

FrMenuHeader::FrMenuHeader() {
    ZeroMemory(this, sizeof(this));
}

static BOOL IsInteger(FLOAT f) {
    return ((f - floorf(f)) < 0.0001 || (ceilf(f) - f) < 0.0001);
}

#ifdef OLD_AUDIO
long gMenuInputSFXIndex[MENU_INPUT_NTYPES] = {
    SFX_MENU_UPDOWN,    SFX_MENU_UPDOWN, SFX_MENU_LEFTRIGHT,
    SFX_MENU_LEFTRIGHT, SFX_MENU_BACK,   SFX_MENU_FORWARD,
    SFX_MENU_FORWARD, // X button
    SFX_MENU_FORWARD, // Y Button
};
#else
long gMenuInputSFXIndex[MENU_INPUT_NTYPES] = {
    EFFECT_MenuUpDown,    EFFECT_MenuUpDown, EFFECT_MenuLeftRight,
    EFFECT_MenuLeftRight, EFFECT_MenuPrev,   EFFECT_MenuNext,
    EFFECT_MenuNext, // X button
    EFFECT_MenuNext, // Y button
};
#endif
#define NAVICON_DEFAULT_XPOS 518
#define NAVICON_DEFAULT_YPOS 400

#define MENU_LOGO_WIDTH 160
#define MENU_LOGO_HEIGHT 160
#define MENU_LOGO_YPOS 20
#define MENU_LOGO_FADE_TIME TO_TIME(0.5f)

////////////////////////////////////////////////////////////////
//
// Clear Menu Header: call when level entered for first time
//
////////////////////////////////////////////////////////////////
void FrMenuHeader::ClearMenuHeader() {
    activeMenu = NULL;
    pendingMenu = NULL;
    menuItemCount = 0;
    m_strTitle = NULL;

    m_XPos = m_YPos = 0;
    m_DestXPos = m_DestYPos = 0;
    m_XSize = m_YSize = 0;
    m_DestXSize = m_DestYSize = 0;

    m_State = MENU_STATE_LEAVING;
}

/////////////////////////////////////////////////////////////////////
//
// InitMenu:
//
/////////////////////////////////////////////////////////////////////
void FrMenuHeader::InitMenuHeader() {
    // Reset Confirmation menu return value if not going back from Confirm menu
    if (activeMenu != &Menu_ConfirmYesNo)
        gConfirmMenuReturnVal = CONFIRM_NONE;

    // Set the new menu up
    if ((pendingMenu != NULL) && (activeMenu != NULL)) {
        if (activeMenu != pendingMenu && activeMenu->ParentMenu != pendingMenu) {
            pendingMenu->ParentMenu = activeMenu;
        }
    }
    menuItemCount = 0;
    activeMenu = pendingMenu;
    m_strTitle = NULL;
    m_ItemDataWidth = 0;
    m_ItemTextWidth = 0;

    // If no menu, put the box dimensions to zero
    if (activeMenu == NULL) {
        m_XSize = m_YSize = 0;
        return;
    }

    // Disable auto demo running by default
    gTitleScreenVars.bAllowDemoToRun = FALSE;

    // Initial menu state
    m_State = MENU_STATE_ENTERING;

    // Create the menu structure
    if (activeMenu->CreateFunc)
        activeMenu->CreateFunc(this, activeMenu);

    // If the menu has killed itself, don't try to do anything with it
    if (activeMenu == NULL)
        return;

    // Calculate the dimensions of the menu box
    CalcMenuDimensions(activeMenu);
    m_XSize = m_DestXSize;
    m_YSize = m_DestYSize;

    // Set offscreen position
    if (activeMenu->dwFlags & MENU_ENTER_LEFT) {
        m_XPos = -m_XSize - MENU_START_OFFSET_X;
    } else if (activeMenu->dwFlags & MENU_ENTER_RIGHT) {
        m_XPos = (FLOAT)(MENU_SCREEN_WIDTH) + MENU_START_OFFSET_X;
    } else {
        if (activeMenu->dwFlags & MENU_CENTRE_X)
            m_XPos = ((FLOAT)(MENU_SCREEN_WIDTH)-m_XSize) / 2;
        else
            m_XPos = activeMenu->XPos;
    }

    if (activeMenu->dwFlags & MENU_ENTER_TOP) {
        m_YPos = -m_YSize - MENU_START_OFFSET_Y;
    } else if (activeMenu->dwFlags & MENU_ENTER_BOTTOM) {
        m_YPos = (FLOAT)(MENU_SCREEN_HEIGHT) + MENU_START_OFFSET_Y;
    } else {
        if (activeMenu->dwFlags & MENU_CENTRE_Y)
            m_YPos = ((FLOAT)(MENU_SCREEN_HEIGHT)-m_YSize) / 2;
        else
            m_YPos = activeMenu->YPos;
    }

    // Set destination position
    if (activeMenu->dwFlags & MENU_CENTRE_X)
        m_DestXPos = floorf(((FLOAT)(MENU_SCREEN_WIDTH)-m_XSize) / 2.0f);
    else
        m_DestXPos = activeMenu->XPos;

    if (activeMenu->dwFlags & MENU_CENTRE_Y)
        m_DestYPos = floorf(((FLOAT)(MENU_SCREEN_HEIGHT)-m_YSize) / 2.0f);
    else
        m_DestYPos = activeMenu->YPos;

    // Ensure destination position is aligned correctly (x,y should be integral
    // values, so that half pixel offset added later will work correctly)
    assert(IsInteger(m_DestXPos));
    assert(IsInteger(m_DestYPos));

    // Setup menu title text
    //
    if ((-1 != activeMenu->TextIndex) && (uintptr_t(activeMenu->TextIndex) > 0xffff)) //
    {
        // TextIndex is actually a hardcoded string and should be migrated to language file.
        m_strTitle = (WCHAR*)activeMenu->TextIndex;
    } else
        //$END_ADDITION
        if (activeMenu->TextIndex != TEXT_NONE) {
            m_strTitle = TEXT_TABLE(activeMenu->TextIndex);
        } else {
            m_strTitle = NULL;
        }
}

void FrMenuHeader::CalcMenuDimensions(MENU* pMenu) {
    /*
        for( int iMenu = 0; iMenu < m_dwNumMenuItems; iMenu++ )
        {
            MENU_ITEM* menuItem = m_pMenuItem[iMenu];

            FLOAT t = 0;
            if (menuItem->TextIndex != TEXT_NONE)
            {
                t+= 2.0f * MENU_TEXT_HSKIP + wcslen(TEXT_TABLE(menuItem->TextIndex)) *
       (FLOAT)(MENU_TEXT_WIDTH);
            }
            t += menuItem->DataWidth;

            if( t > width )
                width = t;
        }
    */

    if (pMenu->fWidth != 0 && pMenu->fHeight != 0) {
        m_DestXSize = pMenu->fWidth;
        m_DestYSize = pMenu->fHeight;
    } else if (m_ItemDataWidth == 0 && m_ItemTextWidth == 0) {
        m_DestXSize = 0;
        m_DestYSize = 0;
    } else {
        FLOAT width = m_ItemDataWidth + m_ItemTextWidth;

        if ((m_ItemDataWidth > 0) && (m_ItemTextWidth > 0))
            width += MENU_TEXT_GAP;

        FLOAT height = 0;

        if (menuItemCount > 0) {
            height += menuItemCount * MENU_TEXT_HEIGHT;
            height += (menuItemCount - 1) * MENU_TEXT_VSKIP;
        }

        if (pMenu->dwFlags & MENU_PAD_FOR_ARROWS)
            width += g_pFont->GetTextWidth(L" >");

        m_DestXSize = width;
        m_DestYSize = height;
    }
}

////////////////////////////////////////////////////////////////
//
// Set Next Menu
//
////////////////////////////////////////////////////////////////
void FrMenuHeader::SetNextMenu(MENU* pMenu) {
    pendingMenu = pMenu;

    // Set off screen destination of menu
    if (activeMenu != NULL) {
        // X destination
        if (activeMenu->dwFlags & MENU_EXIT_LEFT) {
            m_DestXPos = -m_XSize - (FLOAT)(100);
        } else if (activeMenu->dwFlags & MENU_EXIT_RIGHT) {
            m_DestXPos = (FLOAT)(MENU_SCREEN_WIDTH) + (FLOAT)(100);
        } else {
            m_DestXPos = floorf(m_XPos); // m_pMenu->XPos;
        }

        // Y destination
        if (activeMenu->dwFlags & MENU_EXIT_TOP) {
            m_DestYPos = -m_YSize - (FLOAT)(100);
        } else if (activeMenu->dwFlags & MENU_EXIT_BOTTOM) {
            m_DestYPos = (FLOAT)(MENU_SCREEN_HEIGHT) + (FLOAT)(100);
        } else {
            m_DestYPos = floorf(m_YPos); // m_pMenu->YPos;
        }

        // Ensure destination position is aligned correctly (x,y should be int
        // values, so that half pixel offset added later will work correctly)
        assert(IsInteger(m_DestXPos));
        assert(IsInteger(m_DestYPos));

        // Set initial state
        m_State = MENU_STATE_LEAVING;
    } else {
        // Set initial state
        m_State = MENU_STATE_OFFSCREEN;
    }
}

/////////////////////////////////////////////////////////////////////
//
// AddMenuItem:
//
/////////////////////////////////////////////////////////////////////
void FrMenuHeader::AddMenuItem(FrMenuItem* menuItem, DWORD dwFlags) {
    Assert(menuItemCount < MENU_MAX_ITEMS);

    // Set up the new menuitem
    menuItem->ActiveFlags = dwFlags;

    // Add item to menu list
    menuItems[menuItemCount] = menuItem;
    menuItemCount++;

    // Calculate text width so that data can be placed properly
    if (menuItem->TextIndex != TEXT_NONE) {
        FLOAT width = g_pFont->GetTextWidth(TEXT_TABLE(menuItem->TextIndex));
        if (width > m_ItemTextWidth)
            m_ItemTextWidth = width;
    }

    // Set data width
    if (menuItem->DataWidth > m_ItemDataWidth)
        m_ItemDataWidth = menuItem->DataWidth;
}

/////////////////////////////////////////////////////////////////////
//
// AddMenuItem:
//
/////////////////////////////////////////////////////////////////////
void FrMenuHeader::AddMenuItem(DWORD TextIndex, DWORD dwFlags) {
    Assert(menuItemCount < MENU_MAX_ITEMS);

    // Set up a new menuitem from the static list of menuitems
    static FrMenuItem m_MenuItems[MENU_MAX_ITEMS];
    FrMenuItem* menuItem = &m_MenuItems[menuItemCount];
    ZeroMemory(menuItem, sizeof(FrMenuItem));
    menuItem->TextIndex = (TITLE_TEXT_STRING)TextIndex;
    menuItem->ActiveFlags = dwFlags;

    // Add item to menu list
    menuItems[menuItemCount] = menuItem;
    menuItemCount++;

    // Calculate text width so that data can be placed properly
    if (menuItem->TextIndex != TEXT_NONE) {
        FLOAT width = g_pFont->GetTextWidth(TEXT_TABLE(menuItem->TextIndex));
        if (width > m_ItemTextWidth)
            m_ItemTextWidth = width;
    }

    // Set data width
    if (menuItem->DataWidth > m_ItemDataWidth)
        m_ItemDataWidth = menuItem->DataWidth;
}

/////////////////////////////////////////////////////////////////////
//
// AddMenuItem:
//
/////////////////////////////////////////////////////////////////////
void FrMenuHeader::AddMenuItem(const WCHAR* strText, DWORD dwFlags) {
    Assert(menuItemCount < MENU_MAX_ITEMS);

    // Set up a new menuitem from the static list of menuitems
    static FrMenuItem m_MenuItems[MENU_MAX_ITEMS];
    FrMenuItem* menuItem = &m_MenuItems[menuItemCount];
    ZeroMemory(menuItem, sizeof(FrMenuItem));
    menuItem->TextIndex = TEXT_NONE;
    menuItem->Data = (void*)strText;
    menuItem->ActiveFlags = dwFlags | MENU_ITEM_HARDCODEDTEXT;

    // Add item to menu list
    menuItems[menuItemCount] = menuItem;
    menuItemCount++;

    // Calculate text width so that data can be placed properly
    if (strText != NULL) {
        FLOAT width = g_pFont->GetTextWidth(strText);
        if (width > m_ItemTextWidth)
            m_ItemTextWidth = width;
    }

    // Set data width
    if (menuItem->DataWidth > m_ItemDataWidth)
        m_ItemDataWidth = menuItem->DataWidth;
}

////////////////////////////////////////////////////////////////
//
// ToggleMenuData:
//
////////////////////////////////////////////////////////////////
BOOL ToggleMenuData(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    if (!menuItem->ActiveFlags & MENU_ITEM_SELECTABLE)
        return FALSE;

    bool* data = (bool*)menuItem->Data;

    *data = !(*data);

    return TRUE;
}

BOOL ToggleMenuDataOn(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    if (!menuItem->ActiveFlags & MENU_ITEM_SELECTABLE)
        return FALSE;

    bool* data = (bool*)menuItem->Data;

    if (*data != TRUE) {
        *data = TRUE;
        return TRUE;
    }

    return FALSE;
}

BOOL ToggleMenuDataOff(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    if (!menuItem->ActiveFlags & MENU_ITEM_SELECTABLE)
        return FALSE;

    bool* data = (bool*)menuItem->Data;

    if (*data != FALSE) {
        *data = FALSE;
        return TRUE;
    }

    return FALSE;
}

/////////////////////////////////////////////////////////////////////
//
// SelectPrevious/NextMenuItem:
//
/////////////////////////////////////////////////////////////////////
BOOL SelectPreviousMenuItem(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem*) {
    long startIndex = pMenu->CurrentItemIndex;

    do {
        pMenu->CurrentItemIndex--;
        if (pMenu->CurrentItemIndex < 0)
            pMenu->CurrentItemIndex = menuHeader->menuItemCount ? menuHeader->menuItemCount - 1 : 0;
    } while ((startIndex != pMenu->CurrentItemIndex) &&
             !(menuHeader->menuItems[menuHeader->activeMenu->CurrentItemIndex]->ActiveFlags &
               MENU_ITEM_SELECTABLE));

    // Return TRUE if a new menu item was actually selected
    return (startIndex != pMenu->CurrentItemIndex) ? TRUE : FALSE;
}

BOOL SelectNextMenuItem(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem*) {
    long startIndex = pMenu->CurrentItemIndex;

    do {
        pMenu->CurrentItemIndex++;
        if (pMenu->CurrentItemIndex >= menuHeader->menuItemCount)
            pMenu->CurrentItemIndex = 0;
    } while ((startIndex != pMenu->CurrentItemIndex) &&
             !(menuHeader->menuItems[menuHeader->activeMenu->CurrentItemIndex]->ActiveFlags &
               MENU_ITEM_SELECTABLE));

    // Return TRUE if a new menu item was actually selected
    return (startIndex != pMenu->CurrentItemIndex) ? TRUE : FALSE;
}

/////////////////////////////////////////////////////////////////////
//
// MenuGoBack/Forward:
//
/////////////////////////////////////////////////////////////////////
BOOL MenuGoBack(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem*) {
    menuHeader->pendingMenu = pMenu->ParentMenu;
    return TRUE;
}

BOOL MenuGoForward(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    menuHeader->pendingMenu = (MENU*)menuItem->Data;
    return TRUE;
}

////////////////////////////////////////////////////////////////
//
// Move Menu: move the menu from current pos towards destination
//
////////////////////////////////////////////////////////////////
void FrMenuHeader::MoveResizeMenu() {
    if ((activeMenu == NULL) && (pendingMenu == NULL))
        return;

    // Move menu if neccesary
    if ((m_State == MENU_STATE_LEAVING) || (m_State == MENU_STATE_ENTERING)) {
        BOOL bReachedDest = TRUE;

        // Keep timestep a 60Hz for debugging
        FLOAT fTimeStep = min(1.0f / 60.0f, TimeStep);
        FLOAT xVel = MENU_MOVE_VEL * fTimeStep;
        FLOAT yVel = MENU_MOVE_VEL * fTimeStep;

        if (activeMenu != NULL) {
            // Move along the X axis
            if (m_XPos != m_DestXPos) {
                FLOAT delta = m_DestXPos - m_XPos;
                if (fabsf(delta) < xVel) {
                    m_XPos = m_DestXPos;
                } else {
                    if (delta < 0)
                        m_XPos -= xVel;
                    else
                        m_XPos += xVel;
                    bReachedDest = FALSE;
                }
            }

            // Move along the Y axis
            if (m_YPos != m_DestYPos) {
                FLOAT delta = m_DestYPos - m_YPos;
                if (fabsf(delta) < yVel) {
                    m_YPos = m_DestYPos;
                } else {
                    if (delta < 0)
                        m_YPos -= yVel;
                    else
                        m_YPos += yVel;
                    bReachedDest = FALSE;
                }
            }
        }

        // Has menu reached destination?
        if (bReachedDest) {
            if (m_State == MENU_STATE_LEAVING)
                m_State = MENU_STATE_OFFSCREEN;
            else
                m_State = MENU_STATE_PROCESSING;
        }
    }

    // If menu offscreen, reset the position for the new menu
    if (m_State == MENU_STATE_OFFSCREEN)
        InitMenuHeader();
}

//+----------------------------------------------------------------------------
//
// Function:  GetFullScreenMenuInput
//
// Synopsis:  consider input from all XB controllers, listen to lower
//            controllers first, BACK==B, START==A, return simple result
//
// Arguments: bMergeButtons: TRUE if B==BACK and A==START
//            pnController: received index of controller making selection
//
// Returns:   MenuInputTypeEnum - The simplified fullscreen menu
//            interaction to be processed.
//
//+----------------------------------------------------------------------------
MenuInputTypeEnum GetFullScreenMenuInput(BOOL bMergeButtons, int* pnController) {
    MenuInputTypeEnum input = MENU_INPUT_NONE;
    DWORD dwMenuInput = MENU_INPUT_CODE_NONE;

    if (FrSplitInput.active) {
        dwMenuInput = g_Controllers[FrSplitInput.owner].dwMenuInput;
        if (pnController) *pnController = FrSplitInput.owner;
    } else if (g_bSplitScreen) {
        dwMenuInput = g_Controllers[gTitleScreenVars.iCurrentPlayer].dwMenuInput;
    } else {
        if (pnController)
            *pnController = -1;

        // Concat input from all controllers
        for (int i = 3; i >= 0; i--) {
            if (g_Controllers[i].dwMenuInput != MENU_INPUT_CODE_NONE) {
                // if caller wants to know who made selection...
                if (pnController)
                    *pnController = i;

                dwMenuInput = g_Controllers[i].dwMenuInput;

#ifdef _DEBUG
                // debug code to catch hidden UI
                if ((g_Controllers[i].bAnalogButtons[XINPUT_GAMEPAD_LEFT_TRIGGER] >
                     XINPUT_GAMEPAD_MAX_CROSSTALK) &&
                    (g_Controllers[i].bAnalogButtons[XINPUT_GAMEPAD_RIGHT_TRIGGER] >
                     XINPUT_GAMEPAD_MAX_CROSSTALK)) {
                    if (g_Controllers[i].bAnalogButtons[XINPUT_GAMEPAD_WHITE] > XINPUT_GAMEPAD_MAX_CROSSTALK)
                        input = MENU_INPUT_DEBUG_WHITE;
                    if (g_Controllers[i].bAnalogButtons[XINPUT_GAMEPAD_BLACK] > XINPUT_GAMEPAD_MAX_CROSSTALK)
                        input = MENU_INPUT_DEBUG_BLACK;
                }

#endif
            }
        }
    }

    switch (dwMenuInput) {
        case MENU_INPUT_CODE_LEFT:
            input = MENU_INPUT_LEFT;
            break;
        case MENU_INPUT_CODE_RIGHT:
            input = MENU_INPUT_RIGHT;
            break;
        case MENU_INPUT_CODE_UP:
            input = MENU_INPUT_UP;
            break;
        case MENU_INPUT_CODE_DOWN:
            input = MENU_INPUT_DOWN;
            break;
        case MENU_INPUT_CODE_BACK_BUTTON:
            input = MENU_INPUT_BACK;
            break;
        case MENU_INPUT_CODE_B_BUTTON:
            input = (bMergeButtons ? MENU_INPUT_BACK : MENU_INPUT_NONE);
            break;
        case MENU_INPUT_CODE_START_BUTTON:
            input = MENU_INPUT_SELECT;
            break;
        case MENU_INPUT_CODE_A_BUTTON:
            input = (bMergeButtons ? MENU_INPUT_SELECT : MENU_INPUT_NONE);
            break;
        case MENU_INPUT_CODE_X_BUTTON:
            input = MENU_INPUT_X;
            break;
        case MENU_INPUT_CODE_Y_BUTTON:
            input = MENU_INPUT_Y;
            break;
    }

    return input;
}

long FrMenuItemIsValueSelector(const FrMenuItem* item) {
    if (!item) return FALSE;
    if (item->ActiveFlags & MENU_ITEM_VALUE_SELECTOR) return TRUE;
    if (item->DrawFunc == DrawMenuDataOnOff || item->DrawFunc == DrawMenuDataYesNo ||
        item->DrawFunc == DrawSliderDataLong || item->DrawFunc == DrawSliderDataULong)
        return TRUE;
    // Legacy value rows supply left/right handlers without a confirmation action.
    return (item->InputAction[MENU_INPUT_LEFT] || item->InputAction[MENU_INPUT_RIGHT]) &&
        (!item->InputAction[MENU_INPUT_SELECT] || item->InputAction[MENU_INPUT_SELECT] == ToggleMenuData ||
         item->InputAction[MENU_INPUT_SELECT] == SelectNextMenuItem);
}

void FrMenuHeader::ProcessMenuInput() {
    if (activeMenu == NULL)
        return;
    if (m_State == MENU_STATE_LEAVING)
        return;

    highlightedMenuItem = nullptr;

    // Make sure that the current selected item is valid
    while ((activeMenu->CurrentItemIndex > 0) && (activeMenu->CurrentItemIndex < menuItemCount) &&
           !(menuItems[activeMenu->CurrentItemIndex]->ActiveFlags & MENU_ITEM_SELECTABLE)) {
        activeMenu->CurrentItemIndex--;
    }

    // Help/name-wheel menus can deliberately have no selectable item.
    if (activeMenu->CurrentItemIndex >= 0 && activeMenu->CurrentItemIndex < menuItemCount)
        highlightedMenuItem = menuItems[activeMenu->CurrentItemIndex];

    // Read Input
    MenuInputTypeEnum input = GetFullScreenMenuInput(TRUE, &m_nLastControllerInput);

    // Process Input
    if (input != MENU_INPUT_NONE) {
        BOOL bMenuInputProcessed = FALSE;
        const long previousItemIndex = activeMenu->CurrentItemIndex;

        // Process input

        // Try the global menu input handler first
        if (input == MENU_INPUT_SELECT && FrMenuItemIsValueSelector(highlightedMenuItem)) {
            bMenuInputProcessed = SelectNextMenuItem(this, activeMenu, highlightedMenuItem);
        } else if (activeMenu->InputFunc != NULL) {
            if (activeMenu->InputFunc(this, input)) {
                bMenuInputProcessed = TRUE;
            }
        } else if (highlightedMenuItem && highlightedMenuItem->InputAction[input] != NULL) {
            // Else, try the menuitem's input handler functions
            bMenuInputProcessed =
                highlightedMenuItem->InputAction[input](this, activeMenu, highlightedMenuItem);
        }

        if (bMenuInputProcessed) {
            // Select used for row navigation should sound like the arrow keys.
            const auto soundInput = input == MENU_INPUT_SELECT && activeMenu && activeMenu == pendingMenu &&
                activeMenu->CurrentItemIndex != previousItemIndex ? MENU_INPUT_DOWN : input;
#ifdef OLD_AUDIO
            PlaySfx(gMenuInputSFXIndex[soundInput], SFX_MAX_VOL, SFX_CENTRE_PAN, 44100, 0x7fffffff);
#else
            g_SoundEngine.Play2DSound(gMenuInputSFXIndex[soundInput], FALSE, NULL, 44100);
#endif // OLD_AUDIO
        }

        g_fTitleScreenTimer = 0.0f;
    }

    // See if its time to change menus
    if (activeMenu != pendingMenu) {

        SetNextMenu(pendingMenu);
    }
}

/////////////////////////////////////////////////////////////////////
//
// DrawMenu:
//
/////////////////////////////////////////////////////////////////////
void FrMenuHeader::DrawMenu() {
    if (activeMenu == NULL)
        return;

    // Draw the background box
    if (0 == (activeMenu->dwFlags & MENU_NOBOX)) {
        if (m_XSize > 0 && m_YSize > 0)
            DrawMenuBox();
    }

    BeginTextState();

    // Do all the special drawing stuff if there is any
    if (activeMenu->DrawFunc)
        activeMenu->DrawFunc(this, activeMenu);

    if (activeMenu->dwFlags & MENU_CUSTOM_DRAW)
        return;

    for (int iMenu = 0; iMenu < menuItemCount; iMenu++) {
        FrMenuItem* menuItem = menuItems[iMenu];
        if (menuItem->DrawFunc)
            menuItem->DrawFunc(this, activeMenu, menuItem, iMenu);
    }

    // Draw all the text for the menu titles
    BeginTextState();
    for (int iMenu = 0; iMenu < menuItemCount; iMenu++) {
        FrMenuItem* menuItem = menuItems[iMenu];
        DrawMenuItemText(activeMenu, menuItem, iMenu);
    }
}

////////////////////////////////////////////////////////////////
//
// Slider manipulation
//
////////////////////////////////////////////////////////////////
FLOAT CalcMaxStringWidth(DWORD dwNumStrings, WCHAR** pstrStrings) {
    FLOAT fMaxWidth = 0.0f;
    for (DWORD i = 0; i < dwNumStrings; i++) {
        FLOAT fWidth = g_pFont->GetTextWidth(pstrStrings[i]);
        if (fWidth > fMaxWidth)
            fMaxWidth = fWidth;
    }
    return fMaxWidth;
}

// signed long
BOOL IncreaseSliderDataLong(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    SLIDER_DATA_LONG* sliderData = (SLIDER_DATA_LONG*)menuItem->Data;

    if (*(sliderData->Data) == sliderData->Max)
        return FALSE;

    *(sliderData->Data) += sliderData->Step;
    if (*(sliderData->Data) > sliderData->Max)
        *(sliderData->Data) = sliderData->Max;

    return TRUE;
}

BOOL DecreaseSliderDataLong(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    SLIDER_DATA_LONG* sliderData = (SLIDER_DATA_LONG*)menuItem->Data;

    if (*(sliderData->Data) == sliderData->Min)
        return FALSE;

    *(sliderData->Data) -= sliderData->Step;
    if (*(sliderData->Data) < sliderData->Min)
        *(sliderData->Data) = sliderData->Min;

    return TRUE;
}

// unsigned long
BOOL IncreaseSliderDataULong(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    SLIDER_DATA_ULONG* sliderData = (SLIDER_DATA_ULONG*)menuItem->Data;

    if (*(sliderData->Data) == sliderData->Max)
        return FALSE;

    *(sliderData->Data) += sliderData->Step;
    if (*(sliderData->Data) > sliderData->Max)
        *(sliderData->Data) = sliderData->Max;

    return TRUE;
}

BOOL DecreaseSliderDataULong(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    SLIDER_DATA_ULONG* sliderData = (SLIDER_DATA_ULONG*)menuItem->Data;

    if (*(sliderData->Data) == sliderData->Min)
        return FALSE;

    *(sliderData->Data) -= sliderData->Step;
    if (*(sliderData->Data) < sliderData->Min)
        *(sliderData->Data) = sliderData->Min;
    if (*(sliderData->Data) & 0x80000000)
        *(sliderData->Data) = 0;

    return TRUE;
}

void FrMenuHeader::HandleMenus() {
    // Update the camera; a background race directs its own camera instead.
    extern long FrBackdropRacing;
    if (!FrBackdropRacing && !FrTrackEditorActive() && GameSettings.GameType != GAMETYPE_TESTDRIVE)
        g_pTitleScreenCamera->Update();

    // Animate menus and handle input
    MoveResizeMenu();
    ProcessMenuInput();

    // Draw menu
    if (activeMenu != NULL) {
        if (!(activeMenu->dwFlags & MENU_CUSTOM_DRAW))
            DrawMenuTitle();
        DrawMenu();
    }

    if (!activeMenu || !(activeMenu->dwFlags & MENU_CUSTOM_DRAW))
        DrawMenuLogo();
}

//-----------------------------------------------------------------------------
// Name: DrawMenuLogo()
// Desc: Draws the Re-volt logo
//-----------------------------------------------------------------------------
void FrMenuHeader::DrawMenuLogo() {
    static FLOAT fLogoFadeTimer = 0.0f;

    // Fade timing
    fLogoFadeTimer += g_bShowMenuLogo ? TimeStep : -TimeStep;

    if (fLogoFadeTimer < 0.0f)
        fLogoFadeTimer = 0.0f;
    else if (fLogoFadeTimer > MENU_LOGO_FADE_TIME)
        fLogoFadeTimer = MENU_LOGO_FADE_TIME;

    // Draw the logo
    if (fLogoFadeTimer > 0.0f)
        DrawDemoLogo(fLogoFadeTimer / MENU_LOGO_FADE_TIME, 1);
}

// Exercise the real Select dispatch on every value row, including wrapping and separators.
void FrTestMenuSelectorNavigation(long expectedCount) {
    auto* h = g_pMenuHeader;
    auto* menu = h->activeMenu;
    const auto oldIndex = menu->CurrentItemIndex;
    const auto oldHandler = menu->InputFunc;
    DWORD savedInputs[4];
    for (int i = 0; i < 4; ++i) savedInputs[i] = g_Controllers[i].dwMenuInput;
    menu->InputFunc = [](FrMenuHeader*, DWORD) -> BOOL {
        throw std::runtime_error("Select reached a value-changing handler");
    };
    long checked = 0;
    for (int row = 0; row < h->menuItemCount; ++row) {
        if (!(h->menuItems[row]->ActiveFlags & MENU_ITEM_SELECTABLE) ||
            !FrMenuItemIsValueSelector(h->menuItems[row])) continue;
        int next = row;
        do { next = (next + 1) % h->menuItemCount; }
        while (!(h->menuItems[next]->ActiveFlags & MENU_ITEM_SELECTABLE));
        menu->CurrentItemIndex = row;
        for (auto& controller : g_Controllers) controller.dwMenuInput = MENU_INPUT_CODE_A_BUTTON;
        h->ProcessMenuInput();
        if (menu->CurrentItemIndex != next || h->activeMenu != menu)
            throw std::runtime_error("Select did not advance to the next selectable row");
        ++checked;
    }
    menu->InputFunc = oldHandler;
    menu->CurrentItemIndex = oldIndex;
    h->highlightedMenuItem = h->menuItems[oldIndex];
    for (int i = 0; i < 4; ++i) g_Controllers[i].dwMenuInput = savedInputs[i];
    if (checked != expectedCount) throw std::runtime_error("Unexpected value selector count");
    printf("PASS Select advances on %ld value selectors without calling their value handlers\n", checked);
}
