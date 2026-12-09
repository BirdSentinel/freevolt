#include "race/fr_race_split_screen.h"
#include "nav/fr_nav_route_guide.h"
#include "render/fr_render_hud_settings.h"
#include "render/fr_render_canvas.h"
#include "input/fr_input_yaw_settings.h"
#include <string>
#include <algorithm>
#include <stdexcept>
//-----------------------------------------------------------------------------
// File: fr_ui_menu_draw.cpp
//
// Desc: UI implementation
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------

//$TODO(cprince): I think there are places in this file where they use
/// screen-space coords, but they don't do the necessary half-pixel offset.
/// Need to look into this.

#include "system/fr_system_engine.h"
#include "input/fr_input_device.h"
#include "math/fr_math_geometry.h"
#include "camera/fr_camera_camera.h"
#include "render/fr_render_objects.h"
#include "race/fr_race_players.h"
#include "render/fr_render_sparks.h"
#include "system/fr_system_timing.h"
#include "object/fr_object_factory.h"
#include "level/fr_level_catalogue.h"
#include "sound/fr_sound_effect_engine.h"
#include "ui/fr_ui_text.h"
#include "network/fr_network_session_compat.h"
#include "render/fr_render_pipeline.h"
#include "system/fr_system_settings.h"
#include "render/fr_render_hud.h"
#include "race/fr_race_start_grid.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_menu_text.h"
// #include "ui_TopLevelMenu.h"
#include "ui/fr_ui_font.h"

#define MENU_SPRU_Z 0 // was originally 300  // was only used in places where ZBUFFER_OFF was called.
#define MENU_SPRU_RHW 1
#define MENU_SPRU_WIDTH 4
#define MENU_CORNER_WIDTH 16
#define MENU_CORNER_HEIGHT 16

#define MENU_IMAGE_WIDTH 64

// Globals
WCHAR MenuBuffer[256];
WCHAR MenuBuffer2[256];

FLOAT gMenuWidthScale = ONE;
FLOAT gMenuHeightScale = ONE;

extern long SessionRefreshFlag;

//-----------------------------------------------------------------------------
// Name: DrawScreenSpaceQuad()
// Desc: Renders a screen space, textured quad at the given offset. The
//       width and height are taken from the texture, which is assumed to be
//       linear.
//-----------------------------------------------------------------------------
VOID DrawScreenSpaceQuad(FLOAT sx, FLOAT sy, D3DTexture* pTexture) {
    // BUGBUG (JHarding): Someone's assuming COLOROP will be set the way
    // they want it.  To find out who, comment out the restoring of this
    // state and load up the friends menu.
    DWORD dwColorOp0;
    (dwColorOp0 = 0);

    (fr::canvasState().texture = pTexture);
    (fr::canvasState().alphaModulate = false);
    (fr::canvasState().wrap = false);
    (fr::canvasState().blend = TRUE);
    (fr::canvasState().source = fr::SourceAlpha);
    (fr::canvasState().destination = fr::InverseSourceAlpha);

    FLOAT x1 = floorf(sx) - 0.5f;
    FLOAT y1 = floorf(sy) - 0.5f;
    FLOAT x2 = floorf(sx) - 0.5f + (FLOAT)pTexture->width;
    FLOAT y2 = floorf(sy) - 0.5f + (FLOAT)pTexture->height;
    FLOAT tu1 = 0.0f;
    FLOAT tv1 = 0.0f;
    FLOAT tu2 = (FLOAT)pTexture->width;
    FLOAT tv2 = (FLOAT)pTexture->height;

    using VERTEX = fr::ScreenVertex;
    VERTEX v[4]{};
    for (auto& vertex : v)
        vertex.color = 0xffffffff;
    v[0].p = {x1, y1, 0, 0};
    v[0].tu = tu1;
    v[0].tv = tv1;
    v[1].p = {x2, y1, 0, 0};
    v[1].tu = tu2;
    v[1].tv = tv1;
    v[2].p = {x2, y2, 0, 0};
    v[2].tu = tu2;
    v[2].tv = tv2;
    v[3].p = {x1, y2, 0, 0};
    v[3].tu = tu1;
    v[3].tv = tv2;

    // Draw the box
    fr::drawScreen(fr::Primitive::Quads, v, 4);

    // Restore state
    (fr::canvasState().texture = NULL);
}

extern void DrawNewTitleBox(FLOAT xPos, FLOAT yPos, FLOAT xSize, FLOAT ySize, int col, int trans);

FLOAT g_fMenuIn = 1.0f;
static WCHAR MenuTitleText[256]{};
static WCHAR MenuTitlePendingText[256]{};
static int MenuTitleRequested = 0;
static float MenuTitleProgress = 0;
static float MenuTitleScrambleTime = 1.f;
static unsigned MenuTitleScrambleSeed = 0;
static constexpr float MenuTitleScrambleDuration = .55f;

void FrCheckMenuTitleSettled() {
    if (!g_pMenuHeader->m_strTitle || wcscmp(MenuTitleText, g_pMenuHeader->m_strTitle) ||
        MenuTitleScrambleTime < MenuTitleScrambleDuration || MenuTitleProgress < 1.f)
        throw std::runtime_error("Menu title did not finish its scramble animation");
}

// Local, stateless randomness: cosmetic animation must not consume gameplay RNG.
static unsigned MenuTitleHash(unsigned value) {
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}

