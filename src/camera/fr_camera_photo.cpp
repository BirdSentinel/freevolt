#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <chrono>
#include <stdexcept>
#include "camera/fr_camera_photo.h"
#include "platform/fr_platform_sdl_platform.h"
#include "render/fr_render_vulkan_renderer.h"
#include "render/fr_render_frame.h"
#include "nav/fr_nav_route_guide.h"
#include "race/fr_replay_archive.h"
#include "race/fr_race_split_screen.h"
#include "race/fr_race_backdrop.h"
#include "network/fr_network_session.h"
#include "system/fr_system_engine_headers.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_control_hints.h"
#include "ui/fr_ui_menu_text.h"
#include "input/fr_input_gamepad.h"
#include "render/fr_render_sparks.h"
#include "render/fr_render_world.h"
#include "sound/fr_sound_music.h"
#include "ui/fr_ui_text.h"
#undef bool
namespace {
bool active = false, capture = false, clickHeld = false, hudHidden = false, hudHeld = false;
long savedPause = 0;
CAMERA savedCamera{};
unsigned long frozenTime = 0;
float yaw = 0, pitch = 0, roll = 0, fov = 60;
std::wstring notice;
std::chrono::steady_clock::time_point noticeExpires = std::chrono::steady_clock::time_point::max();
FrVector3 testCarPosition{};
float testRaceTime=0;
SDL_Gamepad* pad() { return SDL_GetGamepadFromID(FrActiveMenuGamepad()); }
bool button(SDL_Gamepad* p, SDL_GamepadButton b) { return p && SDL_GetGamepadButton(p,b); }
float axis(SDL_Gamepad* p, SDL_GamepadAxis a) {
    const float v = p ? SDL_GetGamepadAxis(p,a)/32767.f : 0;
    return (std::abs)(v) < .18f ? 0 : std::copysign(((std::abs)(v)-.18f)/.82f,v);
}
void applyCamera() {
    const float cp=std::cos(pitch), sp=std::sin(pitch), cy=std::cos(yaw), sy=std::sin(yaw), cr=std::cos(roll), sr=std::sin(roll);
    const float right[3]={cy,0,-sy}, up[3]={-sy*sp,cp,-cy*sp}, forward[3]={sy*cp,sp,cy*cp};
    for(int i=0;i<3;++i) {
        CAM_MainCamera->WMatrix.m[i]=right[i]*cr+up[i]*sr;
        CAM_MainCamera->WMatrix.m[3+i]=up[i]*cr-right[i]*sr;
        CAM_MainCamera->WMatrix.m[6+i]=forward[i];
    }
    CAM_MainCamera->Lens = 240.f / std::tan(fov * .00872664626f) - BaseGeomPers;
    CAM_MainCamera->Shake = 0;
    SetViewport(0,0,640,480,BaseGeomPers + CAM_MainCamera->Lens);
    SetCameraVisiMask(&CAM_MainCamera->WPos);
    SetCameraView(&CAM_MainCamera->WMatrix,&CAM_MainCamera->WPos,0);
}
void photoControls(SDL_Gamepad* p, const bool* keys, Uint32 mouse, float mx, float my, float wheel, float dt) {
    const bool hide = keys[SDL_SCANCODE_H] || button(p,SDL_GAMEPAD_BUTTON_WEST);
    if (hide && !hudHeld) hudHidden = !hudHidden;
    hudHeld = hide;
    const auto key = [&](SDL_Scancode k) { return keys[k] ? 1.f : 0.f; };
    yaw += axis(p,SDL_GAMEPAD_AXIS_RIGHTX)*dt*1.7f;
    pitch += axis(p,SDL_GAMEPAD_AXIS_RIGHTY)*dt*1.7f;
    if (mouse & SDL_BUTTON_RMASK) { yaw += mx*.003f; pitch += my*.003f; }
    pitch = std::clamp(pitch,-1.55f,1.55f);
    roll += (key(SDL_SCANCODE_C)-key(SDL_SCANCODE_Z)+button(p,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)-button(p,SDL_GAMEPAD_BUTTON_LEFT_SHOULDER))*dt;
    fov = std::clamp(fov-wheel*3.f + (button(p,SDL_GAMEPAD_BUTTON_DPAD_DOWN)-button(p,SDL_GAMEPAD_BUTTON_DPAD_UP))*dt*40.f,15.f,120.f);
    applyCamera();
    FrVector3 movement{{key(SDL_SCANCODE_D)-key(SDL_SCANCODE_A)+axis(p,SDL_GAMEPAD_AXIS_LEFTX),
        key(SDL_SCANCODE_E)-key(SDL_SCANCODE_Q)+axis(p,SDL_GAMEPAD_AXIS_LEFT_TRIGGER)-axis(p,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER),
        key(SDL_SCANCODE_W)-key(SDL_SCANCODE_S)-axis(p,SDL_GAMEPAD_AXIS_LEFTY)}};
    FrVector3 world; RotVector(&CAM_MainCamera->WMatrix,&movement,&world);
    const float speed = (keys[SDL_SCANCODE_LSHIFT] ? 2400.f : 800.f)*dt;
    for (int i=0;i<3;++i) CAM_MainCamera->WPos.v[i] += world.v[i]*speed;
    const bool click = (mouse & SDL_BUTTON_LMASK) || button(p,SDL_GAMEPAD_BUTTON_SOUTH);
    if (click && !clickHeld) { capture=true; notice.clear(); }
    clickHeld=click;

}

}
long FrPhotoActive() { return active; }
long FrPhotoAvailable() { return CAM_MainCamera && !FrBackdropRacing && !FrSplitInput.racing && !fr_online::active(); }
void FrPhotoEnter() {
    if (active || !FrPhotoAvailable()) return;
    savedCamera = *CAM_MainCamera; savedPause = GameSettings.Paws;
    frozenTime = TimerCurrent;
    const auto& m = savedCamera.WMatrix;
    pitch = std::asin(std::clamp(m.m[LY], -1.f, 1.f));
    yaw = std::atan2(m.m[LX],m.m[LZ]); roll = std::atan2(m.m[RY],m.m[UY]);
    fov = std::clamp(2.f * std::atan(240.f/(BaseGeomPers+savedCamera.Lens))*57.2957795f,15.f,120.f);
    active = true; capture = false; notice.clear(); hudHidden = false; hudHeld = true;
    clickHeld = true;
    GameSettings.Paws = TRUE;
    g_SoundEngine.PauseAll(); g_MusicManager.Pause();
    g_Controllers[0].dwMenuInput = MENU_INPUT_CODE_NONE;
    SDL_GetRelativeMouseState(nullptr,nullptr);
}
void FrPhotoExit() {
    if (!active) return;
    *CAM_MainCamera = savedCamera;
    GameSettings.Paws = savedPause;
    active = false; capture = false;
    if (!savedPause && !FrReplayPlaying()) {
        g_SoundEngine.ResumeAll();
        if (RegistrySettings.MusicOn) g_MusicManager.Play();
    } else if (FrReplayPlaying() && RegistrySettings.MusicOn) g_MusicManager.Play();
    g_Controllers[0].dwMenuInput = MENU_INPUT_CODE_NONE;
    SetViewport(0,0,640,480,BaseGeomPers+CAM_MainCamera->Lens);
    SetCameraVisiMask(&CAM_MainCamera->WPos);
    SetCameraView(&CAM_MainCamera->WMatrix,&CAM_MainCamera->WPos,CAM_MainCamera->Shake);
}
long FrPhotoUpdate() {
    auto* p = pad();
    const auto* keys = SDL_GetKeyboardState(nullptr);
    const bool focused = SDL_GetKeyboardFocus() && !FrInputSuppressed();
    if (!active) return FALSE;
    if (focused && (keys[SDL_SCANCODE_ESCAPE] || button(p,SDL_GAMEPAD_BUTTON_EAST))) {
        FrPhotoExit(); return TRUE;
    }
    const float dt = std::clamp(float(TimeStep),0.f,.05f);
    float mx=0,my=0; const auto mouse=SDL_GetRelativeMouseState(&mx,&my);
    if (focused) photoControls(p,keys,mouse,mx,my,FrDesktopMouseWheel(),dt);
    else clickHeld=true;
    GameSettings.Paws=TRUE; TimerCurrent=frozenTime; TimeStep=0;
    g_Controllers[0].dwMenuInput=MENU_INPUT_CODE_NONE;
    Reset3dPolyList(); ResetSemiList();
    applyCamera();
    return TRUE;
}
void FrPhotoDraw() {
    if (!active || capture || hudHidden) return;
    if (!notice.empty() && std::chrono::steady_clock::now() >= noticeExpires) notice.clear();
    const float sx=g_pFont->m_fXScaleFactor, sy=g_pFont->m_fYScaleFactor;
    g_pFont->SetScaleFactors(.65f,.65f);
    const float top = FrDrawPhotoHints();
    wchar_t fovValue[32], rollValue[32];
    swprintf(fovValue,L"%.0f",fov);
    swprintf(rollValue,L"%.0f",roll*57.2957795f);
    const wchar_t* parts[] = {L"FOV: ", fovValue, L"   Roll: ", rollValue};
    float width = 0;
    for (const auto* part : parts) width += g_pFont->GetTextWidth(part);
    float x = 320 - width * .5f;
    for (int i = 0; i < 4; ++i) {
        g_pFont->DrawText(x,top-24,i % 2 ? 0xffffffff : MENU_COLOR_OPAQUE | FrHudRgb(),parts[i]);
        x += g_pFont->GetTextWidth(parts[i]);
    }
    if(!notice.empty()) g_pFont->DrawText(320,top-48,MENU_TEXT_RGB_NORMAL,const_cast<wchar_t*>(notice.c_str()),MENU_FONT_CENTER_X);
    g_pFont->SetScaleFactors(sx,sy);
}
void FrPhotoSave(fr::VulkanRenderer& renderer) {
    if(!active || !capture) return;
    capture=false;
    try {
        std::filesystem::create_directories("screenshots");
        const auto stamp=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        auto path=std::filesystem::path("screenshots")/("photo-"+std::to_string(stamp)+".png");
        for(unsigned i=1;std::filesystem::exists(path);++i) path=std::filesystem::path("screenshots")/("photo-"+std::to_string(stamp)+"-"+std::to_string(i)+".png");
        auto pixels=renderer.readback();
        // The render target's alpha is used by blending, not image transparency.
        for(size_t i=3;i<pixels.size();i+=4) pixels[i]=255;
        auto* surface=SDL_CreateSurfaceFrom(renderer.width(),renderer.height(),SDL_PIXELFORMAT_RGBA32,pixels.data(),renderer.width()*4);
        if(!surface) throw std::runtime_error(SDL_GetError());
        const bool saved=SDL_SavePNG(surface,path.string().c_str()); SDL_DestroySurface(surface);
        if(!saved) throw std::runtime_error(SDL_GetError());
        notice=L"Photo saved to screenshots";
        noticeExpires = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    } catch(const std::exception& e) { notice=L"Could not save photo"; noticeExpires = std::chrono::steady_clock::time_point::max(); fprintf(stderr,"Photo save failed: %s\n",e.what()); }
}
void FrPhotoTestAction(const char* action) {
    if(!strcmp(action,"PHOTO_INPUT_CHECK")) {
        if(!active) throw std::runtime_error("Photo mode inactive");
        const auto before=*CAM_MainCamera;
        const float oldYaw=yaw, oldPitch=pitch, oldRoll=roll, oldFov=fov;
        std::array<bool,SDL_SCANCODE_COUNT> keys{};
        keys[SDL_SCANCODE_W]=true; keys[SDL_SCANCODE_Q]=true; keys[SDL_SCANCODE_C]=true;
        clickHeld=false;
        photoControls(nullptr,keys.data(),SDL_BUTTON_RMASK|SDL_BUTTON_LMASK,20,10,2,.025f);
        if(!capture || fov!=oldFov-6 || yaw==oldYaw || roll==oldRoll || !memcmp(&before.WPos,&CAM_MainCamera->WPos,sizeof(before.WPos)))
            throw std::runtime_error("Photo keyboard/mouse controls failed");
        capture=false; keys.fill(false);
        keys[SDL_SCANCODE_H]=true;
        photoControls(nullptr,keys.data(),0,0,0,0,0);
        if (!hudHidden) throw std::runtime_error("Photo hide HUD failed");
        photoControls(nullptr,keys.data(),0,0,0,0,0);
        if (!hudHidden) throw std::runtime_error("Photo held HUD key toggled repeatedly");
        keys[SDL_SCANCODE_H]=false; photoControls(nullptr,keys.data(),0,0,0,0,0);
        keys[SDL_SCANCODE_H]=true; photoControls(nullptr,keys.data(),0,0,0,0,0);
        if (hudHidden) throw std::runtime_error("Photo restore HUD failed");
        keys.fill(false);
        const bool background=SDL_GetHintBoolean(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,false);
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
        SDL_VirtualJoystickDesc desc{}; SDL_INIT_INTERFACE(&desc);
        desc.type=SDL_JOYSTICK_TYPE_GAMEPAD; desc.name="Free-Volt photo input test";
        desc.naxes=SDL_GAMEPAD_AXIS_COUNT; desc.nbuttons=SDL_GAMEPAD_BUTTON_COUNT;
        desc.axis_mask=(1u<<SDL_GAMEPAD_AXIS_COUNT)-1; desc.button_mask=(1u<<SDL_GAMEPAD_BUTTON_COUNT)-1;
        const auto id=SDL_AttachVirtualJoystick(&desc); auto* p=SDL_OpenGamepad(id);
        if(!p) throw std::runtime_error(SDL_GetError());
        auto* joystick=SDL_GetGamepadJoystick(p);
        SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_LEFTY,-24000);
        SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_RIGHTX,24000);
        SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,24000);
        SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,true);
        SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_DPAD_UP,true);
        SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_SOUTH,true);
        SDL_UpdateGamepads();
        const auto pos=CAM_MainCamera->WPos; const float padFov=fov,padYaw=yaw,padRoll=roll;
        clickHeld=false;
        photoControls(p,keys.data(),0,0,0,0,.025f);
        const bool valid=capture && fov<padFov && yaw>padYaw && roll<padRoll && memcmp(&pos,&CAM_MainCamera->WPos,sizeof(pos));
        capture=false;
        photoControls(p,keys.data(),0,0,0,0,.025f);
        const bool heldCaptured=capture;
        SDL_CloseGamepad(p); SDL_DetachVirtualJoystick(id);
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,background?"1":"0");
        *CAM_MainCamera=before; yaw=oldYaw; pitch=oldPitch; roll=oldRoll; fov=oldFov; capture=false; clickHeld=true; applyCamera();
        if(!valid || heldCaptured) throw std::runtime_error("Photo gamepad controls or capture edge failed");
        puts("PASS photo keyboard, mouse wheel, virtual gamepad axes/buttons and single capture per press");
    }
    if(!strcmp(action,"PHOTO_ENTER")) FrPhotoEnter();
    if(!strcmp(action,"PHOTO_BASELINE")) { testCarPosition=PLR_LocalPlayer->car.Body->Centre.Pos; testRaceTime=TotalRaceTime; }
    if(!strcmp(action,"PHOTO_MOVE")) {
        if(!active) throw std::runtime_error("Photo mode inactive");
        CAM_MainCamera->WPos.v[Y]-=100; yaw+=.3f; roll+=.2f; fov=45; applyCamera();
    }
    if(!strcmp(action,"PHOTO_CHECK_SAVED") && notice!=L"Photo saved to screenshots") throw std::runtime_error("Photo save failed");
    if(!strcmp(action,"PHOTO_RESTORED") && (active || memcmp(&savedCamera,CAM_MainCamera,sizeof(savedCamera)))) throw std::runtime_error("Photo camera not restored");
    if(!strcmp(action,"PHOTO_SAVE")) { if(!active) throw std::runtime_error("Photo mode inactive"); capture=true; }
    if(!strcmp(action,"PHOTO_EXIT")) FrPhotoExit();
    if(!strcmp(action,"PHOTO_CHECK")) {
        if(!active || !GameSettings.Paws || TimerCurrent!=frozenTime) throw std::runtime_error("Photo mode did not freeze world");
        if(memcmp(&testCarPosition,&PLR_LocalPlayer->car.Body->Centre.Pos,sizeof(testCarPosition)) || TotalRaceTime!=testRaceTime) throw std::runtime_error("Photo simulation advanced");
        puts("PASS photo mode: frozen time and paused simulation");
    }
}
