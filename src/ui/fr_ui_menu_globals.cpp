#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h"
#include "system/fr_system_settings.h"
#include "vehicle/fr_vehicle_controls.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_text.h"
#include "ui/fr_ui_menu_text.h"
#include "race/fr_race_start_grid.h"
#include "system/fr_system_graphics_device.h"
#include "system/fr_system_timing.h"
REGISTRY_SETTINGS RegistrySettings{};
START_DATA StartData{};
BOOL g_bTitleScreenRunGame = FALSE, g_bTitleScreenRunDemo = FALSE;
DWORD TimerCurrent = 0, TimerFreq = 1000;
int InitialMenuMessageCount = 0, InitialMenuMessageWidth = 0;
WCHAR* InitialMenuMessageLines[10]{};
FLOAT InitialMenuMessageTimer = 0, InitialMenuMessageMaxTime = 0;
long InitialMenuMessage = MENU_MESSAGE_NONE;
float DemoTimeout = 120;
long JoystickNum = 0, GammaFlag = 0, SpeedUnits = 0, Wireframe = 0;
DX_STATE DxState{};
VERSION Version = VERSION_RELEASE;
KEY KeyTable[KEY_NUM]{};
long GameModeTextIndex[] = {
    TEXT_NONE,      TEXT_TIMETRIAL,    TEXT_SINGLERACE, TEXT_CLOCKWORKRACE, TEXT_MULTIPLAYER, TEXT_REPLAY,
    TEXT_BATTLETAG, TEXT_CHAMPIONSHIP, TEXT_PRACTICE,   TEXT_TRAINING,      TEXT_NONE,        TEXT_NONE,
    TEXT_DEMO,      TEXT_NONE,         TEXT_NONE,       TEXT_NONE,
    TEXT_NONE, TEXT_NONE,
};
void CRD_SetDefaultControls() {
    KEY key;
    if (RegistrySettings.Joystick == -1) {
        RegistrySettings.KeyLeft = DIK_LEFT;
        RegistrySettings.KeyRight = DIK_RIGHT;
        RegistrySettings.KeyFwd = DIK_UP;
        RegistrySettings.KeyBack = DIK_DOWN;
        RegistrySettings.KeyFire = DIK_LCONTROL;
        RegistrySettings.KeyReset = DIK_END;
        RegistrySettings.KeyReposition = DIK_HOME;
        RegistrySettings.KeyPause = DIK_ESCAPE;
    } else {
        key.Index = 0;
        key.Type = KEY_TYPE_AXISNEG;
        RegistrySettings.KeyLeft = *((DWORD*)&key);

        key.Index = 0;
        key.Type = KEY_TYPE_AXISPOS;
        RegistrySettings.KeyRight = *((DWORD*)&key);

        key.Index = 1;
        key.Type = KEY_TYPE_AXISNEG;
        RegistrySettings.KeyFwd = *((DWORD*)&key);

        key.Index = 1;
        key.Type = KEY_TYPE_AXISPOS;
        RegistrySettings.KeyBack = *((DWORD*)&key);

        key.Index = 0;
        key.Type = KEY_TYPE_BUTTON;
        RegistrySettings.KeyFire = *((DWORD*)&key);

        key.Index = 1;
        key.Type = KEY_TYPE_BUTTON;
        RegistrySettings.KeyReset = *((DWORD*)&key);

        key.Index = 2;
        key.Type = KEY_TYPE_BUTTON;
        RegistrySettings.KeyReposition = *((DWORD*)&key);

        key.Index = 3;
        key.Type = KEY_TYPE_BUTTON;
        RegistrySettings.KeyPause = *((DWORD*)&key);
    }

    RegistrySettings.KeyHonka = DIK_LSHIFT;
    RegistrySettings.KeyHandbrake = DIK_SPACE;
    RegistrySettings.KeySelWeapon = DIK_RSHIFT;
    RegistrySettings.KeySelCamera = 0xffffffff;
    RegistrySettings.KeyFullBrake = 0xffffffff;

    KeyTable[KEY_LEFT] = *(KEY*)&RegistrySettings.KeyLeft;
    KeyTable[KEY_RIGHT] = *(KEY*)&RegistrySettings.KeyRight;
    KeyTable[KEY_FWD] = *(KEY*)&RegistrySettings.KeyFwd;
    KeyTable[KEY_BACK] = *(KEY*)&RegistrySettings.KeyBack;
    KeyTable[KEY_FIRE] = *(KEY*)&RegistrySettings.KeyFire;
    KeyTable[KEY_RESET] = *(KEY*)&RegistrySettings.KeyReset;
    KeyTable[KEY_REPOSITION] = *(KEY*)&RegistrySettings.KeyReposition;
    KeyTable[KEY_HONKA] = *(KEY*)&RegistrySettings.KeyHonka;
    //  KeyTable[KEY_HANDBRAKE] = *(KEY*)&RegistrySettings.KeyHandbrake;
    KeyTable[KEY_REARVIEW] = *(KEY*)&RegistrySettings.KeyHandbrake;
    KeyTable[KEY_SELWEAPON] = *(KEY*)&RegistrySettings.KeySelWeapon;
    KeyTable[KEY_SELCAMERAMODE] = *(KEY*)&RegistrySettings.KeySelCamera;
    KeyTable[KEY_FULLBRAKE] = *(KEY*)&RegistrySettings.KeyFullBrake;
    KeyTable[KEY_PAUSE] = *(KEY*)&RegistrySettings.KeyPause;
}
START_DATA StartDataStorage{};
long CarTextureSet = 0;
