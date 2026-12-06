#include "sound/fr_sound_sound_ids.h"
//-----------------------------------------------------------------------------
// File: fr_sound_effect_engine.h
//
// Desc: Definition of Sound Effect Engine interface.  The sound effect engine
//       is the interface through which the game code triggers, updates, and
//       manipulates various sound effects.
//
// Hist: 1.06.02 - Created
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_SOUND_EFFECT_ENGINE_H
#define FR_SOUND_EFFECT_ENGINE_H

#include "platform/fr_platform_sdk_compat.h"
#include <dsound.h>

// These header files are generated when building the Sound Effect Description
// (*.sdf) files.
#include "sound/fr_sound_common.h"
#include "sound/fr_sound_garden1.h"
#include "sound/fr_sound_market1.h"
#include "sound/fr_sound_muse1.h"
#include "sound/fr_sound_nhood1.h"
#include "sound/fr_sound_ship1.h"
#include "sound/fr_sound_toylite.h"
#include "sound/fr_sound_wild_west1.h"

#include "sound/fr_sound_bank.h"
// TODO (JHarding): These header files were necessary in order to include
// object.h, which is not good.
#include "system/fr_system_engine.h"
#include "vehicle/fr_vehicle_car.h"
#include "vehicle/fr_vehicle_controls.h"
#include "object/fr_object_registry.h"

static const DWORD MAX_ASSETS = 4;
static const DWORD MAX_VARIATIONS = 4;
static const DWORD MAX_EFFECTS = 60;
static const DWORD MAX_EFFECT_INSTANCES = 202;

static const DWORD VERSION_NUMBER = 0;

// Sound effect volume range of 60dB
static const DWORD SOUNDEFFECT_VOLUME_RANGE = 6000;

class CSoundEffectEngine;
extern DWORD g_dwLevelSoundsOffset;

// TODO (JHarding):
// Right now, this setup is pretty wasteful of space.  Need to optimize the
// Effect-Variation-Asset memory layout once we have a better idea of how
// we're using them.
class CSoundEffectAsset {
  public:
    DWORD m_dwSoundBankEntry; // Asset entry in sound bank
    LONG m_lVolume;           // Relative volume of asset
};

class CSoundEffectVariation {
  public:
    DWORD m_dwNumAssets;
    SHORT m_aAssets[MAX_ASSETS];
};

class CSoundEffectDefinition {
  public:
    FLOAT m_fRolloffFactor;
    DWORD m_dwNumVariations;
    CSoundEffectVariation m_aVariations[MAX_VARIATIONS];
};

struct SOUNDBUFFER {
    LPDIRECTSOUNDBUFFER pDSBuffer;
    BOOL bPaused;
    BOOL bLooping;
};

class CSoundEffectInstance {
  public:
    friend CSoundEffectEngine;

    BOOL IsActive() {
        return m_bInUse;
    }
    HRESULT SetVolume(LONG lVolume);
    HRESULT SetPitch(LONG lPitch); // Implemented by the desktop audio backend.
    HRESULT SetFrequency(LONG hz);
    void SetEngineRevs(long revs);
    void SetSampleParameters(long hz, long volume, long fadeStep = 127);
    BOOL SetSkidParameters(float speed, BOOL sliding, float seconds);

    SOUNDBUFFER m_apBuffers[MAX_ASSETS];

    DWORD m_dwEffect;

  private:
    DWORD m_dwVariation;
    LONG m_lVolume;
    OBJECT* m_pObject;

    LONG m_bInUse : 1;
    LONG m_bReserved : 1;
    LONG m_bSource : 1;
};

class CSoundEffectEngine {
  public:
    friend CSoundEffectInstance;

    CSoundEffectEngine();
    ~CSoundEffectEngine();

    HRESULT Initialize();
    HRESULT LoadSounds(CHAR* strSoundFile, DWORD* pdwIndex = NULL);
    HRESULT Unload();

    HRESULT Play3DSound(DWORD dwIndex, BOOL bLooping, OBJECT* obj, CSoundEffectInstance** ppInstance = NULL,
                        LONG frequency = 22050, LONG volume = 127);
    HRESULT Play3DSound(DWORD dwIndex, BOOL bLooping, FLOAT fX, FLOAT fY, FLOAT fZ,
                        CSoundEffectInstance** ppInstance = NULL, LONG frequency = 22050, LONG volume = 127);
    HRESULT Play2DSound(DWORD dwIndex, BOOL bLooping, CSoundEffectInstance** ppInstance = NULL,
                        LONG frequency = 22050, LONG volume = 127);
    HRESULT PlaySubmixedSound(DWORD dwIndex, BOOL bLooping, CSoundEffectInstance* pMixin,
                              CSoundEffectInstance** ppInstance = NULL, LONG frequency = 22050,
                              LONG volume = 127);
    HRESULT UpdateAll();

    HRESULT ReturnInstance(CSoundEffectInstance* pInstance);
    HRESULT CreateSoundSource(OBJECT* obj, CSoundEffectInstance** ppInstance);

    HRESULT StopAll();
    HRESULT StopOneShots();
    HRESULT PauseAll();
    HRESULT ResumeAll();

    HRESULT SetVolume(LONG lPercent);

  private:
    CSoundEffectInstance* GetFreeInstance();

    CSoundEffectInstance m_aInstances[MAX_EFFECT_INSTANCES];
    DWORD m_dwLastReturnedInstance;

    DWORD m_dwNumEffects;
    CSoundEffectDefinition m_aEffectDefinitions[MAX_EFFECTS];
    DWORD m_dwNumAssets;
    CSoundEffectAsset* m_pAssets;
    LONG m_lDSVolume;
};

extern CSoundEffectEngine g_SoundEngine;

#endif // FR_SOUND_EFFECT_ENGINE_H
