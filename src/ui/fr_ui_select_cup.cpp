//-----------------------------------------------------------------------------
// File: fr_ui_select_cup.cpp
//
// Desc:
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h"
#include "ui/fr_ui_text.h" // BeginTextState
#include "math/fr_math_geometry.h"
#include "render/fr_render_particles.h"
#include "render/fr_render_models.h"
#include "object/fr_object_antenna.h"
#include "physics/fr_physics_collision.h"
#include "physics/fr_physics_rigid_body.h"
#include "vehicle/fr_vehicle_car.h"
#include "vehicle/fr_vehicle_controls.h"
#include "object/fr_object_registry.h"
#include "render/fr_render_lighting.h"
#include "object/fr_object_factory.h"
#include "race/fr_race_players.h"
#include "nav/fr_nav_dispatch.h"
#include "nav/fr_nav_player_setup.h"
#include "editor/fr_editor_object.h"
#include "render/fr_render_objects.h"
#include "physics/fr_physics_motion.h"
#include "system/fr_system_timing.h"
#include "render/fr_render_visibility.h"
#include "render/fr_render_sparks.h"
#include "physics/fr_physics_force_fields.h"
#include "object/fr_object_weapons.h"
#include "input/fr_input_device.h"
#include "ui/fr_ui_menu_draw.h"
#include "race/fr_race_start_grid.h"
#include "object/fr_object_pickups.h"
#include "sound/fr_sound_effect_engine.h"

#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_race_overview.h"
#include "ui/fr_ui_select_cup.h"

#define MENU_CUPSELECT_XPOS 100
#define MENU_CUPSELECT_YPOS 150

