#include "platform/fr_platform_sdl_platform.h"
#include "system/fr_system_engine.h"
#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_text.h"
#include "level/fr_level_multiplayer_catalogue.h"
#include "race/fr_race_backdrop.h"
#include <string>
#include <stdexcept>
namespace {
long controllerPage = 0;
std::wstring settingNames[MENU_MAX_ITEMS], settingValues[MENU_MAX_ITEMS];
long settingCycles[MENU_MAX_ITEMS]{};
void updateSetting(FrMenuHeader* h, int row, const wchar_t* text) {
    const std::wstring full(text);
    const auto colon = full.find(L':');
    settingNames[row] = full.substr(0, colon);
    settingValues[row] = colon == std::wstring::npos ? L"" : full.substr(colon + 1);
    while (!settingValues[row].empty() && settingValues[row][0] == L' ')
        settingValues[row].erase(0, 1);
    h->menuItems[row]->Data = (void*)settingNames[row].c_str();
}
void drawSetting(FrMenuHeader* h, MENU*, FrMenuItem* item, int row) {
    const float x = h->m_XPos + h->m_ItemTextWidth + MENU_TEXT_GAP;
    const float y = h->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * row;
    DrawMenuTextWithArrows(settingCycles[row] && item == h->highlightedMenuItem,
                          x, y, MENU_TEXT_RGB_NORMAL, (WCHAR*)settingValues[row].c_str(),
                          h->m_ItemDataWidth - g_pFont->GetTextWidth(L" >"));
}
void addSetting(FrMenuHeader* h, const wchar_t* text, long cycles = TRUE) {
    const int row = h->menuItemCount;
    h->AddMenuItem(L"");
    updateSetting(h, row, text);
    h->menuItems[row]->DrawFunc = drawSetting;
    settingCycles[row] = cycles;
    if (cycles) h->menuItems[row]->ActiveFlags |= MENU_ITEM_VALUE_SELECTOR;
    h->m_ItemTextWidth = Max(h->m_ItemTextWidth, g_pFont->GetTextWidth(settingNames[row].c_str()));
}
void finishSettingsLayout(FrMenuHeader* h, float valueWidth) {
    h->m_ItemDataWidth = Min(valueWidth, 560.f - h->m_ItemTextWidth - MENU_TEXT_GAP);
}
void videoLayout(FrMenuHeader* h) {
    h->menuItemCount = short(FV_DISPLAY_SETTING_COUNT - (FrDesktopCustomFps() ? 0 : 1));
    if (h->activeMenu->CurrentItemIndex >= h->menuItemCount)
        h->activeMenu->CurrentItemIndex = h->menuItemCount - 1;
    h->CalcMenuDimensions(h->activeMenu);
    h->m_XSize = h->m_DestXSize;
    h->m_YSize = h->m_DestYSize;
}
void videoCreate(FrMenuHeader* h, MENU*) {
    for (int i = 0; i < FV_DISPLAY_SETTING_COUNT; ++i)
        addSetting(h, FrDisplaySettingLabel(i));
    finishSettingsLayout(h, 280);
    h->menuItemCount -= FrDesktopCustomFps() ? 0 : 1;
}
void videoDraw(FrMenuHeader* h, MENU*) {
    for (int i = 0; i < FV_DISPLAY_SETTING_COUNT; ++i)
        updateSetting(h, i, FrDisplaySettingLabel(i));
}
BOOL videoInput(FrMenuHeader* h, DWORD input) {
    const long row = h->activeMenu->CurrentItemIndex;
    if (input == MENU_INPUT_SELECT && (row == FV_DISPLAY_VSYNC || row == FV_DISPLAY_FPS_COUNTER))
        return SelectNextMenuItem(h, h->activeMenu, nullptr);
    if (input == MENU_INPUT_BACK)
        return MenuGoBack(h, h->activeMenu, nullptr);
    if (input == MENU_INPUT_UP)
        return SelectPreviousMenuItem(h, h->activeMenu, nullptr);
    if (input == MENU_INPUT_DOWN)
        return SelectNextMenuItem(h, h->activeMenu, nullptr);
    if (input == MENU_INPUT_LEFT || input == MENU_INPUT_RIGHT || input == MENU_INPUT_SELECT) {
        FrChangeDisplaySetting(row, input == MENU_INPUT_LEFT ? -1 : 1);
        if (row == FV_DISPLAY_FPS_LIMIT) videoLayout(h);
        return TRUE;
    }
    return FALSE;
}
void controlsCreate(FrMenuHeader* h, MENU*) {
    addSetting(h, controllerPage ? L"Device: Controller" : L"Device: Keyboard");
    for (int i = 0; i < FV_ACTION_COUNT; ++i)
        addSetting(h, FrBindingLabel(i, controllerPage), FALSE);
    addSetting(h, FrPromptStyleLabel());
    h->AddMenuItem(L"Restore defaults");
    finishSettingsLayout(h, 280);
}
void controlsDraw(FrMenuHeader* h, MENU*) {
    updateSetting(h, 0, controllerPage ? L"Device: Controller" : L"Device: Keyboard");
    for (int i = 0; i < FV_ACTION_COUNT; ++i)
        updateSetting(h, i + 1, FrBindingLabel(i, controllerPage));
    updateSetting(h, FV_ACTION_COUNT + 1, FrPromptStyleLabel());
}
BOOL controlsInput(FrMenuHeader* h, DWORD input) {
    if (FrInputSuppressed())
        return FALSE;
    if (input == MENU_INPUT_BACK)
        return MenuGoBack(h, h->activeMenu, nullptr);
    if (input == MENU_INPUT_UP)
        return SelectPreviousMenuItem(h, h->activeMenu, nullptr);
    if (input == MENU_INPUT_DOWN)
        return SelectNextMenuItem(h, h->activeMenu, nullptr);
    const int row = h->activeMenu->CurrentItemIndex;
    if (row == 0 && (input == MENU_INPUT_LEFT || input == MENU_INPUT_RIGHT || input == MENU_INPUT_SELECT)) {
        controllerPage = !controllerPage;
        return TRUE;
    }
    if (row == FV_ACTION_COUNT + 1 &&
        (input == MENU_INPUT_LEFT || input == MENU_INPUT_RIGHT || input == MENU_INPUT_SELECT)) {
        FrChangePromptStyle(input == MENU_INPUT_LEFT ? -1 : 1);
        return TRUE;
    }
    if (input == MENU_INPUT_SELECT) {
        if (row == FV_ACTION_COUNT + 2)
            FrResetBindings();
        else if (row > 0 && row <= FV_ACTION_COUNT)
            FrStartBinding(row - 1, controllerPage);
        return TRUE;
    }
    return FALSE;
}
long frontendRows() {
    return FrBackdropMode == FR_BACKDROP_FRONTEND || FrBackdropMode == FR_BACKDROP_TRACK ? 2 : 1;
}
const wchar_t* frontendModeLabel() {
    static std::wstring label;
    label = std::wstring(L"Background: ") + FrBackdropModeName(FrBackdropMode);
    return label.c_str();
}
const wchar_t* frontendDetailLabel() {
    return FrBackdropMode == FR_BACKDROP_TRACK ? FrBackdropTrackLabel() : FrBackdropFrontendLabel();
}
void frontendLayout(FrMenuHeader* h) {
    h->menuItemCount = short(frontendRows());
    if (h->activeMenu->CurrentItemIndex >= h->menuItemCount)
        h->activeMenu->CurrentItemIndex = h->menuItemCount - 1;
    h->CalcMenuDimensions(h->activeMenu);
    // Resize the box at once to the visible rows.
    h->m_XSize = h->m_DestXSize;
    h->m_YSize = h->m_DestYSize;
}
void frontendCreate(FrMenuHeader* h, MENU*) {
    addSetting(h, frontendModeLabel());
    addSetting(h, frontendDetailLabel(), FALSE);
    h->m_ItemTextWidth = Max(h->m_ItemTextWidth, g_pFont->GetTextWidth(L"Frontend track"));
    finishSettingsLayout(h, 280);
    h->menuItemCount = short(frontendRows());
}
void frontendDraw(FrMenuHeader* h, MENU*) {
    updateSetting(h, 0, frontendModeLabel());
    updateSetting(h, 1, frontendDetailLabel());
}
BOOL frontendInput(FrMenuHeader* h, DWORD input) {
    if (input == MENU_INPUT_BACK) {
        // Mode changes apply on leaving; a scene or track choice applies as soon as it is made.
        if (FrBackdropKey() != FrBackdropLoadedKey)
            FrFrontendReload = TRUE;
        return MenuGoBack(h, h->activeMenu, nullptr);
    }
    if (input == MENU_INPUT_UP)
        return SelectPreviousMenuItem(h, h->activeMenu, nullptr);
    if (input == MENU_INPUT_DOWN)
        return SelectNextMenuItem(h, h->activeMenu, nullptr);
    const long row = h->activeMenu->CurrentItemIndex;
    if (row == 0 && (input == MENU_INPUT_LEFT || input == MENU_INPUT_RIGHT || input == MENU_INPUT_SELECT)) {
        // Keep the saved mode values stable while grouping the choices in the menu.
        static constexpr long modeOrder[] = {FR_BACKDROP_FRONTEND, FR_BACKDROP_TRACK,
                                             FR_BACKDROP_RANDOM_FRONTEND, FR_BACKDROP_RANDOM_TRACK};
        int index = 0;
        for (int i = 0; i < FR_BACKDROP_MODES; ++i) {
            if (modeOrder[i] == FrBackdropMode) {
                index = i;
                break;
            }
        }
        index = (index + (input == MENU_INPUT_LEFT ? FR_BACKDROP_MODES - 1 : 1)) % FR_BACKDROP_MODES;
        FrBackdropMode = modeOrder[index];
        frontendLayout(h);
        return TRUE;
    }
    if (row == 1 && input == MENU_INPUT_SELECT) {
        if (FrBackdropMode == FR_BACKDROP_TRACK)
            FrBeginBackdropTrackSelection();
        else
            FrBeginFrontendSelection();
        return TRUE;
    }
    return FALSE;
}
} // namespace
MENU FrVideoMenu = {
    TEXT_VIDEOSETTINGS, MENU_DEFAULT | MENU_CENTRE_X, videoCreate, videoInput, videoDraw, 100, 150};