static void DrawScramblingMenuTitle(float y) {
    static const WCHAR alphabet[] = L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    constexpr unsigned alphabetSize = sizeof(alphabet) / sizeof(WCHAR) - 1;
    float widths[alphabetSize]{};
    for (unsigned j = 0; MenuTitleScrambleTime < MenuTitleScrambleDuration && j < alphabetSize; ++j) {
        const WCHAR candidate[2] = {alphabet[j], 0};
        widths[j] = g_pFont->GetTextWidth(candidate);
    }
    float x = 320.f - g_pFont->GetTextWidth(MenuTitleText) * .5f;
    // Each final character owns a fixed-width slot, keeping the caption centred
    // and preventing wide random characters from bumping into their neighbours.
    const unsigned tick = unsigned(MenuTitleScrambleTime * 24.f);
    for (unsigned i = 0; MenuTitleText[i]; ++i) {
        WCHAR glyph[2] = {MenuTitleText[i], 0};
        const float slot = g_pFont->GetTextWidth(glyph);
        const unsigned salt = MenuTitleHash(MenuTitleScrambleSeed + i * 0x9e3779b9u);
        const float settle = .12f + .43f * float(salt & 65535u) / 65535.f;
        if (glyph[0] != L' ' && MenuTitleScrambleTime < settle) {
            // Select naturally fitting glyphs instead of squeezing wide ones.
            // Similar widths also avoid distracting gaps in wide-letter slots.
            WCHAR candidates[alphabetSize]{};
            unsigned count = 0;
            for (unsigned j = 0; j < alphabetSize; ++j)
                if (widths[j] <= slot + .001f && widths[j] >= slot * .7f)
                    candidates[count++] = alphabet[j];
            if (count)
                glyph[0] = candidates[MenuTitleHash(salt + tick) % count];
        }
        g_pFont->DrawText(x + slot * .5f, y, MENU_TEXT_RGB_TITLE, glyph,
                          MENU_FONT_CENTER_X | MENU_FONT_CENTER_Y);
        x += slot;
    }
}

static float MenuTitleScale() {
    extern float FrWideOffset();
    return fminf(1.f, (640.f + 2.f * FrWideOffset() - 16.f) / 796.f);
}

void FrResetMenuTitle() {
    MenuTitleRequested = 0;
    MenuTitleProgress = 0;
    MenuTitleText[0] = MenuTitlePendingText[0] = 0;
    MenuTitleScrambleTime = MenuTitleScrambleDuration;
}

void FrBeginMenuTitleFrame() {
    MenuTitleRequested = 0;
}

//-----------------------------------------------------------------------------
// Name: DrawMenuTitle()
// Desc:
//-----------------------------------------------------------------------------
void FrMenuHeader::DrawMenuTitle() {
    if (m_strTitle == NULL)
        return;
    if (activeMenu == NULL)
        return;
    if (m_State == MENU_STATE_LEAVING && pendingMenu == NULL)
        return;

    FrRequestMenuTitle(m_strTitle);
}

void FrRequestMenuTitle(const WCHAR* title) {
    // Several layers can request a title in one frame (the outgoing results
    // table and the new menu). Resolve the foreground caption once at draw time.
    wcsncpy(MenuTitlePendingText, title, 255);
    MenuTitlePendingText[255] = 0;
    MenuTitleRequested = 1;
}

// Run even after the menu state engine closes, retaining the last caption
// while the complete sign slides out. Time-based motion is FPS independent.
void FrDrawAnimatedMenuTitle() {
    if (FrSplitLobbyVisible()) { MenuTitleProgress = 0; return; }
    if (MenuTitleRequested && wcscmp(MenuTitleText, MenuTitlePendingText) != 0) {
        MenuTitleScrambleTime = MenuTitleText[0] ? 0.f : MenuTitleScrambleDuration;
        ++MenuTitleScrambleSeed;
        wcscpy(MenuTitleText, MenuTitlePendingText);
    }
    MenuTitleScrambleTime = fminf(MenuTitleScrambleDuration, MenuTitleScrambleTime + fmaxf(0.f, TimeStep));
    const float delta = TimeStep / .28f;
    MenuTitleProgress += MenuTitleRequested ? delta : -delta;
    if (MenuTitleProgress < 0)
        MenuTitleProgress = 0;
    if (MenuTitleProgress > 1)
        MenuTitleProgress = 1;
    if (MenuTitleProgress == 0)
        return;
    extern float FrTallOffset();
    const float t = MenuTitleProgress;
    // Anchor the entire assembly to the physical top, including portrait windows.
    const float offset = -FrTallOffset() - 120 * (1 - t * t * (3 - 2 * t));
    const auto saved = fr::canvasState();
    const float scaleX = g_pFont->m_fXScaleFactor, scaleY = g_pFont->m_fYScaleFactor;
    DrawNewTitleBox(0, 23 + offset, 640, 48, 0xffffffff, 0);
    BeginTextState();
    const float titleScale = MenuTitleScale();
    g_pFont->SetScaleFactors(1.5f * titleScale, 1.5f * titleScale);
    // The font cell includes a lower transparent bearing; compensate so the
    // visible letters, rather than the cell, sit on the plaque's centre line.
    const float captionY = 53.5f * titleScale + offset;
    // Keep the same per-character layout after settling. Switching to a single
    // DrawText call rounds the fractional advances differently and moves some
    // letters by one logical pixel on the final animation frame.
    DrawScramblingMenuTitle(captionY);
    g_pFont->SetScaleFactors(scaleX, scaleY);
    fr::canvasState() = saved;
}

//-----------------------------------------------------------------------------
// Name:
// Desc:
//-----------------------------------------------------------------------------
void FrMenuHeader::DrawMenuBox() {
    FLOAT xPos = gMenuWidthScale * (m_XPos - MENU_LEFT_PAD);
    FLOAT yPos = gMenuHeightScale * (m_YPos - MENU_TOP_PAD);
    FLOAT xSize = gMenuWidthScale * (m_XSize + MENU_LEFT_PAD + MENU_RIGHT_PAD);
    FLOAT ySize = gMenuHeightScale * (m_YSize + MENU_TOP_PAD + MENU_BOTTOM_PAD);

    DrawNewSpruBox(xPos, yPos, xSize, ySize);
}

