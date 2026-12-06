//-----------------------------------------------------------------------------
// File: fr_system_settings.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_SYSTEM_SETTINGS_H
#define FR_SYSTEM_SETTINGS_H

#include "system/fr_system_globals.h"
#include "level/fr_level_loader.h"

// macros
#define REGISTRY_ROOT HKEY_LOCAL_MACHINE

#define GET_REGISTRY_VALUE(_key, _reg, _buf, _size)                                                          \
    {                                                                                                        \
        DWORD _s = (_size);                                                                                  \
        RegQueryValueEx((_key), (_reg), 0, NULL, (unsigned char*)(_buf), &_s);                               \
    }

#define SET_REGISTRY_VALUE(_key, _reg, _type, _buf, _size)                                                   \
    {                                                                                                        \
        RegSetValueEx((_key), (_reg), 0, (_type), (unsigned char*)(_buf), (_size));                          \
    }

typedef struct {
    DWORD EnvFlag, MirrorFlag, AutoBrake, ShadowFlag;
    DWORD LightFlag, InstanceFlag, SkidFlag, PickupFlag, CarType;
    DWORD NCars, NLaps, SfxVol, MusicVol;
    DWORD ScreenWidth, ScreenHeight, ScreenBpp;
    DWORD Brightness, Contrast, DrawDist, Texture24;
    DWORD Vsync, ShowFPS, SfxChannels, MusicOn;
    DWORD KeyLeft, KeyRight, KeyFwd, KeyBack;
    DWORD KeyFire, KeyReset, KeyReposition, KeyHonka, KeyHandbrake;
    DWORD KeySelWeapon, KeySelCamera, KeyFullBrake, KeyPause;
    long Joystick, SteeringDeadzone, SteeringRange;
    long ParticleLevel;
    long PlayMode;

    char PlayerName[MAX_PLAYER_NAME];
    char LevelDir[MAX_PATH];
    char HostComputer[MAX_HOST_COMPUTER];

    BOOL PositionSave;   // - dave mccoy wants to start where he left off for tuning the art
    BOOL bUseGPU;        // - allow toggling b/w new pipeline and old pipeline
    BOOL bGraphicsDebug; //  - do not allow PositionSave or bUseGPU toggles unless set
    DWORD VoiceMaskPreset;
} REGISTRY_SETTINGS;

// prototypes

extern void GetRegistrySettings(void);
extern void SetRegistrySettings(void);

// globals

extern REGISTRY_SETTINGS RegistrySettings;

#endif // FR_SYSTEM_SETTINGS_H