static void CreateCupSelectMenu(FrMenuHeader* menuHeader, MENU* menu);
static BOOL SelectNextCup(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static BOOL SelectPreviousCup(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static BOOL CupSelectBronzeCup(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static BOOL CupSelectSilverCup(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static BOOL CupSelectGoldCup(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);
static BOOL CupSelectPlatinumCup(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem);

static void DrawCupLocked(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem, int itemIndex);

////////////////////////////////////////////////////////////////
//
// Cup Select Menu
//
////////////////////////////////////////////////////////////////
extern MENU Menu_CupSelect = {
    TEXT_CHOOSECUP,
    MENU_DEFAULT,        // Menu type
    CreateCupSelectMenu, // Create menu function
    NULL,                // Input handler function
    NULL,                // Menu draw function
    MENU_CUPSELECT_XPOS, // X coord
    MENU_CUPSELECT_YPOS, // Y Coord
};

// Bronze Cup
FrMenuItem MenuItem_BronzeCup = {
    TEXT_BRONZECUP, // Text label index

    0,              // Space needed to draw item data
    &Menu_Overview, // Data
    NULL,           // Draw Function

    SelectPreviousCup,  // Up Action
    SelectNextCup,      // Down Action
    SelectPreviousCup,  // Left Action
    SelectNextCup,      // Right Action
    MenuGoBack,         // Back Action
    CupSelectBronzeCup, // Forward Action
};

// Silver Cup
FrMenuItem MenuItem_SilverCup = {
    TEXT_SILVERCUP, // Text label index

    0,              // Space needed to draw item data
    &Menu_Overview, // Data
    NULL,           // Draw Function

    SelectPreviousCup,  // Up Action
    SelectNextCup,      // Down Action
    SelectPreviousCup,  // Left Action
    SelectNextCup,      // Right Action
    MenuGoBack,         // Back Action
    CupSelectSilverCup, // Forward Action
};

// Bronze Cup
FrMenuItem MenuItem_GoldCup = {
    TEXT_GOLDCUP, // Text label index

    0,              // Space needed to draw item data
    &Menu_Overview, // Data
    NULL,           // Draw Function

    SelectPreviousCup, // Up Action
    SelectNextCup,     // Down Action
    SelectPreviousCup, // Left Action
    SelectNextCup,     // Right Action
    MenuGoBack,        // Back Action
    CupSelectGoldCup,  // Forward Action
};

// Bronze Cup
FrMenuItem MenuItem_PlatinumCup = {
    TEXT_PLATINUMCUP, // Text label index

    0,              // Space needed to draw item data
    &Menu_Overview, // Data
    NULL,           // Draw Function

    SelectPreviousCup,    // Up Action
    SelectNextCup,        // Down Action
    SelectPreviousCup,    // Left Action
    SelectNextCup,        // Right Action
    MenuGoBack,           // Back Action
    CupSelectPlatinumCup, // Forward Action
};

// Create
void CreateCupSelectMenu(FrMenuHeader* menuHeader, MENU* menu) {
    // add menu items
    menuHeader->AddMenuItem(&MenuItem_BronzeCup);
    menuHeader->AddMenuItem(&MenuItem_SilverCup);
    menuHeader->AddMenuItem(&MenuItem_GoldCup);
    menuHeader->AddMenuItem(&MenuItem_PlatinumCup);

    // disable 'ungot' cups

    if (Version == VERSION_RELEASE) {
        if (IsCupCompleted(RACE_CLASS_BRONZE)) {
            MenuItem_SilverCup.DrawFunc = NULL;
        } else {
            MenuItem_SilverCup.ActiveFlags = MENU_ITEM_SELECTABLE;
            MenuItem_SilverCup.DrawFunc = DrawCupLocked;
        }
        if (IsCupCompleted(RACE_CLASS_SILVER)) {
            MenuItem_GoldCup.DrawFunc = NULL;
        } else {
            MenuItem_GoldCup.ActiveFlags = MENU_ITEM_SELECTABLE;
            MenuItem_GoldCup.DrawFunc = DrawCupLocked;
        }
        if (IsCupCompleted(RACE_CLASS_GOLD)) {
            MenuItem_PlatinumCup.DrawFunc = NULL;
        } else {
            MenuItem_PlatinumCup.ActiveFlags = MENU_ITEM_SELECTABLE;
            MenuItem_PlatinumCup.DrawFunc = DrawCupLocked;
        }
    }
}

BOOL SelectPreviousCup(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    if (TRUE == SelectPreviousMenuItem(menuHeader, menu, menuItem)) {
        // Put the camera on the right trophy
        g_pTitleScreenCamera->SetNewPos((short)(TITLESCREEN_CAMPOS_TROPHY1 + menu->CurrentItemIndex));
        return TRUE;
    }
    return FALSE;
}

BOOL SelectNextCup(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    if (TRUE == SelectNextMenuItem(menuHeader, menu, menuItem)) {
        // Put the camera on the right trophy
        g_pTitleScreenCamera->SetNewPos((short)(TITLESCREEN_CAMPOS_TROPHY1 + menu->CurrentItemIndex));
        return TRUE;
    }
    return FALSE;
}

// Utility
BOOL CupSelectBronzeCup(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    gTitleScreenVars.CupType = (long)RACE_CLASS_BRONZE;
    MenuGoForward(menuHeader, menu, menuItem);
    return TRUE;
}

BOOL CupSelectSilverCup(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    gTitleScreenVars.CupType = (long)RACE_CLASS_SILVER;
    MenuGoForward(menuHeader, menu, menuItem);
    return TRUE;
}

BOOL CupSelectGoldCup(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    gTitleScreenVars.CupType = (long)RACE_CLASS_GOLD;
    MenuGoForward(menuHeader, menu, menuItem);
    return TRUE;
}

BOOL CupSelectPlatinumCup(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem) {
    gTitleScreenVars.CupType = (long)RACE_CLASS_SPECIAL;
    MenuGoForward(menuHeader, menu, menuItem);
    return TRUE;
}

/////////////////////////////////////////////////////////////////////
//
// Draw Track Name
//
/////////////////////////////////////////////////////////////////////
void DrawCupLocked(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex) {
    FLOAT xPos, yPos;

    // only if I'm selected

    if (itemIndex != pMenu->CurrentItemIndex)
        return;

    // flash locked message

    if (!(TIME2MS(TimerCurrent) & 128)) {
        xPos = menuHeader->m_XPos;
        yPos = menuHeader->m_YPos;

        xPos = (640 - 6 * (FLOAT)(MENU_TEXT_WIDTH)) / 2;
        yPos = (480 - (FLOAT)(MENU_TEXT_HEIGHT)) / 2;
        DrawSpruBox(gMenuWidthScale * (xPos - MENU_TEXT_HSKIP), gMenuHeightScale * (yPos - MENU_TEXT_VSKIP),
                    gMenuWidthScale * (6 * MENU_TEXT_WIDTH + MENU_TEXT_HSKIP * 2),
                    gMenuHeightScale * (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP * 2), SPRU_COL_RANDOM, 0);

        BeginTextState();
        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_HILITE, TEXT_TABLE(TEXT_TRACK_LOCKED));
    }
}
