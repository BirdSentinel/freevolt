#include "race/fr_race_split_screen.h"
#include "camera/fr_camera_weapon_view.h"
#include <algorithm>
#include <cmath>
#include "render/fr_render_frontend_scene.h"
#include "render/fr_render_frame.h"
#include "ui/fr_ui_scene_objects.h"
#include "system/fr_system_engine_headers.h"
#include "render/fr_render_canvas.h"
#include "render/fr_render_sparks.h"
#include "race/fr_race_backdrop.h"
#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_text.h"
#undef bool
#undef min
#undef max

long FrWeaponCameraEnabled = 1;

void FrFlushSceneTransparency();

namespace {
// The original inset: 120x90 at (504,192) on the 640x480 HUD, kept against the
// right edge of wide windows.
constexpr float insetX = 504, insetY = 192, insetWidth = 120, insetHeight = 90;
constexpr float frameInset = 2;
// The outline atlas has a five-unit inner border. Its origin is two units
// outside the viewport, leaving three units to exclude from the rendered image.
constexpr float imageInset = 3;
constexpr float cornerCut = 7;

FrMenuItem* settingItem = nullptr;

void drawSetting(FrMenuHeader* menu, MENU*, FrMenuItem* item, int index) {
    DrawMenuTextWithArrows(item == menu->highlightedMenuItem, menu->m_XPos + menu->m_ItemTextWidth + MENU_TEXT_GAP,
                           menu->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * index, MENU_TEXT_RGB_NORMAL,
                           const_cast<wchar_t*>(FrWeaponCameraEnabled ? L"On" : L"Off"), menu->m_ItemDataWidth);
}

void removeWeaponCamera() {
    if (CAM_WeaponCamera && CAM_WeaponCamera->Flag != CAMERA_FLAG_FREE)
        RemoveCamera(CAM_WeaponCamera);
    CAM_WeaponCamera = nullptr;
}

// The rocket can be freed without detaching the camera (for example when the
// object system is reset), so confirm it is still a live firework.
bool followsLiveRocket() {
    if (!CAM_WeaponCamera || CAM_WeaponCamera->Flag == CAMERA_FLAG_FREE || !CAM_WeaponCamera->Object)
        return false;
    for (auto* obj = OBJ_ObjectHead; obj; obj = obj->next)
        if (obj == CAM_WeaponCamera->Object)
            return obj->Type == OBJECT_TYPE_FIREWORK;
    return false;
}

void drawFrame(float x, float y) {
    const auto saved = fr::canvasState();
    FrSetUiRendering(1);
    DrawNewSpruOutlineBox(x - frameInset, y - frameInset,
                          insetWidth + 2 * frameInset, insetHeight + 2 * frameInset);
    FrSetUiRendering(0);
    fr::canvasState() = saved;
}
} // namespace

long FrWeaponCameraAllowed() {
    return FrWeaponCameraEnabled && !FrBackdropRacing && !FrSplitInput.racing && PLR_LocalPlayer;
}

void FrUpdateWeaponCamera() {
    if (!CAM_WeaponCamera)
        return;
    if (!FrWeaponCameraEnabled || !followsLiveRocket()) {
        removeWeaponCamera();
        return;
    }
    UpdateCamera(CAM_WeaponCamera);
}

