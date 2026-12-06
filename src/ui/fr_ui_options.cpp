#include "platform/fr_platform_bitmap_loader.h"
#include "system/fr_system_startup_settings.h"
#include "render/fr_render_hud_settings.h"
#include "nav/fr_nav_route_guide.h"
#include "input/fr_input_yaw_settings.h"
#include "camera/fr_camera_weapon_view.h"
//-----------------------------------------------------------------------------

// File: fr_ui_options.cpp

//

// Desc:

//

// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998

// Copyright (c) BirdSentinel

//-----------------------------------------------------------------------------

#include "system/fr_system_engine.h"

#include "level/fr_level_multiplayer_catalogue.h"
#include "race/fr_race_backdrop.h"

#include "system/fr_system_globals.h"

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

#include "race/fr_race_start_grid.h"

#include "object/fr_object_pickups.h"

#include "sound/fr_sound_effect_engine.h"

#include "system/fr_system_configuration_reader.h"

#include "sound/fr_sound_music.h"

#include "system/fr_system_settings.h"

#include "ui/fr_ui_credits.h"

#include "race/fr_race_loop.h"

#include "render/fr_render_hud.h"

#include "ui/fr_ui_text.h"

#ifndef FREEVOLT_OFFLINE

#include "sound/fr_sound_voice_manager.h"

#endif

#include "ui/fr_ui_menu.h"

#include "ui/fr_ui_title_screen.h"

#include "ui/fr_ui_state_engine.h"

#include "ui/fr_ui_menu_draw.h"

#include "ui/fr_ui_menu_text.h"

#include "ui/fr_ui_confirm.h"

#include "ui/fr_ui_options.h"

#include "ui/fr_ui_select_race_mode.h"

#ifndef FREEVOLT_OFFLINE

#include "network/fr_network_service_compat.h"

#endif

extern MENU Menu_Gallery; // This should be in gallery.h

#define MENU_INGAME_XPOS 100

#define MENU_INGAME_YPOS 150

#define MENU_OPTIONS_XPOS 100

#define MENU_OPTIONS_YPOS 150

#define MENU_SETTINGS_XPOS 100

#define MENU_SETTINGS_YPOS 150

#define MENU_RENDERSETTINGS_XPOS 100

#define MENU_RENDERSETTINGS_YPOS 150

#define MENU_VIDEOOPTIONS_XPOS 100

#define MENU_VIDEOOPTIONS_YPOS 150

#define MENU_AUDIOSETTINGS_XPOS 100

#define MENU_AUDIOSETTINGS_YPOS 150

#define MENU_CONTROLLER_XPOS 100

#define MENU_CONTROLLER_YPOS 150

#define MENU_CONTROLSELECT_XPOS 100

#define MENU_CONTROLSELECT_YPOS 150

static VOID CreateOptionsMenu(FrMenuHeader* menuHeader, MENU* pMenu);

static BOOL HandleOptionsMenu(FrMenuHeader* menuHeader, DWORD dwInput);
extern void FrSaveOptionsSettings();

static VOID CreateGameSettingsMenu(FrMenuHeader* menuHeader, MENU* pMenu);

static BOOL HandleGameSettingsMenu(FrMenuHeader* menuHeader, DWORD dwInput);

static void CreateVideoSettingsMenu(FrMenuHeader* menuHeader, MENU* pMenu);

static void CreateRenderSettingsMenu(FrMenuHeader* menuHeader, MENU* pMenu);

static void CreateAudioSettingsMenu(FrMenuHeader* menuHeader, MENU* pMenu);

static void CreateControllerConfigMenu(FrMenuHeader* menuHeader, MENU* pMenu);

static void CreateControllerMenu(FrMenuHeader* menuHeader, MENU* pMenu);