namespace {
void DrawYawSteeringSetting(FrMenuHeader* menu, MENU* active, FrMenuItem* item, int index) {
    const bool selected = active->CurrentItemIndex == index;
    DrawMenuTextWithArrows(selected, menu->m_XPos + menu->m_ItemTextWidth + MENU_TEXT_GAP,
                          menu->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * index,
                          MENU_TEXT_RGB_NORMAL, TEXT_TABLE(FrYawSteeringEnabled ? TEXT_ON : TEXT_OFF),
                          menu->m_ItemDataWidth);
    if (!selected)
        return;

    // A separate, non-interactive dialog below the settings, following its animation.
    const float x = menu->m_XPos - MENU_LEFT_PAD;
    const float y = menu->m_YPos + menu->m_YSize + MENU_BOTTOM_PAD + 12;
    const float width = menu->m_XSize + MENU_LEFT_PAD + MENU_RIGHT_PAD;
    const auto savedCanvas = fr::canvasState();
    const float scaleX = g_pFont->m_fXScaleFactor, scaleY = g_pFont->m_fYScaleFactor;
    DrawNewSpruBox(x * gMenuWidthScale, y * gMenuHeightScale,
                   width * gMenuWidthScale, 48 * gMenuHeightScale);
    BeginTextState();
    g_pFont->SetScaleFactors(.75f, .75f);
    WCHAR line1[] = L"Adjusts steering to your speed and turning rate,";
    WCHAR line2[] = L"making the vehicle easier to control with a gamepad.";
    g_pFont->DrawText(x + width * .5f, y + 5, MENU_TEXT_RGB_NORMAL, line1, MENU_FONT_CENTER_X, width - 24);
    g_pFont->DrawText(x + width * .5f, y + 23, MENU_TEXT_RGB_NORMAL, line2, MENU_FONT_CENTER_X, width - 24);
    g_pFont->SetScaleFactors(scaleX, scaleY);
    fr::canvasState() = savedCanvas;
}
} // namespace

namespace {
void DrawHudPercentage(FrMenuHeader* menu, MENU* active, int index, long value) {
    WCHAR text[16];
    swprintf(text, L"%ld%%", value);
    DrawMenuTextWithArrows(active->CurrentItemIndex == index,
                          menu->m_XPos + menu->m_ItemTextWidth + MENU_TEXT_GAP,
                          menu->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * index,
                          MENU_TEXT_RGB_NORMAL, text, menu->m_ItemDataWidth);
}
void DrawHudScaleSetting(FrMenuHeader* menu, MENU* active, FrMenuItem*, int index) {
    DrawHudPercentage(menu, active, index, FrHudScale);
}
void DrawHudCenterSetting(FrMenuHeader* menu, MENU* active, FrMenuItem*, int index) {
    DrawHudPercentage(menu, active, index, FrHudCenter);
}
}
long FrHudSettingsPreviewActive() {
    if (!g_pMenuHeader || !g_pMenuHeader->activeMenu ||
        g_pMenuHeader->pendingMenu != g_pMenuHeader->activeMenu)
        return 0;
    const auto index = g_pMenuHeader->activeMenu->CurrentItemIndex;
    if (index < 0 || index >= g_pMenuHeader->menuItemCount) return 0;
    const auto* item = g_pMenuHeader->menuItems[index];
    return item && (item->DrawFunc == DrawHudScaleSetting || item->DrawFunc == DrawHudCenterSetting ||
        (FrSplitInput.racing && FrIsSplitHudSetting(item)));
}
void FrAddHudSettings(FrMenuHeader* menu) {
    menu->AddMenuItem(L"HUD Scale");
    menu->menuItems[menu->menuItemCount - 1]->DrawFunc = DrawHudScaleSetting;
    menu->menuItems[menu->menuItemCount - 1]->ActiveFlags |= MENU_ITEM_VALUE_SELECTOR;
    menu->AddMenuItem(L"Center HUD");
    menu->menuItems[menu->menuItemCount - 1]->DrawFunc = DrawHudCenterSetting;
    menu->menuItems[menu->menuItemCount - 1]->ActiveFlags |= MENU_ITEM_VALUE_SELECTOR;
    menu->m_ItemDataWidth = (std::max)(menu->m_ItemDataWidth, 110.f);
}
int FrHandleHudSettings(FrMenuHeader* menu, unsigned long input) {
    const auto* item = menu->highlightedMenuItem;
    if (!item || (item->DrawFunc != DrawHudScaleSetting && item->DrawFunc != DrawHudCenterSetting))
        return 0;
    if (input != MENU_INPUT_LEFT && input != MENU_INPUT_RIGHT && input != MENU_INPUT_SELECT)
        return 0;
    const bool scale = item->DrawFunc == DrawHudScaleSetting;
    auto& value = scale ? FrHudScale : FrHudCenter;
    value = (std::max)(scale ? 50L : 0L,
                       (std::min)(scale ? 150L : 100L, value + (input == MENU_INPUT_LEFT ? -5L : 5L)));
    return 1;
}

void FrAddYawSteeringSetting(FrMenuHeader* menu) {
    menu->AddMenuItem(L"Yaw-feedback steering");
    auto* item = menu->menuItems[menu->menuItemCount - 1];
    item->DrawFunc = DrawYawSteeringSetting;
    item->ActiveFlags |= MENU_ITEM_VALUE_SELECTOR;
    menu->m_ItemDataWidth = (std::max)(menu->m_ItemDataWidth, 110.f);
}

int FrIsYawSteeringSetting(const FrMenuItem* item) {
    return item && item->DrawFunc == DrawYawSteeringSetting;
}

int FrHandleYawSteeringSetting(FrMenuHeader* menu, unsigned long input) {
    if (!FrIsYawSteeringSetting(menu->highlightedMenuItem))
        return 0;
    if (input == MENU_INPUT_LEFT)
        FrYawSteeringEnabled = 0;
    else if (input == MENU_INPUT_RIGHT)
        FrYawSteeringEnabled = 1;
    else if (input == MENU_INPUT_SELECT)
        FrYawSteeringEnabled = !FrYawSteeringEnabled;
    else
        return 0;
    return 1;
}