void FrDrawWeaponCamera(FrontendScene& scene) {
    if (!CAM_WeaponCamera || !CAM_MainCamera || GameSettings.Paws || !followsLiveRocket())
        return;
    auto* camera = CAM_WeaponCamera;
    // HUD coordinates are scaled about the screen centre on non-4:3 windows;
    // world viewports use the unscaled 640x480 logical target.
    const float aspect = FrHorizontalScale();
    const float scaleX = std::min(1.f, aspect), scaleY = std::min(1.f, 1.f / aspect);
    // DrawEngineFrame floors its origin; use the same grid for the image mask.
    const float hudX = std::floor(insetX + FrWideOffset()), hudY = insetY;
    const float left = 320 + (hudX - 320) * scaleX, top = 240 + (hudY - 240) * scaleY;
    const float width = insetWidth * scaleX, height = insetHeight * scaleY;

    const auto savedStep = TimeStep;
    const char savedCamera = CameraCount;
    // Render handlers animate with TimeStep; the main view already advanced them.
    TimeStep = 0;
    CameraCount = char(camera - Camera);
    // The unscaled size keeps a 4:3 view with the main view's vertical field of
    // view; the centre and clip rectangle then move onto the scaled HUD inset.
    SetViewport(left, top, insetWidth, insetHeight, BaseGeomPers + camera->Lens);
    RenderSettings.GeomCentreX = left + width * .5f;
    RenderSettings.GeomCentreY = top + height * .5f;
    ScreenLeftClip = ScreenLeftClipGuard = left;
    ScreenRightClip = ScreenRightClipGuard = left + width - 1;
    ScreenTopClip = ScreenTopClipGuard = top;
    ScreenBottomClip = ScreenBottomClipGuard = top + height - 1;
    SetCameraVisiMask(&camera->WPos);
    SetCameraView(&camera->WMatrix, &camera->WPos, 0);

    FrSetSceneScissor(left + imageInset * scaleX, top + imageInset * scaleY,
                      left + width - imageInset * scaleX, top + height - imageInset * scaleY,
                      cornerCut * scaleX, cornerCut * scaleY);
    const long fogColor = camera->SpecialFog ? camera->SpecialFogColor : CurrentLevelInfo.FogColor;
    FOG_COLOR(fogColor);
    FrClearSceneRegion(unsigned(fogColor));
    if (Skybox && !camera->SpecialFog) {
        FOG_OFF();
        BLEND_OFF();
        RenderSkybox();
    }
    // Screen-space semi-transparent polygons were projected for the main view.
    ResetSemiList();
    scene.draw();
    FrDrawFrontendObjects();
    DrawAllPickups();
    FrBeginSceneEffects();
    Draw3dPolyList();
    DrawSkidMarks();
    DrawAllCarShadows();
    DrawSemiList();
    DrawSparks();
    DrawTrails();
    FrFlushSceneTransparency();
    FrClearSceneScissor();

    CameraCount = savedCamera;
    TimeStep = savedStep;
    FOG_COLOR(CAM_MainCamera->SpecialFog ? CAM_MainCamera->SpecialFogColor : CurrentLevelInfo.FogColor);
    SetViewport(0, 0, 640, 480, BaseGeomPers + CAM_MainCamera->Lens);
    SetCameraVisiMask(&CAM_MainCamera->WPos);
    SetCameraView(&CAM_MainCamera->WMatrix, &CAM_MainCamera->WPos, 0);
    drawFrame(hudX, hudY);
}

void FrAddWeaponCameraSetting(FrMenuHeader* menu) {
    menu->AddMenuItem(L"Rocket camera");
    settingItem = menu->menuItems[menu->menuItemCount - 1];
    settingItem->DrawFunc = drawSetting;
    settingItem->ActiveFlags |= MENU_ITEM_VALUE_SELECTOR;
    menu->m_ItemDataWidth = std::max(menu->m_ItemDataWidth, 110.f);
}

int FrIsWeaponCameraSetting(const FrMenuItem* item) {
    return item && item->DrawFunc == drawSetting;
}

int FrHandleWeaponCameraSetting(FrMenuHeader* menu, unsigned long input) {
    if (input == MENU_INPUT_SELECT && menu->highlightedMenuItem == settingItem)
        return SelectNextMenuItem(menu, menu->activeMenu, menu->highlightedMenuItem);
    if ((input != MENU_INPUT_LEFT && input != MENU_INPUT_RIGHT) || menu->highlightedMenuItem != settingItem)
        return 0;
    FrWeaponCameraEnabled = input == MENU_INPUT_RIGHT;
    return 1;
}
