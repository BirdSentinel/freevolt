#include "render/fr_render_fx_atlas.h"
#include "render/fr_render_canvas.h"
//-----------------------------------------------------------------------------
// File: fr_ui_help.cpp
//
// Desc: Instructions and weapon descriptions
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"
#include "system/fr_system_engine.h"
#include "system/fr_system_settings.h"
#include "ui/fr_ui_text.h"
#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_help.h"
#include "render/fr_render_pipeline.h"
#include "ui/fr_ui_confirm.h"
#include "system/fr_system_configuration_reader.h"

CHelpWeaponsEngine g_HelpWeaponsEngine;

static BOOL HandleHelpWeapons(FrMenuHeader* menuHeader, DWORD input);
static VOID DrawHelpWeapons(FrMenuHeader* menuHeader, MENU* pMenu);
static void CreateHelpWeapons(FrMenuHeader* menuHeader, MENU* menu);

extern MENU HelpWeapons = {
    TEXT_REVOLT_HELP,
    MENU_DEFAULT | MENU_CENTRE_X | MENU_CENTRE_Y | MENU_NOBOX, // Menu type
    CreateHelpWeapons,                                         // Create menu function
    HandleHelpWeapons,                                         // Input handler function
    DrawHelpWeapons,                                           // Menu draw function
    0,                                                         // X coord
    0,                                                         // Y Coord
};

//-----------------------------------------------------------------------------
// Menu_Msg Create, Handle, and Draw functions
//-----------------------------------------------------------------------------
static int iIndex = 0;
IDirect3DTexture8* pWeaponsTexture = NULL;
#define NUM_WEAPONS 11