//-----------------------------------------------------------------------------
// Name:
// Desc:
//-----------------------------------------------------------------------------
void FrMenuHeader::DrawMenuItemText(MENU* pMenu, FrMenuItem* menuItem, int itemIndex) {
    FrMenuItem* currentItem = menuItems[pMenu->CurrentItemIndex];

    // If no text, don't draw!
    if (menuItem->TextIndex == TEXT_NONE && 0 == (menuItem->ActiveFlags & MENU_ITEM_HARDCODEDTEXT))
        return;

    FLOAT xPos = m_XPos;
    FLOAT yPos = m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    // Choose text colour
    long col = MENU_TEXT_RGB_NORMAL;

    if (currentItem == menuItem) {
        col = MENU_TEXT_RGB_HILITE;
    }
    if (!(menuItems[itemIndex]->ActiveFlags & MENU_ITEM_ACTIVE)) {
        if (currentItem == menuItem)
            col = MENU_TEXT_RGB_MIDLITE;
        else
            col = MENU_TEXT_RGB_LOLITE;
    }

    // Draw item name text
    if (currentItem != menuItem && (menuItem->ActiveFlags & MENU_ITEM_ACTIVE) &&
        (menuItem->ActiveFlags & (MENU_ITEM_LABEL_VALUE | MENU_ITEM_HARDCODEDTEXT)) ==
            (MENU_ITEM_LABEL_VALUE | MENU_ITEM_HARDCODEDTEXT)) {
        const auto* text = static_cast<const WCHAR*>(menuItem->Data);
        const auto* colon = text ? wcschr(text, L':') : nullptr;
        if (colon) {
            std::wstring label(text, colon + 1);
            const float labelWidth = g_pFont->GetTextWidth(label.c_str());
            DrawMenuText(xPos, yPos, MENU_COLOR_OPAQUE | MENU_COLOR_YELLOW, const_cast<WCHAR*>(label.c_str()),
                         m_ItemTextWidth);
            DrawMenuText(xPos + labelWidth, yPos, MENU_TEXT_RGB_NORMAL, const_cast<WCHAR*>(colon + 1),
                         (std::max)(0.f, m_ItemTextWidth - labelWidth));
            return;
        }
    }
    if (menuItem->ActiveFlags & MENU_ITEM_HARDCODEDTEXT)
        DrawMenuText(xPos, yPos, col, (WCHAR*)menuItem->Data, m_ItemTextWidth);
    else
        DrawMenuText(xPos, yPos, col, gTitleScreen_Text[menuItem->TextIndex], m_ItemTextWidth);
}

//-----------------------------------------------------------------------------
// Name:
// Desc:
//-----------------------------------------------------------------------------
void DrawMenuDataInt(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex) {
    swprintf(MenuBuffer, L"%d", *(int*)menuItem->Data);

    FLOAT xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;
    ;
    FLOAT yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    if (menuItem->ActiveFlags & MENU_ITEM_ACTIVE)
        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_NORMAL, MenuBuffer, menuHeader->m_ItemDataWidth);
    else
        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_LOLITE, MenuBuffer, menuHeader->m_ItemDataWidth);
}

//-----------------------------------------------------------------------------
// Name:
// Desc:
//-----------------------------------------------------------------------------
void DrawMenuDataOnOff(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex) {
    FLOAT xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;
    FLOAT yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    WCHAR* strMenuItemText =
        *(bool*)menuItem->Data ? gTitleScreen_Text[TEXT_ON] : gTitleScreen_Text[TEXT_OFF];
    DWORD color = menuItem->ActiveFlags & MENU_ITEM_ACTIVE ? MENU_TEXT_RGB_NORMAL : MENU_TEXT_RGB_LOLITE;

    DrawMenuTextWithArrows((menuItem == menuHeader->highlightedMenuItem) ? TRUE : FALSE, xPos, yPos, color,
                           strMenuItemText, menuHeader->m_ItemDataWidth);
}

void DrawMenuDataYesNo(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex) {
    FLOAT xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;
    FLOAT yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    WCHAR* strMenuItemText = *(bool*)menuItem->Data ? TEXT_TABLE(TEXT_YES) : TEXT_TABLE(TEXT_NO);
    DWORD color = menuItem->ActiveFlags & MENU_ITEM_ACTIVE ? MENU_TEXT_RGB_NORMAL : MENU_TEXT_RGB_LOLITE;

    DrawMenuTextWithArrows((menuItem == menuHeader->highlightedMenuItem) ? TRUE : FALSE, xPos, yPos, color,
                           strMenuItemText, menuHeader->m_ItemDataWidth);
}

//-----------------------------------------------------------------------------
// Name:
// Desc:
//-----------------------------------------------------------------------------
void DrawMenuDataDWORD(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex) {
    FLOAT xPos, yPos;

    swprintf(MenuBuffer, L"%d", *(DWORD*)menuItem->Data);

    xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;
    yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;
    DrawMenuText(xPos, yPos, MENU_TEXT_RGB_NORMAL, MenuBuffer, menuHeader->m_ItemDataWidth);
}

////////////////////////////////////////////////////////////////
//
// Draw Slider (long)
//
////////////////////////////////////////////////////////////////
void DrawSliderDataLong(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex) {
    FLOAT xPos, yPos;
    SLIDER_DATA_LONG* sliderData = (SLIDER_DATA_LONG*)menuItem->Data;

    xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;
    yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    if (sliderData->DrawSlider) {
        DrawSliderDataSlider(xPos, yPos, *sliderData->Data, sliderData->Min, sliderData->Max,
                             (menuItem->ActiveFlags & MENU_ITEM_ACTIVE) != 0);
        xPos += MENU_DATA_WIDTH_SLIDER + MENU_TEXT_HSKIP;

        swprintf(MenuBuffer, L"%d%%",
                 (int)(100 * ((FLOAT)(*(sliderData->Data) - sliderData->Min)) /
                       (sliderData->Max - sliderData->Min)));
    } else {
        swprintf(MenuBuffer, L"%d", *(sliderData->Data));
    }

    BeginTextState();

    if (menuItem == menuHeader->highlightedMenuItem) {
        static WCHAR strLeftArrowString[3] = {0x2190, 0x0020, 0x0000};
        static WCHAR strRightArrowString[3] = {0x0020, 0x2192, 0x0000};

        wcscat(MenuBuffer, strRightArrowString);

        if (sliderData->DrawSlider)
            g_pFont->DrawText(xPos - (MENU_DATA_WIDTH_SLIDER + MENU_TEXT_HSKIP), yPos, MENU_TEXT_RGB_NORMAL,
                              strLeftArrowString, MENU_FONT_RIGHT);
        else
            g_pFont->DrawText(xPos, yPos, MENU_TEXT_RGB_NORMAL, strLeftArrowString, MENU_FONT_RIGHT);
    }

    if (menuItem->ActiveFlags & MENU_ITEM_ACTIVE)
        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_NORMAL, MenuBuffer, menuHeader->m_ItemDataWidth);
    else
        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_LOLITE, MenuBuffer, menuHeader->m_ItemDataWidth);
}

