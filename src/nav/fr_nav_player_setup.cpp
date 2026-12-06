//-----------------------------------------------------------------------------
// File: fr_nav_player_setup.cpp
//
// Desc: Initialisation (and destruction) functions for object AIs.
//       This is a companion file to obj_init.cpp that intialises the object
//       structure and calls the appropriate AI init function.
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h"
#include "math/fr_math_geometry.h"
#include "race/fr_race_players.h"
#include "nav/fr_nav_zones.h"
#include "nav/fr_nav_progress_nodes.h"

extern bool GHO_ShowGhost;

#include "sound/fr_sound_effect_engine.h"

//
// Static variables
//

//
// Global variables
//

//
// Global function prototypes
//

bool AI_InitPlayerAI(FrPlayer* player);

//--------------------------------------------------------------------------------------------------------------------------

//
// AI_InitPlayerAI
//
// Initialises the player's "AI" (sound handling, etc). Requires a player structure be passed to the function,
// rather than an object structure. This should be called from PLR_CreatePlayer.
//

bool AI_InitPlayerAI(FrPlayer* player) {
#ifdef OLD_AUDIO
    // TODO (JHarding): Need to support different engine sounds.  Keep this code around for a while
    // until that's done.
    long sfx;

    // create engine sfx

    if (GameSettings.Level != LEVEL_FRONTEND && (player->type != PLAYER_GHOST || GHO_ShowGhost)) {
        if (CarInfo[player->car.CarType].Class == CAR_CLASS_ELEC)
            sfx = SFX_ENGINE;
        else
            sfx = SFX_ENGINE_PETROL;

        if (player->car.CarType >= CARID_KEY1 && player->car.CarType <= CARID_KEY4)
            sfx = SFX_ENGINE_CLOCKWORK;
        else if (player->car.CarType == CARID_UFO)
            sfx = SFX_ENGINE_UFO;

        player->car.SfxEngine =
            CreateSfx3D(sfx, 0, 0, TRUE, &player->car.Body->Centre.Pos, player->type == PLAYER_LOCAL ? 4 : 1);
    }

    // null scrape sfx

    player->car.SfxScrape = NULL;

    // null screech sfx

    player->car.SfxScreech = NULL;
#else // !OLD_AUDIO
    // Create the submix for car-based sounds (engine, scrape, etc). and start up the
    // engine sound
    g_SoundEngine.CreateSoundSource(player->ownedObject, &(player->car.pSourceMix));

    if (GameSettings.Level != LEVEL_FRONTEND && (player->type != PLAYER_GHOST || GHO_ShowGhost)) {
        DWORD dwEffect;

        if (player->car.CarType >= CARID_KEY1 && player->car.CarType <= CARID_KEY4)
            dwEffect = EFFECT_Clockwork;
        else if (player->car.CarType == CARID_UFO)
            dwEffect = EFFECT_UFO;
        else if (CarInfo[player->car.CarType].Class == CAR_CLASS_ELEC)
            dwEffect = EFFECT_Motor;
        else
            dwEffect = EFFECT_Petrol;

        g_SoundEngine.PlaySubmixedSound(dwEffect, TRUE, player->car.pSourceMix, &(player->car.pEngineSound));
        // Mute the engine so we don't hear it until we're ready.
        if (player->car.pEngineSound) player->car.pEngineSound->SetVolume(DSBVOLUME_MIN);
    }

#endif // !OLD_AUDIO

    //  player->CarAI.ResetCnt = 0;
    player->driverState.StuckCnt = 0;

    player->driverState.ZoneID = 0;
    player->driverState.LastValidZone = 0;
    CAI_IsCarInZone(player);

    player->driverState.FinishDistNode = PosStartNode;
    player->driverState.FinishDist = Real(0.0f);
    player->driverState.FinishDistPanel = Real(0.0f);
    player->driverState.BackTracking = TRUE;
    player->driverState.PreLap = TRUE;
    UpdateCarAiZone(player);
    UpdateCarFinishDist(player, NULL);

    player->AccelerateTimeStamp = 0;

    // Returns true on success

    return (TRUE);
}

//--------------------------------------------------------------------------------------------------------------------------