static BOOL SelectPrevVideoMode(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL SelectNextVideoMode(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL DecreaseBrightness(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL IncreaseBrightness(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL DecreaseContrast(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL IncreaseContrast(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL ToggleAntiAliasOff(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL ToggleAntiAliasOn(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL ToggleVsyncOff(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL ToggleVsyncOn(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL ToggleShowFPSOff(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL ToggleShowFPSOn(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL ToggleWireFrameOff(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL ToggleWireFrameOn(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL NextTextureFilter(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL PrevTextureFilter(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL PrevMipMapLevel(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL NextMipMapLevel(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static void DrawSmokeLevel(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex);

static void DrawMusicVolume(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex);

static void DrawMusicOnOff(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex);

static void DrawSFXVolume(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex);

static void DrawVoiceMaskItem(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex);

static BOOL PreviousVoiceMask(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL NextVoiceMask(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL MenuSetControlsDefault(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL MenuControlConfigBack(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL IncreaseControlMethod(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL DecreaseControlMethod(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL IncreaseControllerPlayerNum(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

static BOOL DecreaseControllerPlayerNum(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

extern void DrawVideoMode(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex);

extern void DrawSpeedUnits(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex);

extern void DrawDrawDist(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex);

extern void DrawTextureFilter(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex);

extern void DrawMipMapLevel(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex);

extern void DrawWireFrame(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex);

extern void DrawParticleLevel(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex);

extern void DrawControllerConfigure(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem,
                                    int itemIndex);

extern void DrawGhostType(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex);

static void DrawControllerType(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex);

WCHAR* DrawDistStrings[] =

    {

        L"Lowest",

        L"Low",

        L"Medium",

        L"High",

        L"Highest",

};

WCHAR* TextureFilterStrings[] =

    {

        L"Point",

        L"Linear",

        L"Anisotropic",

};

WCHAR* ParticleStrings[] =

    {

        L"None",

        L"Some",

        L"Lots",

};

WCHAR* MipMapStrings[] =

    {

        L"None",

        L"Point",

        L"Linear",

};

////////////////////////////////////////////////////////////////

//

// Options menu

//

////////////////////////////////////////////////////////////////

extern MENU Menu_Options =

    {

        TEXT_OPTIONS,

        MENU_DEFAULT | MENU_CENTRE_X, // Menu type

        CreateOptionsMenu, // Create menu function

        HandleOptionsMenu, // Input handler function

        NULL, // Menu draw function

        MENU_OPTIONS_XPOS, // X coord

        MENU_OPTIONS_YPOS, // Y Coord

};

// Create

void CreateOptionsMenu(FrMenuHeader* menuHeader, MENU* pMenu)

{

    // add menu items

    menuHeader->AddMenuItem(TEXT_GAMESETTINGS);

    menuHeader->AddMenuItem(TEXT_AUDIOSETTINGS);
    menuHeader->AddMenuItem(TEXT_VIDEOSETTINGS);
    menuHeader->AddMenuItem(TEXT_CONTROLLERSETTINGS);
    menuHeader->AddMenuItem(L"Frontend");
}

BOOL HandleOptionsMenu(FrMenuHeader* menuHeader, DWORD dwInput)

{

    switch (dwInput)

    {

        case MENU_INPUT_UP:

            return SelectPreviousMenuItem(menuHeader, menuHeader->activeMenu, NULL);

        case MENU_INPUT_DOWN:

            return SelectNextMenuItem(menuHeader, menuHeader->activeMenu, NULL);

        case MENU_INPUT_BACK:

            FrSaveOptionsSettings();
            g_OptionsStateEngine.Return(STATEENGINE_TERMINATED);

            return TRUE;

        case MENU_INPUT_SELECT:

            if (menuHeader->activeMenu->CurrentItemIndex == 4) {
                extern MENU FrFrontendMenu;
                menuHeader->SetNextMenu(&FrFrontendMenu);
                return TRUE;
            }

            switch (menuHeader->menuItems[menuHeader->activeMenu->CurrentItemIndex]->TextIndex)

            {

                    //              case TEXT_BESTTRIALTIMES:

                    //                    g_pActiveStateEngine->Call( &g_BestTimesStateEngine );

                    //                    return TRUE;

                    //              case TEXT_PROGRESSTABLE:

                    //                    g_pActiveStateEngine->Call( &g_ProgressTableStateEngine );

                    //                    return TRUE;

                case TEXT_GAMESETTINGS:

                    menuHeader->SetNextMenu(&Menu_GameSettings);

                    return TRUE;

                case TEXT_VIDEOSETTINGS:

                    extern MENU FrVideoMenu;
                    menuHeader->SetNextMenu(&FrVideoMenu);

                    return TRUE;

                case TEXT_AUDIOSETTINGS:

                    menuHeader->SetNextMenu(&Menu_AudioSettings);

                    return TRUE;

                case TEXT_CONTROLLERSETTINGS:

                    extern MENU FrControlsMenu;
                    menuHeader->SetNextMenu(&FrControlsMenu);

                    return TRUE;

                    //                case TEXT_GALLERY:

                    //                    pMenuHeader->SetNextMenu( &Menu_Gallery );

                    //                    return TRUE;

                    //                case TEXT_CREDITS:

                    //                    SetRaceCredits();

                    //                    return TRUE;
            }
    }

    return FALSE;
}

// Utility

void SetRaceCredits()

{

    GameSettings.GameType = GAMETYPE_DEMO;

    g_bTitleScreenRunDemo = TRUE;

    InitCreditStateActive();

    DemoTimeout = 0.0f;

    g_pMenuHeader->SetNextMenu(NULL);
}

////////////////////////////////////////////////////////////////

//

// Game Settings Menu

//

////////////////////////////////////////////////////////////////

extern MENU Menu_GameSettings =

    {

        TEXT_GAMESETTINGS,

        MENU_DEFAULT | MENU_CENTRE_X, // Menu type

        CreateGameSettingsMenu, // Create menu function

        HandleGameSettingsMenu, // Input handler function

        NULL, // Menu draw function

        MENU_SETTINGS_XPOS, // X coord

        100, // Leave room for the settings help dialog below the expanded list

};

// Data

SLIDER_DATA_LONG NumberOfCarsSlider =

    {

        &gTitleScreenVars.numberOfCars,

        2,
        MAX_RACE_CARS,
        1,

        FALSE,
        TRUE,

};

SLIDER_DATA_LONG NumberOfLapsSlider =

    {

        &gTitleScreenVars.numberOfLaps,

        MIN_RACE_LAPS,
        MAX_RACE_LAPS,
        1,

        FALSE,
        TRUE,

};

SLIDER_DATA_LONG PlayModeSlider =

    {

        &gTitleScreenVars.playMode,

        0,
        MODE_KIDS,
        1,

        FALSE,
        TRUE,

};

SLIDER_DATA_LONG SpeedUnitsSlider =

    {

        &SpeedUnits,

        0,           SPEED_NTYPES - 1,
        1,

        FALSE,       FALSE,

};

// Game Settings - # cars

FrMenuItem MenuItem_NumberOfCars =

    {

        TEXT_NUMBEROFCARS, // Text label index

        MENU_DATA_WIDTH_INT, // Space needed to draw item data

        &NumberOfCarsSlider, // Data

        DrawSliderDataLong, // Draw Function

};

// Game Settings - # laps

FrMenuItem MenuItem_NumberOfLaps =

    {

        TEXT_NUMBEROFLAPS, // Text label index

        MENU_DATA_WIDTH_INT, // Space needed to draw item data

        &NumberOfLapsSlider, // Data

        DrawSliderDataLong, // Draw Function

};

// Game Settings - Random cars

FrMenuItem MenuItem_RandomCars =

    {

        TEXT_RANDOM_CARS, // Text label index

        0, // Space needed to draw item data

        &gTitleScreenVars.RandomCars, // Data

        DrawMenuDataOnOff, // Draw Function

};

// Game Settings - Random track

FrMenuItem MenuItem_RandomTrack =

    {

        TEXT_RANDOM_TRACK, // Text label index

        0, // Space needed to draw item data

        &gTitleScreenVars.RandomTrack, // Data

        DrawMenuDataOnOff, // Draw Function

};

// Game Settings - pickups

FrMenuItem MenuItem_Pickups =

    {

        TEXT_PICKUPS, // Text label index

        MENU_DATA_WIDTH_BOOL, // Space needed to draw item data

        &gTitleScreenVars.pickUps, // Data

        DrawMenuDataOnOff, // Draw Function

};

// Game Settings - Speed units

FrMenuItem MenuItem_SpeedUnits =

    {

        TEXT_UNITS, // Text label index

        12.0f * MENU_TEXT_WIDTH, // Space needed to draw item data

        &SpeedUnitsSlider, // Data

        DrawSpeedUnits, // Draw Function

};

// Game Settings - Local Ghost?

FrMenuItem MenuItem_GhostType =

    {

        TEXT_GHOSTTYPE, // Text label index

        12.0f * MENU_TEXT_WIDTH, // Space needed to draw item data

        &gTitleScreenVars.LocalGhost, // Data

        DrawGhostType, // Draw Function

};

//// Game Settings - Reset Progress Table

// MENU_ITEM MenuItem_ResetProgressTable =

//{

//    TEXT_RESETPROGRESSTABLE,                // Text label index

//    0,                                      // Space needed to draw item data

//    NULL,                                   // Data

//    NULL,                                   // Draw Function

//};

//// Game Settings - Save CarInfo (Dev only)

// MENU_ITEM MenuItem_SaveCarInfoSingle =

//{

//    TEXT_SAVECARINFOSINGLE,                 // Text label index

//    0,                                      // Space needed to draw item data

//    NULL,                                   // Data

//    NULL,                                   // Draw Function

//};

//$END_REMOVAL

// MENU_ITEM MenuItem_SaveCarInfoMultiple =

//{

//    TEXT_SAVECARINFOMULTIPLE,               // Text label index

//    0,                                      // Space needed to draw item data

//    NULL,                                   // Data

//    NULL,                                   // Draw Function

//};

//$END_REMOVAL

// Create Game settings menu

static void DrawStartupIntroSetting(FrMenuHeader* h, MENU* m, FrMenuItem*, int row) {
    DrawMenuTextWithArrows(m->CurrentItemIndex==row,h->m_XPos+h->m_ItemTextWidth+MENU_TEXT_GAP,
        h->m_YPos+row*(MENU_TEXT_HEIGHT+MENU_TEXT_VSKIP),MENU_TEXT_RGB_NORMAL,
        TEXT_TABLE(FrStartupIntro?TEXT_ON:TEXT_OFF),h->m_ItemDataWidth);
}

void CreateGameSettingsMenu(FrMenuHeader* menuHeader, MENU* pMenu)

{

    // Calc max data width for the menuitems

    MenuItem_RandomCars.DataWidth =
        CalcMaxStringWidth(2, &TEXT_TABLE(TEXT_ON)) + g_pFont->GetTextWidth(L" >");
    ;

    MenuItem_Pickups.DataWidth = CalcMaxStringWidth(2, &TEXT_TABLE(TEXT_ON)) + g_pFont->GetTextWidth(L" >");
    ;

    MenuItem_SpeedUnits.DataWidth =
        CalcMaxStringWidth(SPEED_NTYPES, &TEXT_TABLE(TEXT_MPH)) + g_pFont->GetTextWidth(L" >");
    ;

    // add menu items









    menuHeader->AddMenuItem(&MenuItem_SpeedUnits);
    MenuItem_SpeedUnits.ActiveFlags |= MENU_ITEM_VALUE_SELECTOR;

    FrAddRouteGuideSettings(menuHeader);
    FrAddWeaponCameraSetting(menuHeader);
    FrAddHudSettings(menuHeader);
    menuHeader->AddMenuItem(L"Startup intro");
    menuHeader->menuItems[menuHeader->menuItemCount-1]->DrawFunc=DrawStartupIntroSetting;
    menuHeader->menuItems[menuHeader->menuItemCount-1]->ActiveFlags |= MENU_ITEM_VALUE_SELECTOR;
    FrAddYawSteeringSetting(menuHeader);
    FrAddSplitLayoutSetting(menuHeader);

    // clear secrets?

    if (gConfirmMenuReturnVal == CONFIRM_YES)

    {

        StarList.NumFound = 0;

        ZeroMemory(&LevelSecrets, sizeof(LevelSecrets));

        // InitDefaultLevels();

        // SetAllCarSelect();
    }

    SetConfirmMenuStrings(TEXT_TABLE(TEXT_MENU_CONFIRM_GENERIC), TEXT_TABLE(TEXT_MENU_CONFIRM_REALLY),
                          TEXT_TABLE(TEXT_MENU_CONFIRM_PRETEND), CONFIRM_NO);

    // save carinfo

    if (Version == VERSION_DEV)

    {

        //          pMenuHeader->AddMenuItem( &MenuItem_SaveCarInfoMultiple);   // GAZZA
    }
}

BOOL HandleGameSettingsMenu(FrMenuHeader* menuHeader, DWORD dwInput)

{
    if (FrHandleRouteGuideSettings(menuHeader, dwInput) || FrHandleWeaponCameraSetting(menuHeader, dwInput) ||
        FrHandleHudSettings(menuHeader, dwInput) || FrHandleYawSteeringSetting(menuHeader, dwInput))
        return TRUE;
    if(menuHeader->highlightedMenuItem->DrawFunc==DrawStartupIntroSetting &&
       (dwInput==MENU_INPUT_LEFT || dwInput==MENU_INPUT_RIGHT || dwInput==MENU_INPUT_SELECT)) {
        FrStartupIntro=!FrStartupIntro;
        return TRUE;
    }
    switch (menuHeader->highlightedMenuItem->TextIndex)

    {

        case TEXT_NUMBEROFCARS:

        case TEXT_NUMBEROFLAPS:

        case TEXT_UNITS:

            if (dwInput == MENU_INPUT_LEFT)
                return DecreaseSliderDataLong(menuHeader, menuHeader->activeMenu,
                                              menuHeader->highlightedMenuItem);

            if (dwInput == MENU_INPUT_RIGHT)
                return IncreaseSliderDataLong(menuHeader, menuHeader->activeMenu,
                                              menuHeader->highlightedMenuItem);

            break;

        case TEXT_RANDOM_CARS:

        case TEXT_RANDOM_TRACK:

        case TEXT_PICKUPS:

            if (dwInput == MENU_INPUT_LEFT)
                return ToggleMenuDataOff(menuHeader, menuHeader->activeMenu, menuHeader->highlightedMenuItem);

            if (dwInput == MENU_INPUT_RIGHT)
                return ToggleMenuDataOn(menuHeader, menuHeader->activeMenu, menuHeader->highlightedMenuItem);

            break;

            //        case TEXT_RESETPROGRESSTABLE:

            //            if( dwInput == MENU_INPUT_SELECT )

            //            {

            //                pMenuHeader->SetNextMenu( &Menu_ConfirmYesNo );

            //                return TRUE;

            //            }

            //            break;

            //      case TEXT_SAVECARINFOSINGLE:

            //          if( dwInput == MENU_INPUT_SELECT )

            //          {

            //              WriteAllCarInfoSingle( CarInfo, NCarTypes, "AllCarInfo.txt" );

            //              return TRUE;

            //          }

            //          break;

            //      case TEXT_SAVECARINFOMULTIPLE:

            //          if( dwInput == MENU_INPUT_SELECT )

            //          {

            //              WriteAllCarInfoMultiple( CarInfo, NCarTypes );

            //              return TRUE;

            //          }

            //          break;
    }

    switch (dwInput)

    {

        case MENU_INPUT_UP:

            return SelectPreviousMenuItem(menuHeader, menuHeader->activeMenu,
                                          menuHeader->highlightedMenuItem);

        case MENU_INPUT_DOWN:

            return SelectNextMenuItem(menuHeader, menuHeader->activeMenu, menuHeader->highlightedMenuItem);

        case MENU_INPUT_BACK:

            return MenuGoBack(menuHeader, menuHeader->activeMenu, menuHeader->highlightedMenuItem);
    }

    return FALSE;
}

////////////////////////////////////////////////////////////////

//

// Video Options

//

////////////////////////////////////////////////////////////////

extern MENU Menu_VideoSettings =

    {

        TEXT_VIDEOSETTINGS,

        MENU_DEFAULT | MENU_CENTRE_X, // Menu type

        CreateVideoSettingsMenu, // Create menu function

        NULL, // Input handler function

        NULL, // Menu draw function

        MENU_VIDEOOPTIONS_XPOS, // X coord

        MENU_VIDEOOPTIONS_YPOS, // Y Coord

};

// Data

unsigned long gBrightness;

unsigned long gContrast;

SLIDER_DATA_ULONG BrightnessSlider =

    {

        &gBrightness,

        0,
        100,
        1,

        TRUE,
        TRUE,

};

SLIDER_DATA_ULONG ContrastSlider =

    {

        &gContrast,

        0,          100,  1,

        TRUE,       TRUE,

};

// Video Settings - Mode

FrMenuItem MenuItem_VideoMode =

    {

        TEXT_SCREENRES, // Text label index

        MENU_DATA_WIDTH_TEXT, // Space needed to draw item data

        NULL, // Data

        DrawVideoMode, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        SelectPrevVideoMode, // Left Action

        SelectNextVideoMode, // Right Action

        MenuGoBack, // Back Action

        NULL, // Forward Action

};

// Video Settings - Brightness

FrMenuItem MenuItem_Brightness =

    {

        TEXT_BRIGHTNESS, // Text label index

        MENU_DATA_WIDTH_INT, // Space needed to draw item data

        &BrightnessSlider, // Data

        DrawSliderDataULong, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        DecreaseBrightness, // Left Action

        IncreaseBrightness, // Right Action

        MenuGoBack, // Back Action

        NULL, // Forward Action

};

// Video Settings - Contrast

FrMenuItem MenuItem_Contrast =

    {

        TEXT_CONTRAST, // Text label index

        MENU_DATA_WIDTH_INT, // Space needed to draw item data

        &ContrastSlider, // Data

        DrawSliderDataULong, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        DecreaseContrast, // Left Action

        IncreaseContrast, // Right Action

        MenuGoBack, // Back Action

        NULL, // Forward Action

};

// Video Settings - RenderSettings

FrMenuItem MenuItem_RenderSettings =

    {

        TEXT_RENDERSETTINGS, // Text label index

        0, // Space needed to draw item data

        &Menu_RenderSettings, // Data

        NULL, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        NULL, // Left Action

        NULL, // Right Action

        MenuGoBack, // Back Action

        MenuGoForward, // Forward Action

};

// Create

void CreateVideoSettingsMenu(FrMenuHeader* menuHeader, MENU* pMenu)

{

    MenuItem_VideoMode.DataWidth = MENU_DATA_WIDTH_SLIDER + g_pFont->GetTextWidth(L" 100%");

    menuHeader->AddMenuItem(&MenuItem_VideoMode, MENU_ITEM_INACTIVE);

    if ((GammaFlag != GAMMA_UNAVAILABLE) && (GammaFlag != GAMMA_AUTO))

    {

        menuHeader->AddMenuItem(&MenuItem_Brightness);

        menuHeader->AddMenuItem(&MenuItem_Contrast);
    }

    menuHeader->AddMenuItem(&MenuItem_RenderSettings);

    gBrightness = ((RegistrySettings.Brightness - 32) * 100) / (512 - 32);

    gContrast = ((RegistrySettings.Contrast - 32) * 100) / (512 - 32);
}

BOOL SelectPrevVideoMode(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    // dont remove this function yet; probably want to support more modes eventually!!

    RegistrySettings.ScreenWidth = 640;

    RegistrySettings.ScreenHeight = 480;

    RegistrySettings.ScreenBpp = 32;

    return TRUE;
}

BOOL SelectNextVideoMode(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    // dont remove this function yet; probably want to support more modes eventually!!

    RegistrySettings.ScreenWidth = 640;

    RegistrySettings.ScreenHeight = 480;

    RegistrySettings.ScreenBpp = 32;

    return TRUE;
}

BOOL DecreaseBrightness(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    if (TRUE == DecreaseSliderDataULong(menuHeader, pMenu, menuItem))

    {

        RegistrySettings.Brightness = 32 + (gBrightness * (512 - 32)) / 100;

        SetGamma(RegistrySettings.Brightness, RegistrySettings.Contrast);

        return TRUE;
    }

    return FALSE;
}

BOOL IncreaseBrightness(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    if (TRUE == IncreaseSliderDataULong(menuHeader, pMenu, menuItem))

    {

        RegistrySettings.Brightness = 32 + (gBrightness * (512 - 32)) / 100;

        SetGamma(RegistrySettings.Brightness, RegistrySettings.Contrast);

        return TRUE;
    }

    return FALSE;
}

BOOL DecreaseContrast(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    if (TRUE == DecreaseSliderDataULong(menuHeader, pMenu, menuItem))

    {

        RegistrySettings.Contrast = 32 + (gContrast * (512 - 32)) / 100;

        SetGamma(RegistrySettings.Brightness, RegistrySettings.Contrast);

        return TRUE;
    }

    return FALSE;
}

BOOL IncreaseContrast(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    if (TRUE == IncreaseSliderDataULong(menuHeader, pMenu, menuItem))

    {

        RegistrySettings.Contrast = 32 + (gContrast * (512 - 32)) / 100;

        SetGamma(RegistrySettings.Brightness, RegistrySettings.Contrast);

        return TRUE;
    }

    return FALSE;
}

////////////////////////////////////////////////////////////////

//

// RenderSettings

//

////////////////////////////////////////////////////////////////

SLIDER_DATA_ULONG DrawDistSlider =

    {

        &RegistrySettings.DrawDist,

        0,
        4,
        1,

        FALSE,
        TRUE,

};

SLIDER_DATA_LONG ParticlesSlider =

    {

        &gTitleScreenVars.sparkLevel,

        0,
        2,
        1,

        FALSE,
        TRUE,

};

SLIDER_DATA_LONG TextureFilterSlider =

    {

        &gTitleScreenVars.textureFilter,

        0,
        2,
        1,

        FALSE,
        TRUE,

};

SLIDER_DATA_LONG MipMapSlider =

    {

        &gTitleScreenVars.mipLevel,

        0,
        2,
        1,

        FALSE,
        TRUE,

};

// Menu

extern MENU Menu_RenderSettings =

    {

        TEXT_RENDERSETTINGS,

        MENU_DEFAULT | MENU_CENTRE_X, // Menu type

        CreateRenderSettingsMenu, // Menu create function

        NULL, // Input handler function

        NULL, // Menu draw function

        MENU_RENDERSETTINGS_XPOS, // X coord

        MENU_RENDERSETTINGS_YPOS, // Y Coord

};

// Render Settings - Draw Dist

FrMenuItem MenuItem_DrawDist =

    {

        TEXT_DRAWDIST, // Text label index

        MENU_DATA_WIDTH_BOOL, // Space needed to draw item data

        &DrawDistSlider, // Data

        DrawDrawDist, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        DecreaseSliderDataULong, // Left Action

        IncreaseSliderDataULong, // Right Action

        MenuGoBack, // Back Action

        NULL, // Forward Action

};

// Render Settings - Reflections

FrMenuItem MenuItem_Reflections =

    {

        TEXT_REFLECTIONS, // Text label index

        MENU_DATA_WIDTH_BOOL, // Space needed to draw item data

        &gTitleScreenVars.reflections, // Data

        DrawMenuDataOnOff, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        ToggleMenuDataOff, // Left Action

        ToggleMenuDataOn, // Right Action

        MenuGoBack, // Back Action

        NULL, // Forward Action

};

// Render Settings - Env Maps

FrMenuItem MenuItem_Shinyness =

    {

        TEXT_SHINYNESS, // Text label index

        MENU_DATA_WIDTH_BOOL, // Space needed to draw item data

        &gTitleScreenVars.shinyness, // Data

        DrawMenuDataOnOff, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        ToggleMenuDataOff, // Left Action

        ToggleMenuDataOn, // Right Action

        MenuGoBack, // Back Action

        NULL, // Forward Action

};

// Render Settings - Lights

FrMenuItem MenuItem_Lights =

    {

        TEXT_LIGHTS, // Text label index

        MENU_DATA_WIDTH_BOOL, // Space needed to draw item data

        &gTitleScreenVars.lights, // Data

        DrawMenuDataOnOff, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        ToggleMenuDataOff, // Left Action

        ToggleMenuDataOn, // Right Action

        MenuGoBack, // Back Action

        NULL, // Forward Action

};

// Render Settings - Instances

FrMenuItem MenuItem_Instances =

    {

        TEXT_INSTANCES, // Text label index

        MENU_DATA_WIDTH_BOOL, // Space needed to draw item data

        &gTitleScreenVars.instances, // Data

        DrawMenuDataOnOff, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        ToggleMenuDataOff, // Left Action

        ToggleMenuDataOn, // Right Action

        MenuGoBack, // Back Action

        NULL, // Forward Action

};

// Render Settings - SkidMarks

FrMenuItem MenuItem_SkidMarks =

    {

        TEXT_SKIDMARKS, // Text label index

        MENU_DATA_WIDTH_BOOL, // Space needed to draw item data

        &gTitleScreenVars.skidmarks, // Data

        DrawMenuDataOnOff, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        ToggleMenuDataOff, // Left Action

        ToggleMenuDataOn, // Right Action

        MenuGoBack, // Back Action

        NULL, // Forward Action

};

// Render Settings - Shadows

FrMenuItem MenuItem_Shadows =

    {

        TEXT_SHADOWS, // Text label index

        MENU_DATA_WIDTH_BOOL, // Space needed to draw item data

        &gTitleScreenVars.shadows, // Data

        DrawMenuDataOnOff, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        ToggleMenuDataOff, // Left Action

        ToggleMenuDataOn, // Right Action

        MenuGoBack, // Back Action

        NULL, // Forward Action

};

// Render Settings - Smoke

FrMenuItem MenuItem_Smoke =

    {

        TEXT_SMOKE, // Text label index

        MENU_DATA_WIDTH_BOOL, // Space needed to draw item data

        &gTitleScreenVars.smoke, // Data

        DrawSmokeLevel, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        ToggleMenuDataOff, // Left Action

        ToggleMenuDataOn, // Right Action

        MenuGoBack, // Back Action

        NULL, // Forward Action

};

// Render Settings - Particles

FrMenuItem MenuItem_Particles =

    {

        TEXT_PARTICLES, // Text label index

        MENU_TEXT_WIDTH * 13, // Space needed to draw item data

        &ParticlesSlider, // Data

        DrawParticleLevel, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        DecreaseSliderDataLong, // Left Action

        IncreaseSliderDataLong, // Right Action

        MenuGoBack, // Back Action

        NULL, // Forward Action

};

// RenderSettings - AntiAlias

FrMenuItem MenuItem_AntiAlias =

    {

        TEXT_ANTIALIAS, // Text label index

        0, // Space needed to draw item data

        &gTitleScreenVars.antialias, // Data

        DrawMenuDataOnOff, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        ToggleAntiAliasOff, // Left Action

        ToggleAntiAliasOn, // Right Action

        MenuGoBack, // Back Action

        NULL, // Forward Action

};

// RenderSettings - Texture Filter

FrMenuItem MenuItem_TextureFilter =

    {

        TEXT_TEXTUREFILTER, // Text label index

        0, // Space needed to draw item data

        &TextureFilterSlider, // Data

        DrawTextureFilter, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        PrevTextureFilter, // Left Action

        NextTextureFilter, // Right Action

        MenuGoBack, // Back Action

        NULL, // Forward Action

};

// RenderSettings - Mip map

FrMenuItem MenuItem_MipMap =

    {

        TEXT_MIPMAP, // Text label index

        0, // Space needed to draw item data

        &MipMapSlider, // Data

        DrawMipMapLevel, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        PrevMipMapLevel, // Left Action

        NextMipMapLevel, // Right Action

        MenuGoBack, // Back Action

        NULL, // Forward Action

};

// RenderSettings - Vsync

FrMenuItem MenuItem_Vsync =

    {

        TEXT_VSYNC, // Text label index

        0, // Space needed to draw item data

        &RegistrySettings.Vsync, // Data

        DrawMenuDataOnOff, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        ToggleVsyncOff, // Left Action

        ToggleVsyncOn, // Right Action

        MenuGoBack, // Back Action

        NULL, // Forward Action

};

// RenderSettings - ShowFPS

FrMenuItem MenuItem_ShowFPS =

    {

        TEXT_SHOW_FPS, // Text label index

        0, // Space needed to draw item data

        &RegistrySettings.ShowFPS, // Data

        DrawMenuDataOnOff, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        ToggleShowFPSOff, // Left Action

        ToggleShowFPSOn, // Right Action

        MenuGoBack, // Back Action

        NULL, // Forward Action

};

// In Game Graphics - Wireframe

FrMenuItem MenuItem_WireFrame =

    {

        TEXT_WIREFRAME, // Text label index

        0, // Space needed to draw item data

        NULL, // Data

        DrawWireFrame, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        ToggleWireFrameOff, // Left Action

        ToggleWireFrameOn, // Right Action

        MenuGoBack, // Back Action

        NULL, // Forward Action

};

// Create

void CreateRenderSettingsMenu(FrMenuHeader* menuHeader, MENU* pMenu)

{

    // should we allow FPS counter (and similar options) in shipping versions?  Probably not.

    MenuItem_ShowFPS.DataWidth = CalcMaxStringWidth(2, &gTitleScreen_Text[TEXT_ON]);

    MenuItem_Vsync.DataWidth = CalcMaxStringWidth(2, &gTitleScreen_Text[TEXT_ON]);

    MenuItem_TextureFilter.DataWidth = CalcMaxStringWidth(3, &TextureFilterStrings[0]);

    MenuItem_MipMap.DataWidth = CalcMaxStringWidth(3, &MipMapStrings[0]);

    MenuItem_AntiAlias.DataWidth = CalcMaxStringWidth(2, &gTitleScreen_Text[TEXT_ON]);

    MenuItem_DrawDist.DataWidth = CalcMaxStringWidth(5, &DrawDistStrings[0]);

    MenuItem_Reflections.DataWidth = CalcMaxStringWidth(2, &gTitleScreen_Text[TEXT_ON]);

    MenuItem_SkidMarks.DataWidth = CalcMaxStringWidth(2, &gTitleScreen_Text[TEXT_ON]);

    MenuItem_Particles.DataWidth = CalcMaxStringWidth(3, &ParticleStrings[0]);

    MenuItem_Shadows.DataWidth = CalcMaxStringWidth(2, &gTitleScreen_Text[TEXT_ON]);

    MenuItem_Shinyness.DataWidth = CalcMaxStringWidth(2, &gTitleScreen_Text[TEXT_ON]);

    MenuItem_Lights.DataWidth = CalcMaxStringWidth(2, &gTitleScreen_Text[TEXT_ON]);

    MenuItem_Instances.DataWidth = CalcMaxStringWidth(2, &gTitleScreen_Text[TEXT_ON]);

    menuHeader->AddMenuItem(&MenuItem_ShowFPS);

    menuHeader->AddMenuItem(&MenuItem_Vsync);

    menuHeader->AddMenuItem(&MenuItem_TextureFilter);

    menuHeader->AddMenuItem(&MenuItem_MipMap);

    menuHeader->AddMenuItem(&MenuItem_AntiAlias, MENU_ITEM_INACTIVE);

    menuHeader->AddMenuItem(&MenuItem_DrawDist);

    menuHeader->AddMenuItem(&MenuItem_Reflections);

    menuHeader->AddMenuItem(&MenuItem_SkidMarks);

    menuHeader->AddMenuItem(&MenuItem_Particles);

    menuHeader->AddMenuItem(&MenuItem_Shadows);

    menuHeader->AddMenuItem(&MenuItem_Shinyness);

    menuHeader->AddMenuItem(&MenuItem_Lights);

    menuHeader->AddMenuItem(&MenuItem_Instances);
}

// Utility

BOOL ToggleAntiAliasOff(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    return FALSE;
}

BOOL ToggleAntiAliasOn(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    return FALSE;
}

BOOL ToggleVsyncOff(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    if (FALSE != RegistrySettings.Vsync)

    {

        RegistrySettings.Vsync = FALSE;

        return TRUE;
    }

    return FALSE;
}

BOOL ToggleVsyncOn(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    if (TRUE != RegistrySettings.Vsync)

    {

        RegistrySettings.Vsync = TRUE;

        return TRUE;
    }

    return FALSE;
}

BOOL ToggleShowFPSOff(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    if (FALSE != RegistrySettings.ShowFPS)

    {

        RegistrySettings.ShowFPS = FALSE;

        return TRUE;
    }

    return FALSE;
}

BOOL ToggleShowFPSOn(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    if (TRUE != RegistrySettings.ShowFPS)

    {

        RegistrySettings.ShowFPS = TRUE;

        return TRUE;
    }

    return FALSE;
}

BOOL NextTextureFilter(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    if (TRUE == IncreaseSliderDataLong(menuHeader, pMenu, menuItem))

    {

        DxState.TextureFilter = gTitleScreenVars.textureFilter;

        TEXTUREFILTER_ON();

        return TRUE;
    }

    return FALSE;
}

BOOL PrevTextureFilter(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    if (TRUE == DecreaseSliderDataLong(menuHeader, pMenu, menuItem))

    {

        DxState.TextureFilter = gTitleScreenVars.textureFilter;

        TEXTUREFILTER_ON();

        return TRUE;
    }

    return FALSE;
}

BOOL NextMipMapLevel(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    if (TRUE == IncreaseSliderDataLong(menuHeader, pMenu, menuItem))

    {

        DxState.MipMap = gTitleScreenVars.mipLevel;

        MIPMAP_ON();

        return TRUE;
    }

    return FALSE;
}

BOOL PrevMipMapLevel(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    if (TRUE == DecreaseSliderDataLong(menuHeader, pMenu, menuItem))

    {

        DxState.MipMap = gTitleScreenVars.mipLevel;

        MIPMAP_ON();

        return TRUE;
    }

    return FALSE;
}

BOOL ToggleWireFrameOff(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    if (FALSE != Wireframe)

    {

        //      DxState.Wireframe = D3DFILL_SOLID;

        Wireframe = FALSE;

        return TRUE;
    }

    return FALSE;
}

BOOL ToggleWireFrameOn(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    if (TRUE != Wireframe)

    {

        //      DxState.Wireframe = D3DFILL_WIREFRAME;

        Wireframe = TRUE;

        return TRUE;
    }

    return FALSE;
}

// Utility

void DrawSmokeLevel(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex)

{

    if (gTitleScreenVars.smoke)

        gSmokeDensity = ONE;

    else

        gSmokeDensity = ZERO;

    DrawMenuDataOnOff(menuHeader, pMenu, menuItem, itemIndex);
}

////////////////////////////////////////////////////////////////

//

// Audio Settings

//

////////////////////////////////////////////////////////////////

extern MENU Menu_AudioSettings =

    {

        TEXT_AUDIOSETTINGS,

        MENU_DEFAULT | MENU_CENTRE_X, // Menu type

        CreateAudioSettingsMenu, // Create menu function

        NULL, // Input handler function

        NULL, // Menu draw function

        MENU_AUDIOSETTINGS_XPOS, // X coord

        MENU_AUDIOSETTINGS_YPOS, // Y Coord

};

// Data

SLIDER_DATA_LONG MusicVolumeSlider =

    {

        &gTitleScreenVars.musicVolume,

        0,
        100,
        10,

        TRUE,
        TRUE,

};

SLIDER_DATA_LONG SFXVolumeSlider =

    {

        &gTitleScreenVars.sfxVolume,

        0,
        100,
        10,

        TRUE,
        TRUE,

};

SLIDER_DATA_LONG SFXChannelsSlider =

    {

        (long*)&RegistrySettings.SfxChannels,

        1,
        SFX_MAX_SAMPLES,
        1,

        FALSE,
        TRUE,

};

BOOL AudioMenuGoBack(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem);

// Audio - Music on / off

FrMenuItem MenuItem_MusicOn =

    {

        TEXT_MUSIC_ON, // Text label index

        0, // Space needed to draw item data

        &RegistrySettings.MusicOn, // Data

        DrawMusicOnOff, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        ToggleMenuDataOff, // Left Action

        ToggleMenuDataOn, // Right Action

        AudioMenuGoBack, // Back Action

        NULL, // Forward Action

};

// Audio - Music Vol

FrMenuItem MenuItem_MusicVolume =

    {

        TEXT_MUSICVOLUME, // Text label index

        MENU_DATA_WIDTH_SLIDER + 4 * MENU_TEXT_WIDTH, // Space needed to draw item data

        &MusicVolumeSlider, // Data

        DrawMusicVolume, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        DecreaseSliderDataLong, // Left Action

        IncreaseSliderDataLong, // Right Action

        AudioMenuGoBack, // Back Action

        NULL, // Forward Action

};

// Audio - SFX Vol

FrMenuItem MenuItem_SFXVolume =

    {

        TEXT_SFXVOLUME, // Text label index

        MENU_DATA_WIDTH_SLIDER + 4 * MENU_TEXT_WIDTH, // Space needed to draw item data

        &SFXVolumeSlider, // Data

        DrawSFXVolume, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        DecreaseSliderDataLong, // Left Action

        IncreaseSliderDataLong, // Right Action

        AudioMenuGoBack, // Back Action

        NULL, // Forward Action

};

// Audio - SFX channels

FrMenuItem MenuItem_SfxChannels =

    {

        TEXT_SFX_CHANNELS, // Text label index

        MENU_DATA_WIDTH_INT, // Space needed to draw item data

        &SFXChannelsSlider, // Data

        DrawSliderDataLong, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        DecreaseSliderDataLong, // Left Action

        IncreaseSliderDataLong, // Right Action

        AudioMenuGoBack, // Back Action

        NULL, // Forward Action

};

#ifndef FREEVOLT_OFFLINE

VOICE_MASK_PRESET g_VoiceMaskPresets[] =

    {

        {TEXT_VOICEMASK_NONE, XVOICE_MASK_NONE},

        {TEXT_VOICEMASK_DARKMASTER, XVOICE_MASK_DARKMASTER},

        {TEXT_VOICEMASK_CARTOON, XVOICE_MASK_CARTOON},

        {TEXT_VOICEMASK_BIGGUY, XVOICE_MASK_BIGGUY},

        {TEXT_VOICEMASK_CHILD, XVOICE_MASK_CHILD},

        {TEXT_VOICEMASK_ROBOT, XVOICE_MASK_ROBOT},

        {TEXT_VOICEMASK_WHISPER, XVOICE_MASK_WHISPER},

};

const DWORD g_dwNumVoiceMaskPresets = sizeof(g_VoiceMaskPresets) / sizeof(g_VoiceMaskPresets[0]);

FrMenuItem MenuItem_VoiceMask =

    {

        TEXT_VOICEMASK, // This should be "Voice Mask"

        200.0f,

        &RegistrySettings.VoiceMaskPreset, // Preset value

        DrawVoiceMaskItem, // Custom draw

        SelectPreviousMenuItem, // Up

        SelectNextMenuItem, // Down

        PreviousVoiceMask, // Left

        NextVoiceMask, // Right

        AudioMenuGoBack, // Back

        NULL, // Forward

};

#endif

// Create

void CreateAudioSettingsMenu(FrMenuHeader* menuHeader, MENU* pMenu)

{

    MenuItem_MusicOn.DataWidth =
        CalcMaxStringWidth(2, &gTitleScreen_Text[TEXT_ON]) + g_pFont->GetTextWidth(L" >");

    MenuItem_MusicVolume.DataWidth = MENU_DATA_WIDTH_SLIDER + g_pFont->GetTextWidth(L" 100% >");

    MenuItem_SFXVolume.DataWidth = MENU_DATA_WIDTH_SLIDER + g_pFont->GetTextWidth(L" 100% >");

#ifndef FREEVOLT_OFFLINE

    MenuItem_VoiceMask.DataWidth =
        CalcMaxStringWidth(7, &gTitleScreen_Text[TEXT_VOICEMASK_NONE]) + g_pFont->GetTextWidth(L" >");

#endif

    if (GameSettings.Level == LEVEL_FRONTEND)

        menuHeader->AddMenuItem(&MenuItem_MusicOn);

    menuHeader->AddMenuItem(&MenuItem_MusicVolume);

    menuHeader->AddMenuItem(&MenuItem_SFXVolume);

#ifndef FREEVOLT_OFFLINE

    menuHeader->AddMenuItem(&MenuItem_VoiceMask);

#endif

    pMenu->CurrentItemIndex = 0;

#ifndef FREEVOLT_OFFLINE

    for (DWORD i = 0; i < XGetPortCount(); i++)

    {

        if (g_VoiceManager.IsCommunicatorInserted(i))

        {

            g_VoiceManager.SetLoopback(i, TRUE);
        }
    }

#endif
}

// Utility

BOOL AudioMenuGoBack(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    // Stopping sfx samples

    //----------------------

    // NOTE (JHarding): Not supporting sound effect test

#ifndef FREEVOLT_OFFLINE

    for (DWORD i = 0; i < XGetPortCount(); i++)

    {

        if (g_VoiceManager.IsCommunicatorInserted(i))

        {

            g_VoiceManager.SetLoopback(i, FALSE);
        }
    }

#endif

    MenuGoBack(menuHeader, pMenu, menuItem);

    return TRUE;
}

void DrawMusicOnOff(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex)

{

    // - This is "draw" code, so values should be "set" somewhere else

    // Make sure MusicManager state is in sync w/ registry setting

    if (!RegistrySettings.MusicOn && g_MusicManager.GetStatus() == MM_PLAYING)

    {

        g_MusicManager.Pause();

    }

    else if (RegistrySettings.MusicOn && g_MusicManager.GetStatus() != MM_PLAYING)

    {

        g_MusicManager.Play();
    }

    // Draw the music volume slider

    DrawMenuDataOnOff(menuHeader, pMenu, menuItem, itemIndex);
}

void DrawMusicVolume(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex)

{

    // - This is "draw" code, so values should be "set" somewhere else

    // Set the music volume

#ifdef OLD_AUDIO

    UpdateMusicVol(gTitleScreenVars.musicVolume);

#else // !OLD_AUDIO

    g_MusicManager.SetVolume(gTitleScreenVars.musicVolume);

#endif

    // Draw the music volume slider

    DrawSliderDataLong(menuHeader, pMenu, menuItem, itemIndex);
}

void DrawSFXVolume(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex)

{

    // - This is "draw" code, so values should be "set" somewhere else

    // Set the SFX volume

#ifdef OLD_AUDIO

    UpdateSfxVol(gTitleScreenVars.sfxVolume);

#else // !OLD_AUDIO

    g_SoundEngine.SetVolume(gTitleScreenVars.sfxVolume);

#endif // OLD_AUDIO

    // Draw the SFX volume slider

    DrawSliderDataLong(menuHeader, pMenu, menuItem, itemIndex);
}

#ifndef FREEVOLT_OFFLINE

void DrawVoiceMaskItem(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex)

{

    FLOAT xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;

    FLOAT yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    DrawMenuTextWithArrows((menuItem == menuHeader->highlightedMenuItem) ? TRUE : FALSE,

                           xPos, yPos, MENU_TEXT_RGB_NORMAL,
                           TEXT_TABLE(g_VoiceMaskPresets[*(DWORD*)menuItem->Data].LabelTextID),

                           menuHeader->m_ItemDataWidth);
}

#endif

#ifndef FREEVOLT_OFFLINE

BOOL PreviousVoiceMask(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    DWORD* pPreset = (DWORD*)menuItem->Data;

    if (*pPreset > 0)

        *pPreset -= 1;

    else

        return FALSE;

#ifndef FREEVOLT_OFFLINE

    for (DWORD i = 0; i < XGetPortCount(); i++)

    {

        if (g_VoiceManager.IsCommunicatorInserted(i))

        {

            g_VoiceManager.SetVoiceMask(g_dwSignedInController, g_VoiceMaskPresets[*pPreset].mask);
        }
    }

#endif

    return TRUE;
}

#endif

#ifndef FREEVOLT_OFFLINE

BOOL NextVoiceMask(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    DWORD* pPreset = (DWORD*)menuItem->Data;

    if (*pPreset < g_dwNumVoiceMaskPresets - 1)

        *pPreset += 1;

    else

        return FALSE;

#ifndef FREEVOLT_OFFLINE

    for (DWORD i = 0; i < XGetPortCount(); i++)

    {

        if (g_VoiceManager.IsCommunicatorInserted(i))

        {

            g_VoiceManager.SetVoiceMask(g_dwSignedInController, g_VoiceMaskPresets[*pPreset].mask);
        }
    }

#endif

    return TRUE;
}

#endif

////////////////////////////////////////////////////////////////

//

// Controller config

//

////////////////////////////////////////////////////////////////

KEY LastConfigKey;

long ControllerConfigPick;

// Menu

extern MENU Menu_ControllerConfigure =

    {

        TEXT_CONTROLLERCONFIG,

        MENU_DEFAULT, // Menu type

        CreateControllerConfigMenu, // Create menu function

        NULL, // Input handler function

        NULL, // Menu draw function

        MENU_CONTROLLER_XPOS, // X coord

        MENU_CONTROLLER_YPOS, // Y Coord

};

// Controller - dummy menu entry

FrMenuItem MenuItem_ControllerDummy =

    {

        TEXT_NONE, // Text label index

        0, // Space needed to draw item data

        NULL, // Data

        DrawControllerConfigure, // Draw Function

        NULL, // Up Action

        NULL, // Down Action

        NULL, // Left Action

        NULL, // Right Action

        NULL, // Back Action

        NULL, // Forward Action

};

// Create

void CreateControllerConfigMenu(FrMenuHeader* menuHeader, MENU* pMenu)

{

    ControllerConfigPick = 0;

    LastConfigKey.Index = DIK_RETURN;

    LastConfigKey.Type = KEY_TYPE_KEYBOARD;

    // do we need whatever junk they're doing here?

    //    if (RegistrySettings.Joystick != -1)

    //    {

    //        for (i = 0 ; i < Joystick[RegistrySettings.Joystick].AxisNum ; i++)

    //        {

    //            delta = ((long*)&JoystickState.lX)[Joystick[RegistrySettings.Joystick].AxisIndex[i]];

    //            Joystick[RegistrySettings.Joystick].AxisDisable[i] = (delta < -(CTRL_RANGE_MAX / 2) || delta
    //            > (CTRL_RANGE_MAX / 2));

    //        }

    //    }

    //$END_REMOVAL

    menuHeader->AddMenuItem(&MenuItem_ControllerDummy);
}

////////////////////////////////////////////////////////////////

//

// Controller select

//

////////////////////////////////////////////////////////////////

// Data

SLIDER_DATA_LONG ControllerSlider =

    {

        &RegistrySettings.Joystick,

        -1,
        -1,
        1,

        FALSE,
        TRUE,

};

SLIDER_DATA_LONG SteeringDeadzoneSlider =

    {

        &RegistrySettings.SteeringDeadzone,

        0,
        100,
        1,

        TRUE,
        TRUE,

};

SLIDER_DATA_LONG SteeringRangeSlider =

    {

        &RegistrySettings.SteeringRange,

        0,
        100,
        1,

        TRUE,
        TRUE,

};

static long gJoyTypeIn = -1; // Joystick type chosen on entering config screen

// Menu

extern MENU Menu_ControllerSettings =

    {

        TEXT_CONTROLLERSETTINGS,

        MENU_DEFAULT, // Menu type

        CreateControllerMenu, // Create menu function

        NULL, // Input handler function

        NULL, // Menu draw function

        MENU_CONTROLSELECT_XPOS, // X coord

        MENU_CONTROLSELECT_YPOS, // Y Coord

};

// Controller - select

FrMenuItem MenuItem_ControllerSelect =

    {

        TEXT_CONTROLLERSELECT, // Text label index

        MENU_DATA_WIDTH_TEXT, // Space needed to draw item data

        &ControllerSlider, // Data

        DrawControllerType, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        DecreaseSliderDataLong, // Left Action

        IncreaseSliderDataLong, // Right Action

        MenuControlConfigBack, // Back Action

        NULL, // Forward Action

};

// Controller - config

FrMenuItem MenuItem_ControllerSetup =

    {

        TEXT_CONTROLLERCONFIG, // Text label index

        0, // Space needed to draw item data

        &Menu_ControllerConfigure, // Data

        NULL, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        NULL, // Left Action

        NULL, // Right Action

        MenuControlConfigBack, // Back Action

        MenuGoForward, // Forward Action

};

// Controller - default controls

FrMenuItem MenuItem_ControllerDefault =

    {

        TEXT_CONTROLLERDEFAULT, // Text label index

        0, // Space needed to draw item data

        NULL, // Data

        NULL, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        NULL, // Left Action

        NULL, // Right Action

        MenuControlConfigBack, // Back Action

        MenuSetControlsDefault, // Forward Action

};

// Controller - steering deadzone

FrMenuItem MenuItem_SteeringDeadZone =

    {

        TEXT_STEERING_DEADZONE, // Text label index

        MENU_DATA_WIDTH_SLIDER + 4 * MENU_TEXT_WIDTH, // Space needed to draw item data

        &SteeringDeadzoneSlider, // Data

        DrawSliderDataLong, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        DecreaseSliderDataLong, // Left Action

        IncreaseSliderDataLong, // Right Action

        MenuControlConfigBack, // Back Action

        NULL, // Forward Action

};

// Controller - steering range

FrMenuItem MenuItem_SteeringRange =

    {

        TEXT_STEERING_RANGE, // Text label index

        MENU_DATA_WIDTH_SLIDER + 4 * MENU_TEXT_WIDTH, // Space needed to draw item data

        &SteeringRangeSlider, // Data

        DrawSliderDataLong, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        DecreaseSliderDataLong, // Left Action

        IncreaseSliderDataLong, // Right Action

        MenuControlConfigBack, // Back Action

        NULL, // Forward Action

};

// Controller - Non linear steering

FrMenuItem MenuItem_NonLinearSteer =

    {

        TEXT_STEERING, // Text label index

        MENU_DATA_WIDTH_BOOL, // Space needed to draw item data

        &NonLinearSteering, // Data

        DrawMenuDataOnOff, // Draw Function

        SelectPreviousMenuItem, // Up Action

        SelectNextMenuItem, // Down Action

        ToggleMenuDataOff, // Left Action

        ToggleMenuDataOn, // Right Action

        MenuControlConfigBack, // Back Action

        NULL, // Forward Action

};

// Create

void CreateControllerMenu(FrMenuHeader* menuHeader, MENU* pMenu)

{

    ControllerSlider.Max = JoystickNum - 1;

    gJoyTypeIn = RegistrySettings.Joystick;

    menuHeader->AddMenuItem(&MenuItem_ControllerSelect);

    menuHeader->AddMenuItem(&MenuItem_ControllerSetup);

    menuHeader->AddMenuItem(&MenuItem_ControllerDefault);

    menuHeader->AddMenuItem(&MenuItem_SteeringDeadZone);

    menuHeader->AddMenuItem(&MenuItem_SteeringRange);

    menuHeader->AddMenuItem(&MenuItem_NonLinearSteer);
}

// Utility

BOOL MenuControlConfigBack(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    if (gJoyTypeIn != RegistrySettings.Joystick)

    {

        MenuSetControlsDefault(menuHeader, pMenu, menuItem);
    }

    // set steering deadzone / range?

    MenuGoBack(menuHeader, pMenu, menuItem);

    return TRUE;
}

BOOL MenuSetControlsDefault(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem)

{

    CRD_SetDefaultControls();

#ifdef OLD_AUDIO

    PlaySfx(gMenuInputSFXIndex[MENU_INPUT_SELECT], SFX_MAX_VOL, SFX_CENTRE_PAN, 44100, 0x7fffffff);

#else

    g_SoundEngine.Play2DSound(EFFECT_MenuNext, FALSE, NULL, 44100);

#endif // OLD_AUDIO

    // SetConsoleMessage( L"Controls set to default", NULL, MENU_COLOR_WHITE, MENU_COLOR_WHITE, 10,
    // CONSOLE_MESSAGE_DEFAULT_TIME );

    return TRUE;
}

////////////////////////////////////////////////////////////////

//

// Draw video mode

//

////////////////////////////////////////////////////////////////

void DrawVideoMode(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex)

{

    FLOAT xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;

    FLOAT yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    DrawMenuTextWithArrows((menuItem == menuHeader->highlightedMenuItem) ? TRUE : FALSE,

                           xPos, yPos, MENU_TEXT_RGB_NORMAL, L"640x480",

                           menuHeader->m_ItemDataWidth);
}

////////////////////////////////////////////////////////////////

//

// Draw Speed Units

//

////////////////////////////////////////////////////////////////

void DrawSpeedUnits(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex)

{

    FLOAT xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;

    FLOAT yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    DrawMenuTextWithArrows((menuItem == menuHeader->highlightedMenuItem) ? TRUE : FALSE,

                           xPos, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_MPH + SpeedUnits),

                           menuHeader->m_ItemDataWidth);
}

////////////////////////////////////////////////////////////////

//

// Draw Draw Dist

//

////////////////////////////////////////////////////////////////

void DrawDrawDist(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex)

{

    FLOAT xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;

    FLOAT yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    DrawMenuTextWithArrows((menuItem == menuHeader->highlightedMenuItem) ? TRUE : FALSE,

                           xPos, yPos, MENU_TEXT_RGB_NORMAL, DrawDistStrings[RegistrySettings.DrawDist],

                           menuHeader->m_ItemDataWidth);
}

////////////////////////////////////////////////////////////////

//

// Draw Texture filter

//

////////////////////////////////////////////////////////////////

void DrawTextureFilter(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex)

{

    long col;

    FLOAT xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;

    FLOAT yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    if (DxState.TextureFilterFlag & (1 << DxState.TextureFilter))

        col = MENU_TEXT_RGB_NORMAL;

    else

        col = MENU_TEXT_RGB_LOLITE;

    DrawMenuTextWithArrows((menuItem == menuHeader->highlightedMenuItem) ? TRUE : FALSE,

                           xPos, yPos, col, TextureFilterStrings[gTitleScreenVars.textureFilter],

                           menuHeader->m_ItemDataWidth);
}

////////////////////////////////////////////////////////////////

//

// Draw MipMap Level

//

////////////////////////////////////////////////////////////////

void DrawMipMapLevel(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex)

{

    long col;

    FLOAT xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;

    FLOAT yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    if (DxState.MipMapFlag & (1 << DxState.MipMap))

        col = MENU_TEXT_RGB_NORMAL;

    else

        col = MENU_TEXT_RGB_LOLITE;

    DrawMenuTextWithArrows((menuItem == menuHeader->highlightedMenuItem) ? TRUE : FALSE,

                           xPos, yPos, col, MipMapStrings[gTitleScreenVars.mipLevel],

                           menuHeader->m_ItemDataWidth);
}

////////////////////////////////////////////////////////////////

//

// Draw WireFrame

//

////////////////////////////////////////////////////////////////

void DrawWireFrame(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex)

{

    FLOAT xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;

    FLOAT yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    DrawMenuTextWithArrows((menuItem == menuHeader->highlightedMenuItem) ? TRUE : FALSE,

                           xPos, yPos, MENU_TEXT_RGB_NORMAL,
                           Wireframe ? TEXT_TABLE(TEXT_ON) : TEXT_TABLE(TEXT_OFF),

                           menuHeader->m_ItemDataWidth);
}

////////////////////////////////////////////////////////////////

//

// Draw Particle Level

//

////////////////////////////////////////////////////////////////

void DrawParticleLevel(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex)

{

    gSparkDensity = gTitleScreenVars.sparkLevel * HALF;

    FLOAT xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;

    FLOAT yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    DrawMenuTextWithArrows((menuItem == menuHeader->highlightedMenuItem) ? TRUE : FALSE,

                           xPos, yPos, MENU_TEXT_RGB_NORMAL, ParticleStrings[gTitleScreenVars.sparkLevel],

                           menuHeader->m_ItemDataWidth);
}

////////////////////////////////////////////////////////////////

//

// DrawControllerConfig

//

////////////////////////////////////////////////////////////////

extern long ControllerConfigPick;

extern KEY LastConfigKey;

static long ConfigAllowed[] = {

    KEY_LEFT,

    KEY_RIGHT,

    KEY_FWD,

    KEY_BACK,

    KEY_FIRE,

    KEY_RESET,

    KEY_REPOSITION,

    KEY_HONKA,

    KEY_PAUSE,

    -1

};

static long ConfigText[] = {

    TEXT_CONTROL_LEFT,

    TEXT_CONTROL_RIGHT,

    TEXT_CONTROL_ACC,

    TEXT_CONTROL_REV,

    TEXT_CONTROL_FIRE,

    TEXT_CONTROL_FLIP,

    TEXT_CONTROL_REPOSITION,

    TEXT_CONTROL_HORN,

    TEXT_CONTROL_PAUSE,

};

bool KeyAllowed(KEY* key)

{

    long i;

    if ((key->Type == KEY_TYPE_KEYBOARD) && (key->Index == DIK_ESCAPE))
        return false;

    for (i = 0; i < ControllerConfigPick; i++)

    {

        if (KeyTable[ConfigAllowed[i]].Type == key->Type && KeyTable[ConfigAllowed[i]].Index == key->Index)

            return false;
    }

    return true;
}

void DrawControllerConfigure(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex)

{

    long i;

    short x, y;

    KEY key;

    WCHAR* text;

    // display key choices

    x = (short)menuHeader->m_XPos;

    y = (short)menuHeader->m_YPos;

    DrawSpruBox(

        gMenuWidthScale * (x - MENU_TEXT_GAP),

        gMenuHeightScale * (y - MENU_TEXT_GAP),

        gMenuWidthScale * (MENU_TEXT_WIDTH * 30 + MENU_TEXT_GAP * 2),

        gMenuHeightScale * ((MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * 8 + MENU_TEXT_GAP * 2),

        SPRU_COL_RANDOM, 0);

    BeginTextState();

    for (i = 0; i < ControllerConfigPick + 1; i++, y += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP)

    {

        if (ConfigAllowed[i] == -1)

        {

            MenuGoBack(menuHeader, pMenu, menuItem);

            return;
        }

        swprintf(MenuBuffer, L"%s:", TEXT_TABLE(ConfigText[i]));

        DumpText(x, y, MENU_TEXT_WIDTH, MENU_TEXT_HEIGHT, MENU_TEXT_RGB_NORMAL, MenuBuffer);

        if (i != ControllerConfigPick)

        {

            switch (KeyTable[ConfigAllowed[i]].Type)

            {

                case KEY_TYPE_KEYBOARD:

                    //

                    //                    text = GetStringFromDik(KeyTable[ConfigAllowed[i]].Index);

                    assert(0); // should never get to here

                    //$END_MODIFICATIONS

                    break;

                case KEY_TYPE_BUTTON:

                    //

                    //                    text =
                    //                    Joystick[RegistrySettings.Joystick].ButtonName[KeyTable[ConfigAllowed[i]].Index];

                    text = L"<button name here>";

                    //$END_MODIFICATIONS

                    break;

                case KEY_TYPE_AXISNEG:

                    //

                    //                    sprintf(MenuBuffer, "-%s",
                    //                    Joystick[RegistrySettings.Joystick].AxisName[KeyTable[ConfigAllowed[i]].Index]);

                    swprintf(MenuBuffer, L"-%s", L"<AxisNameHere>");

                    //$END_MODIFICATIONS

                    text = MenuBuffer;

                    break;

                case KEY_TYPE_AXISPOS:

                    //

                    //                    sprintf(MenuBuffer, "+%s",
                    //                    Joystick[RegistrySettings.Joystick].AxisName[KeyTable[ConfigAllowed[i]].Index]);

                    swprintf(MenuBuffer, L"+%s", L"<AxisNameHere>");

                    //$END_MODIFICATIONS

                    text = MenuBuffer;

                    break;
            }

            DrawMenuText((FLOAT)x + MENU_TEXT_WIDTH * 20, (FLOAT)y, MENU_TEXT_RGB_NORMAL, text);
        }
    }

    // look for a key press

    i = SearchForKeyPress(&key);

    if (i && KeyAllowed(&key))

    {

        if ((key.Type != LastConfigKey.Type || key.Index != LastConfigKey.Index))

        {

            LastConfigKey = key;

            if (i == 2)

            {

#ifdef OLD_AUDIO

                PlaySfx(SFX_MENU_BACK, SFX_MAX_VOL, SFX_CENTRE_PAN, SFX_SAMPLE_RATE, 0x7fffffff);

#else

                g_SoundEngine.Play2DSound(EFFECT_MenuPrev, FALSE, NULL, 44100);

#endif // OLD_AUDIO

            }

            else

            {

                KeyTable[ConfigAllowed[ControllerConfigPick]] = key;

                ControllerConfigPick++;
            }
        }

    }

    else

    {

        LastConfigKey.Type = -1;
    }
}

////////////////////////////////////////////////////////////////

//

// Draw Ghost Type

//

////////////////////////////////////////////////////////////////

void DrawGhostType(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex)

{

    FLOAT xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;

    FLOAT yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    DrawMenuTextWithArrows((menuItem == menuHeader->highlightedMenuItem) ? TRUE : FALSE,

                           xPos, yPos, MENU_TEXT_RGB_NORMAL,
                           (gTitleScreenVars.LocalGhost) ? TEXT_TABLE(TEXT_LOCAL) : TEXT_TABLE(TEXT_DOWNLOAD),

                           menuHeader->m_ItemDataWidth);
}

////////////////////////////////////////////////////////////////

//

// DrawControllerType

//

////////////////////////////////////////////////////////////////

void DrawControllerType(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex)

{

    FLOAT xPos, yPos;

    WCHAR* text;

    xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;

    yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    if (RegistrySettings.Joystick == -1)

    {

        text = L"Keyboard";

        // Disable steering stuff

        MenuItem_NonLinearSteer.ActiveFlags = 0;

        MenuItem_SteeringRange.ActiveFlags = 0;

        MenuItem_SteeringDeadZone.ActiveFlags = 0;

    }

    else

    {

        //

        //        text = Joystick[RegistrySettings.Joystick].Name;

        text = L"<joystick name goes here>";

        //$END_MODIFICATIONS

        // Enable steering stuff

        MenuItem_NonLinearSteer.ActiveFlags = MENU_ITEM_ACTIVE | MENU_ITEM_SELECTABLE;

        MenuItem_SteeringRange.ActiveFlags = MENU_ITEM_ACTIVE | MENU_ITEM_SELECTABLE;

        MenuItem_SteeringDeadZone.ActiveFlags = MENU_ITEM_ACTIVE | MENU_ITEM_SELECTABLE;
    }

    DrawMenuText(xPos, yPos, MENU_TEXT_RGB_NORMAL, text, menuHeader->m_ItemDataWidth);
}

COptionsStateEngine g_OptionsStateEngine;

//-----------------------------------------------------------------------------

// Name: Process()

// Desc: Main control function for the state engine

//-----------------------------------------------------------------------------

HRESULT COptionsStateEngine::Process()

{

    enum

    {

        OPTIONS_STATE_BEGIN = STATEENGINE_STATE_BEGIN,

        OPTIONS_STATE_MAINLOOP,

    };

    switch (m_State)

    {

        case OPTIONS_STATE_BEGIN:

            g_pMenuHeader->SetNextMenu(&Menu_Options);

            g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_OVERVIEW);

            m_State = OPTIONS_STATE_MAINLOOP;

            break;

        case OPTIONS_STATE_MAINLOOP:

            if (FrSelectingFrontend || FrSelectingBackdropTrack) {
                if (FrSelectingFrontend)
                    FrFinishFrontendSelection();
                else
                    FrFinishBackdropTrackSelection();
                extern MENU FrFrontendMenu;
                g_pMenuHeader->SetNextMenu(&FrFrontendMenu);
            }

            // Nothing to do, as control is in the menus

            break;
    }

    // Handle the menus

    g_pMenuHeader->HandleMenus();

    return S_FALSE;
}