// unsigned long
void DrawSliderDataULong(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex) {
    FLOAT xPos, yPos;
    SLIDER_DATA_ULONG* sliderData = (SLIDER_DATA_ULONG*)menuItem->Data;

    xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;
    yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    if (sliderData->DrawSlider) {
        DrawSliderDataSlider(xPos, yPos, *sliderData->Data, sliderData->Min, sliderData->Max,
                             (menuItem->ActiveFlags & MENU_ITEM_ACTIVE) != 0);
        xPos += MENU_DATA_WIDTH_SLIDER + MENU_TEXT_HSKIP;
        swprintf(MenuBuffer, L"%d%%", *(sliderData->Data));
    } else {
        swprintf(MenuBuffer, L"%d", *(sliderData->Data));
    }

    BeginTextState();

    if (menuItem == menuHeader->highlightedMenuItem) {
        static WCHAR strLeftArrowString[3] = {0x2190, 0x0020, 0x0000};
        static WCHAR strRightArrowString[3] = {0x0020, 0x2192, 0x0000};

        wcscat(MenuBuffer, strRightArrowString);

        if (sliderData->DrawSlider)
            g_pFont->DrawText(xPos - (MENU_DATA_WIDTH_SLIDER + MENU_TEXT_HSKIP), yPos, MENU_TEXT_RGB_NORMAL,
                              strLeftArrowString, MENU_FONT_RIGHT);
        else
            g_pFont->DrawText(xPos, yPos, MENU_TEXT_RGB_NORMAL, strLeftArrowString, MENU_FONT_RIGHT);
    }

    if (menuItem->ActiveFlags & MENU_ITEM_ACTIVE)
        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_NORMAL, MenuBuffer, menuHeader->m_ItemDataWidth);
    else
        DrawMenuText(xPos, yPos, MENU_TEXT_RGB_LOLITE, MenuBuffer, menuHeader->m_ItemDataWidth);
}

////////////////////////////////////////////////////////////////
//
// Menu Not Implemented
//
////////////////////////////////////////////////////////////////
void DrawMenuNotImplemented(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex) {
    FLOAT xPos, yPos;

    xPos = menuHeader->m_XPos + menuHeader->m_ItemTextWidth + MENU_TEXT_GAP;
    yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    DrawMenuText(xPos, yPos, 0x0088ff, L"Not Implemented", menuHeader->m_ItemDataWidth);
}

////////////////////////////////////////////////////////////////
//
// Draw Spru Box: the position and width given are the inside
// pos and dimensions.
//
////////////////////////////////////////////////////////////////
extern D3DTexture* g_pBoxTexture;
extern D3DTexture* g_pTitleBoxTexture;
extern D3DTexture* g_pTitleSocketTexture;