MENU FrControlsMenu = {TEXT_CONTROLLERSETTINGS,
                       MENU_DEFAULT | MENU_CENTRE_X,
                       controlsCreate,
                       controlsInput,
                       controlsDraw,
                       60,
                       125};
MENU FrFrontendMenu = {
    (intptr_t)L"Frontend", MENU_DEFAULT | MENU_CENTRE_X, frontendCreate, frontendInput, frontendDraw, 100, 150};

long FrVideoCustomFpsActive() {
    return g_pMenuHeader && g_pMenuHeader->activeMenu == &FrVideoMenu &&
           FrVideoMenu.CurrentItemIndex == FV_DISPLAY_CUSTOM_FPS && FrDesktopCustomFps();
}

void FrTestVideoSettings() {
    auto* h = g_pMenuHeader;
    if (h->activeMenu != &FrVideoMenu || h->menuItemCount != 8 ||
        settingNames[0] != L"Renderer" || settingNames[1] != L"Window mode" ||
        settingNames[2] != L"Resolution")
        throw std::runtime_error("Video menu order failed");
    FrVideoMenu.CurrentItemIndex = FV_DISPLAY_FPS_LIMIT;
    videoInput(h, MENU_INPUT_RIGHT);
    if (!FrDesktopCustomFps() || h->menuItemCount != 9)
        throw std::runtime_error("Custom FPS row did not appear");
    videoInput(h, MENU_INPUT_DOWN);
    const long before = FrDesktopFpsLimit();
    videoInput(h, MENU_INPUT_RIGHT);
    if (!FrVideoCustomFpsActive() || FrDesktopFpsLimit() != before + 1)
        throw std::runtime_error("Custom FPS row input failed");
    videoInput(h, MENU_INPUT_UP);
    videoInput(h, MENU_INPUT_LEFT);
    if (FrDesktopCustomFps() || h->menuItemCount != 8)
        throw std::runtime_error("Custom FPS row did not hide");
    FrVideoMenu.CurrentItemIndex = 0;
}