void CreateHelpWeapons(FrMenuHeader* menuHeader, MENU* pMenu) {
    pMenu->fWidth = 480;
    pMenu->fHeight = 336;
    if (!pWeaponsTexture)
        pWeaponsTexture = FrLoadBitmapTexture("gfx/fxpage2.bmp", nullptr, false);
    // nothing is selectable
    pMenu->CurrentItemIndex = long(-1);
    iIndex = 0;
}
BOOL HandleHelpWeapons(FrMenuHeader* menuHeader, DWORD dwInput) {
    // NOTE: only continue or back out if possible for this
    // menu
    switch (dwInput) {
        case MENU_INPUT_LEFT:
            iIndex = (iIndex + NUM_WEAPONS - 1) % NUM_WEAPONS;
            return TRUE;
            break;
        case MENU_INPUT_RIGHT:
            iIndex = (iIndex + 1) % NUM_WEAPONS;
            return TRUE;
            break;
        case MENU_INPUT_BACK:
            g_HelpWeaponsEngine.Return();
            return TRUE;
            break;
    }
    return FALSE;
}
VOID DrawHelpWeapons(FrMenuHeader* menuHeader, MENU* pMenu) {
    FLOAT fX = menuHeader->m_XPos - 80.0f;
    FLOAT fY = menuHeader->m_YPos - 72.0f;

    FLOAT DivX = 640.0f / 8.0f;
    FLOAT DivY = 480.0f / 20.0f;
    DrawNewSpruBox(DivX * 1.0f + fX, DivY * 3.0f + fY, DivX * 6.0f, DivY * 14.0f);

    const WCHAR* strWeaponName = TEXT_TABLE(TEXT_SHOCKWAVE + 2 * iIndex);
    g_pFont->DrawText(640.0f / 2.0f + fX, 80.0f + fY, MENU_COLOR_OPAQUE | MENU_COLOR_WHITE, strWeaponName,
                      MENU_FONT_CENTER_X);

    const WCHAR* strWeaponDesc = TEXT_TABLE(TEXT_SHOCKWAVE + 2 * iIndex + 1);
    g_pFont->DrawText(640.0f / 2.0f + fX, 220.0f + fY, MENU_COLOR_OPAQUE | MENU_COLOR_WHITE, strWeaponDesc,
                      MENU_FONT_CENTER_X);

    int iU = 0;
    int iV = 0;

    switch (iIndex) {
        case 0: // shockwave
            iU = 0;
            iV = 7;
            break;
        case 1: // firework
            iU = 2;
            iV = 7;
            break;
        case 2: // firework pack
            iU = 3;
            iV = 7;
            break;
        case 3: // electo pulse
            iU = 7;
            iV = 7;
            break;
        case 4: // bomb
            iU = 1;
            iV = 7;
            break;
        case 5: // oil slick
            iU = 6;
            iV = 7;
            break;
        case 6: // water ballons
            iU = 4;
            iV = 7;
            break;
        case 7: // ball brearking
            iU = 0;
            iV = 6;
            break;
        case 8: // clone pickup
            iU = 5;
            iV = 7;
            break;
        case 9: // trubo batery
            iU = 1;
            iV = 6;
            break;
        case 10: // global pusle
            iU = 3;
            iV = 6;
            break;
        default:
            assert(FALSE);
    }

    // render texture
    if (pWeaponsTexture) {
        if (FrDrawFxPickup(pWeaponsTexture, iIndex, menuHeader->m_XPos + 240,
                           menuHeader->m_YPos + 88, 100, 0xffffffff))
            return;
        FLOAT fCX = menuHeader->m_XPos + 240;
        FLOAT fCY = menuHeader->m_YPos + 88;

        FLOAT fUVSize = 1.0 / 8.0f;
        FLOAT fU = fUVSize * iU;
        FLOAT fV = fUVSize * iV;

        (fr::canvasState().texture = pWeaponsTexture);
        FOG_OFF();
        BLEND_ON();
        // dimetions of texture
        FLOAT fWidth = 100.0f;
        FLOAT fHeight = 100.0f;

        VERTEX_TEX1 Verts[4];
        for (DWORD i = 0; i < 4; i++) {
            Verts[i].sz = 0.0f;
            Verts[i].rhw = 1.0f;
            Verts[i].color = 0xffffffff;
            Verts[i].specular = 0x00000000;
        }

        FLOAT x0 = fCX - fWidth / 2.0f;
        FLOAT x1 = fCX + fWidth / 2.0f;
        FLOAT y0 = fCY - fHeight / 2.0f;
        FLOAT y1 = fCY + fHeight / 2.0f;

        FLOAT u0 = fU;
        FLOAT u1 = fU + fUVSize;
        FLOAT v0 = fV;
        FLOAT v1 = fV + fUVSize;

        Verts[0].sx = x0;
        Verts[0].sy = y0;
        Verts[0].tu = u0;
        Verts[0].tv = v0;

        Verts[1].sx = x1;
        Verts[1].sy = y0;
        Verts[1].tu = u1;
        Verts[1].tv = v0;

        Verts[2].sx = x1;
        Verts[2].sy = y1;
        Verts[2].tu = u1;
        Verts[2].tv = v1;

        Verts[3].sx = x0;
        Verts[3].sy = y1;
        Verts[3].tu = u0;
        Verts[3].tv = v1;

        // draw textured quad
        fr::drawScreen(fr::Primitive::Quads, Verts, 4);

        // clear T page
        // $MD: required?

        SET_TPAGE(-1);
    }
}

//-----------------------------------------------------------------------------
// Name: Process()
// Desc: Main control function for the state engine
//-----------------------------------------------------------------------------
HRESULT CHelpWeaponsEngine::Process() {
    switch (m_State) {
        case HELP_STATE_BEGIN:

            // set menu
            g_pMenuHeader->SetNextMenu(&HelpWeapons);

            m_State = HELP_STATE_LOOP;
            // fallthrough
        case HELP_STATE_LOOP:

            break;
    }

    // Handle the menus
    g_pMenuHeader->HandleMenus();

    return S_FALSE;
}

void FrFreeInstructions() {
    if (pWeaponsTexture) {
        pWeaponsTexture->Release();
        pWeaponsTexture = NULL;
    }
}