void DrawNewTitleBox(FLOAT xPos, FLOAT yPos, FLOAT xSize, FLOAT ySize, int col, int trans) {
    if (!g_pTitleBoxTexture)
        return;
    const auto saved = fr::canvasState();
    auto& state = fr::canvasState();
    state = {};
    state.texture = g_pTitleBoxTexture;
    state.blend = true;
    state.alphaTest = false;
    xPos = floorf(xPos) - .5f;
    yPos = floorf(yPos) - .5f;
    const float titleScale = MenuTitleScale();
    const float centerX = xPos + xSize * .5f, anchorY = yPos - 23;
    // HeadingCorner atlas with a 32-unit integrated end extension (272x140).
    // Keep the original 48-pixel strip and mirrored corner sizes.
    auto quad = [&](float l, float t, float r, float b, float u0, float v0, float u1, float v1) {
        fr::ScreenVertex vertices[4]{};
        const float points[4][4] = {{l, t, u0, v0}, {r, t, u1, v0}, {r, b, u1, v1}, {l, b, u0, v1}};
        for (int i = 0; i < 4; ++i) {
            auto& v = vertices[i];
            v.sx = centerX + (points[i][0] - centerX) * titleScale;
            v.sy = anchorY + (points[i][1] - anchorY) * titleScale;
            v.tu = (points[i][2] + 32.f) / 272.f;
            v.tv = points[i][3] / 140.f;
            v.sz = MENU_SPRU_Z;
            v.rhw = MENU_SPRU_RHW;
            v.color = col;
        }
        fr::drawScreen(fr::Primitive::Quads, vertices, 4);
    };
    // Keep the shaft at its native aspect ratio. Build a symmetric, complete
    // flared foot from the atlas's intact left shoulder instead of clipping
    // the wider attachment to the narrow shaft rectangle.
    auto hanger = [&](float center) {
        quad(center - 14, yPos - 27, center + 14, yPos, 195.5f, 91, 223.5f, 64);
        quad(center - 25.5f, yPos, center, yPos + 16, 184, 64, 209.5f, 48);
        quad(center, yPos, center + 25.5f, yPos + 16, 209.5f, 64, 184, 48);
    };
    hanger(xPos + 128);
    hanger(xPos + xSize - 128);

    // Only atlas x=142..178 is replaced by the regenerated spring socket.
    // Every other pixel continues to use the unchanged original assembly.
    quad(xPos - 78, yPos, xPos + 64, yPos + 48, -32, 0, 110, 48);
    state.texture = g_pTitleSocketTexture;
    quad(xPos + 64, yPos, xPos + 100, yPos + 48, 110, 0, 146, 48);
    state.texture = g_pTitleBoxTexture;
    quad(xPos + 100, yPos, xPos + 140, yPos + 48, 146, 0, 186, 48);
    quad(xPos + 140, yPos, xPos + xSize - 140, yPos + 48, 186, 0, 186, 48);
    quad(xPos + xSize - 140, yPos, xPos + xSize - 100, yPos + 48, 186, 0, 146, 48);
    state.texture = g_pTitleSocketTexture;
    quad(xPos + xSize - 100, yPos, xPos + xSize - 64, yPos + 48, 146, 0, 110, 48);
    state.texture = g_pTitleBoxTexture;
    quad(xPos + xSize - 64, yPos, xPos + xSize + 78, yPos + 48, 110, 0, -32, 48);
    state = saved;
}
// Shared engine atlas frame: keep filtering inside its 32x32 cell and extend
// the residual edge shadow to transparent pixels outside the original bounds.
// mode: 0 filled, 1 outline, 2 top/bottom tabs (the middle stays untouched).
static void DrawEngineFrame(float x, float y, float width, float height, float u, float v, int mode) {
    if (width <= 0 || height <= 0)
        return;
    const auto saved = fr::canvasState();
    auto& state = fr::canvasState();
    state = {};
    state.texture = g_pBoxTexture;
    state.blend = true;
    state.alphaModulate = true;
    state.alphaTest = false;
    // Box atlas coordinates are authored in the original 128-pixel space.
    const float atlasScaleX = g_pBoxTexture ? g_pBoxTexture->width / 128.f : 1.f;
    const float atlasScaleY = g_pBoxTexture ? g_pBoxTexture->height / 128.f : 1.f;
    width = floorf(width);
    height = floorf(height);
    const float bx = width < 32 ? width * .5f : 16;
    const float by = height < 32 ? height * .5f : (mode == 2 ? 13.f : 16.f);
    const float xs[] = {-4, 0, bx, width - bx, width, width + 4};
    const float ys[] = {-4, 0, by, height - by, height, height + 4};
    const float us[] = {u + .5f, u + .5f, u + 16, u + 16, u + 31.5f, u + 31.5f};
    const float vs[] = {v + .5f,   v + .5f,  v + (mode == 2 ? 13 : 16), v + (mode == 2 ? 19 : 16),
                        v + 31.5f, v + 31.5f};
    fr::ScreenVertex vertices[100]{};
    int count = 0;
    for (int row = 0; row < 5; ++row)
        for (int col = 0; col < 5; ++col) {
            if ((mode == 1 && row == 2 && col == 2) || (mode == 2 && row == 2))
                continue;
            const int corners[4][2] = {{col, row}, {col + 1, row}, {col + 1, row + 1}, {col, row + 1}};
            for (const auto& corner : corners) {
                const int cx = corner[0], cy = corner[1];
                auto& out = vertices[count++];
                out.sx = floorf(x) + xs[cx] - .5f;
                out.sy = floorf(y) + ys[cy] - .5f;
                out.sz = MENU_SPRU_Z;
                out.rhw = MENU_SPRU_RHW;
                out.tu = us[cx] * atlasScaleX;
                out.tv = vs[cy] * atlasScaleY;
                out.color = (cx == 0 || cx == 5 || cy == 0 || cy == 5) ? 0x00ffffff : 0xffffffff;
            }
        }
    fr::drawScreen(fr::Primitive::Quads, vertices, count);
    state = saved;
}

void DrawNewSpruBox(FLOAT x, FLOAT y, FLOAT width, FLOAT height) {
    DrawEngineFrame(x, y, width, height, 34, 0, 0);
}

// Opaque picture inside a menu (texture loaded with normalized coordinates).
void DrawMenuImage(D3DTexture* texture, FLOAT x, FLOAT y, FLOAT width, FLOAT height) {
    if (!texture || width <= 0 || height <= 0)
        return;
    const auto saved = fr::canvasState();
    auto& state = fr::canvasState();
    state = {};
    state.texture = texture;
    state.blend = false;
    state.alphaTest = false;
    const float points[4][4] = {{x, y, 0, 0}, {x + width, y, 1, 0}, {x + width, y + height, 1, 1},
                                {x, y + height, 0, 1}};
    fr::ScreenVertex vertices[4]{};
    for (int i = 0; i < 4; ++i) {
        vertices[i].sx = floorf(points[i][0]) - .5f;
        vertices[i].sy = floorf(points[i][1]) - .5f;
        vertices[i].tu = points[i][2];
        vertices[i].tv = points[i][3];
        vertices[i].sz = MENU_SPRU_Z;
        vertices[i].rhw = MENU_SPRU_RHW;
        vertices[i].color = 0xffffffff;
    }
    fr::drawScreen(fr::Primitive::Quads, vertices, 4);
    state = saved;
}

void DrawNewSpruOutlineBox(FLOAT x, FLOAT y, FLOAT width, FLOAT height) {
    DrawEngineFrame(x, y, width, height, 0, 0, 1);
}

void DrawNewSpruBoxWithTabs(FLOAT x, FLOAT y, FLOAT width, FLOAT height) {
    DrawEngineFrame(x + 20, y - 9, width - 40, height + 18, 0, 34, 2);
    DrawNewSpruBox(x, y, width, height);
}
void DrawSpruBox(FLOAT xPos, FLOAT yPos, FLOAT xSize, FLOAT ySize, int col, int trans) {
    VERTEX_TEX1 verts[4 * 5];
    FLOAT offU, offV;
    FLOAT menuSpruWidth, menuSpruHeight, menuCornerWidth, menuCornerHeight;

    // get border dimensions
    menuSpruWidth = MENU_SPRU_WIDTH * gMenuWidthScale;
    menuSpruHeight = MENU_SPRU_WIDTH * gMenuHeightScale;
    menuCornerWidth = MENU_CORNER_WIDTH * gMenuWidthScale;
    menuCornerHeight = MENU_CORNER_HEIGHT * gMenuHeightScale;

    // Tpage offsets
    offV = (col * 66.0f) / 256.0f;
    if (trans == 1) {
        offU = 65.0f / 256.0f;
    } else {
        offU = 0.0f / 256.0f;
    }

    ZBUFFER_OFF();
    FOG_OFF();
    if (trans == 0) {
        // Draw background transparent poly
        verts[0].sx = xPos;
        verts[0].sy = yPos;
        verts[1].sx = xPos + xSize;
        verts[1].sy = yPos;
        verts[2].sx = xPos + xSize;
        verts[2].sy = yPos + ySize;
        verts[3].sx = xPos;
        verts[3].sy = yPos + ySize;

        verts[0].sz = verts[1].sz = verts[2].sz = verts[3].sz = MENU_SPRU_Z;
        verts[0].rhw = verts[1].rhw = verts[2].rhw = verts[3].rhw = MENU_SPRU_RHW;
        verts[0].color = verts[1].color = verts[2].color = verts[3].color = 0xb0181818;

        // Set colours
        BLEND_ALPHA();
        BLEND_SRC(fr::SourceAlpha);
        BLEND_DEST(fr::InverseSourceAlpha);

        // Draw background poly
        SET_TPAGE(-1);
        fr::drawScreen(fr::Primitive::Quads, verts, 4);
    } else if (trans == 1) {
        // Draw background solid poly
        verts[0].sx = xPos;
        verts[0].sy = yPos;
        verts[1].sx = xPos + xSize;
        verts[1].sy = yPos;
        verts[2].sx = xPos + xSize;
        verts[2].sy = yPos + ySize;
        verts[3].sx = xPos;
        verts[3].sy = yPos + ySize;

        verts[0].sz = verts[1].sz = verts[2].sz = verts[3].sz = MENU_SPRU_Z;
        verts[0].rhw = verts[1].rhw = verts[2].rhw = verts[3].rhw = MENU_SPRU_RHW;
        verts[0].color = verts[1].color = verts[2].color = verts[3].color = 0xffffffff;

        verts[0].tu = 85.0f / 256.0f;
        verts[0].tv = 20.0f / 256.0f + offV;
        verts[1].tu = 110.0f / 256.0f;
        verts[1].tv = 20.0f / 256.0f + offV;
        verts[2].tu = 110.0f / 256.0f;
        verts[2].tv = 50.0f / 256.0f + offV;
        verts[3].tu = 85.0f / 256.0f;
        verts[3].tv = 50.0f / 256.0f + offV;

        BLEND_OFF();
        SET_TPAGE(TPAGE_SPRU);
        fr::drawScreen(fr::Primitive::Quads, verts, 4);
    }

    ////////////////////////////////////////////////////////////////
    // Draw border
    SET_TPAGE(TPAGE_SPRU);
    BLEND_OFF();

    FLOAT x1 = xPos - menuSpruWidth;
    FLOAT x2 = xPos - menuSpruWidth + menuCornerWidth;
    FLOAT x3 = xPos + menuSpruWidth + xSize - menuCornerWidth;
    FLOAT x4 = xPos + menuSpruWidth + xSize;

    FLOAT y1 = yPos - menuSpruHeight;
    FLOAT y2 = yPos - menuSpruHeight + menuCornerHeight;
    FLOAT y3 = yPos + menuSpruHeight + ySize - menuCornerHeight;
    FLOAT y4 = yPos + menuSpruHeight + ySize;

    FLOAT tu1 = 1.0f / 256.0f + offU;
    FLOAT tu2 = 33.0f / 256.0f + offU;
    FLOAT tu3 = 33.0f / 256.0f + offU;
    FLOAT tu4 = 65.0f / 256.0f + offU;
    FLOAT tv1 = 1.0f / 256.0f + offV;
    FLOAT tv2 = 33.0f / 256.0f + offV;
    FLOAT tv3 = 33.0f / 256.0f + offV;
    FLOAT tv4 = 65.0f / 256.0f + offV;

    WORD indices[] = {
        4,  5,  6,  7,  // Top left corner
        5,  8,  11, 6,  // Top bar
        8,  9,  10, 11, // Top right corner
        7,  6,  17, 16, // Left bar
        11, 10, 13, 12, // Right bar
        16, 17, 18, 19, // Bottom left corner
        17, 12, 15, 18, // Bottom bar
        12, 13, 14, 15, // Bottom right corner
    };

    for (DWORD i = 0; i < 16; i++) {
        verts[i + 4].sz = MENU_SPRU_Z;
        verts[i + 4].rhw = MENU_SPRU_RHW;
        verts[i + 4].color = 0xffffffff;
    }

    // Top left
    verts[4].sx = x1;
    verts[4].sy = y1;
    verts[5].sx = x2;
    verts[5].sy = y1;
    verts[6].sx = x2;
    verts[6].sy = y2;
    verts[7].sx = x1;
    verts[7].sy = y2;

    verts[4].tu = tu1;
    verts[4].tv = tv1;
    verts[5].tu = tu2;
    verts[5].tv = tv1;
    verts[6].tu = tu2;
    verts[6].tv = tv2;
    verts[7].tu = tu1;
    verts[7].tv = tv2;

    // Top right
    verts[8].sx = x3;
    verts[8].sy = y1;
    verts[9].sx = x4;
    verts[9].sy = y1;
    verts[10].sx = x4;
    verts[10].sy = y2;
    verts[11].sx = x3;
    verts[11].sy = y2;

    verts[8].tu = tu3;
    verts[8].tv = tv1;
    verts[9].tu = tu4;
    verts[9].tv = tv1;
    verts[10].tu = tu4;
    verts[10].tv = tv2;
    verts[11].tu = tu3;
    verts[11].tv = tv2;

    // bottom right
    verts[12].sx = x3;
    verts[12].sy = y3;
    verts[13].sx = x4;
    verts[13].sy = y3;
    verts[14].sx = x4;
    verts[14].sy = y4;
    verts[15].sx = x3;
    verts[15].sy = y4;

    verts[12].tu = tu3;
    verts[12].tv = tv3;
    verts[13].tu = tu4;
    verts[13].tv = tv3;
    verts[14].tu = tu4;
    verts[14].tv = tv4;
    verts[15].tu = tu3;
    verts[15].tv = tv4;

    // Bottom left
    verts[16].sx = x1;
    verts[16].sy = y3;
    verts[17].sx = x2;
    verts[17].sy = y3;
    verts[18].sx = x2;
    verts[18].sy = y4;
    verts[19].sx = x1;
    verts[19].sy = y4;

    verts[16].tu = tu1;
    verts[16].tv = tv3;
    verts[17].tu = tu2;
    verts[17].tv = tv3;
    verts[18].tu = tu2;
    verts[18].tv = tv4;
    verts[19].tu = tu1;
    verts[19].tv = tv4;

    fr::drawScreen(fr::Primitive::Quads, verts, 32, indices);
}

////////////////////////////////////////////////////////////////
//
// DrawScale:
//
////////////////////////////////////////////////////////////////
void DrawScale(FLOAT percent, FLOAT xPos, FLOAT yPos, FLOAT xSize, FLOAT ySize) {
    VERTEX_TEX1 verts[4];
    VERTEX_TEX1* vert;
    long col, r, g, b;
    static FLOAT timer = ZERO;

    vert = verts;

    xPos *= gMenuWidthScale;
    yPos *= gMenuHeightScale;
    xSize *= gMenuWidthScale * percent / 100.0f;
    ySize *= gMenuHeightScale;

    // Calculate coordinates of box corners
    vert[0].sx = xPos;
    vert[0].sy = yPos;
    vert[1].sx = xPos + xSize;
    vert[1].sy = yPos;
    vert[2].sx = xPos + xSize;
    vert[2].sy = yPos + ySize;
    vert[3].sx = xPos;
    vert[3].sy = yPos + ySize;

    // - near/far clipping occurs even if ZENABLE is false, so set reasonable z value
    //    vert[0].sz = vert[1].sz = vert[2].sz = vert[3].sz = 300;
    vert[0].sz = vert[1].sz = vert[2].sz = vert[3].sz = 0;
    //$END_MODIFICATIONS
    vert[0].rhw = vert[1].rhw = vert[2].rhw = vert[3].rhw = 1;

    // Set colours
    // timer += TimeStep;
    // col = (long)(255.0 * (1.0 + sin(timer * 2)) / 2);
    // col = col << 24 | 0xffffff;
    r = (long)(255.0f - percent * 2.55f);
    if (r < 0)
        r = 0;

    g = (long)(percent * 2.55f);
    if (g > 255)
        g = 255;

    b = 0;

    col = 0xbb << 24 | r << 16 | g << 8 | b;

    vert[0].color = vert[3].color = 0xbbff0000;
    vert[1].color = vert[2].color = col;

    // set uvs
    vert[0].tu = 0.0f / 256.0f;
    vert[0].tv = 230.0f / 256.0f;
    vert[1].tu = 182.0f / 256.0f;
    vert[1].tv = 230.0f / 256.0f;
    vert[2].tu = 182.0f / 256.0f;
    vert[2].tv = 256.0f / 256.0f;
    vert[3].tu = 0.0f / 256.0f;
    vert[3].tv = 256.0f / 256.0f;

    // Draw background poly
    SET_TPAGE(-1);
    FOG_OFF();
    BLEND_SRC(fr::One);
    BLEND_DEST(fr::One);
    BLEND_ON();
    fr::drawScreen(fr::Primitive::Quads, vert, 4);
}

////////////////////////////////////////////////////////////////
//
// Draw Slider
//
////////////////////////////////////////////////////////////////
void DrawSliderDataSlider(FLOAT xPos, FLOAT yPos, long value, long min, long max, bool active) {
    FLOAT fraction, xSize, ySize;
    VERTEX_TEX1 vert[4];
    long col, r, g, b;
    static FLOAT timer = ZERO;

    SET_TPAGE(-1);
    FOG_OFF();
    ZBUFFER_OFF();
    BLEND_SRC(fr::SourceAlpha);
    BLEND_DEST(fr::InverseSourceAlpha);
    BLEND_ALPHA();

    fraction = ((FLOAT)(value - min)) / (max - min);

    // Draw background poly

    xPos *= gMenuWidthScale;
    yPos = (yPos + MENU_TEXT_HEIGHT) * gMenuHeightScale;
    xSize = gMenuWidthScale * MENU_DATA_WIDTH_SLIDER;
    ySize = gMenuHeightScale * MENU_TEXT_HEIGHT;

    yPos += 3;

    vert[0].sx = xPos;
    vert[0].sy = yPos - 2;
    vert[1].sx = xPos + xSize;
    vert[1].sy = yPos - ySize - 2;
    vert[2].sx = xPos + xSize;
    vert[2].sy = yPos;
    vert[3].sx = xPos;
    vert[3].sy = yPos;

    // - near/far clipping occurs even if ZENABLE is false, so set reasonable z value
    //    vert[0].sz = vert[1].sz = vert[2].sz = vert[3].sz = 300;
    vert[0].sz = vert[1].sz = vert[2].sz = vert[3].sz = 0;
    //$END_MODIFICATIONS
    vert[0].rhw = vert[1].rhw = vert[2].rhw = vert[3].rhw = 1;

    col = 0x80000000;
    vert[0].color = vert[1].color = vert[2].color = vert[3].color = col;

    fr::drawScreen(fr::Primitive::Fan, vert, 4);

    // Foreground poly

    xSize = gMenuWidthScale * fraction * MENU_DATA_WIDTH_SLIDER;
    ySize = gMenuHeightScale * MENU_TEXT_HEIGHT * fraction;

    // Calculate coordinates of box corners
    vert[0].sx = xPos;
    vert[0].sy = yPos - 2;
    vert[1].sx = xPos + xSize;
    vert[1].sy = yPos - ySize - 2;
    vert[2].sx = xPos + xSize;
    vert[2].sy = yPos;
    vert[3].sx = xPos;
    vert[3].sy = yPos;

    r = (long)(255.0f - fraction * 255.0f);
    if (r < 0)
        r = 0;

    g = (long)(fraction * 255.0f);
    if (g > 255)
        g = 255;

    b = 0;

    col = 0xbb << 24 | r << 16 | g << 8 | b;

    vert[0].color = vert[3].color = 0xbbff0000;
    vert[1].color = vert[2].color = col;

    if (active) {
        BLEND_SRC(fr::One);
        BLEND_DEST(fr::One);
        BLEND_ON();
    }

    fr::drawScreen(fr::Primitive::Fan, vert, 4);
}
