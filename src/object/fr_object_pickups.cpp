//-----------------------------------------------------------------------------
// File: fr_object_pickups.cpp
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "object/fr_object_pickups.h"
#include "race/fr_race_players.h"
#include "math/fr_math_geometry.h"
#include "race/fr_race_start_grid.h"
#include "system/fr_system_globals.h"
#include "system/fr_system_timing.h"
#include "object/fr_object_factory.h"
#include "nav/fr_nav_dispatch.h"
#include "object/fr_object_weapons.h"
#include "race/fr_race_cheats.h"
#include "ui/fr_ui_title_screen.h"

#include "system/fr_system_file_io.h"
#include "render/fr_render_lighting.h"
#include "race/fr_race_boat.h"

#define MAX_PICKUP_PLAYERS 100

PICKUP PickupArray[MAX_PICKUPS];
long NPickups;
REAL GlobalPickupFlash;

static FrMatrix3 PickupMatrix = {1, 0, 0, 0, 1, 0, 0, 0, 1};

static void PickupHandler(PICKUP* pickup);
static void CalcPickupMatrix();

extern long FramesEver;

// Pickup weighting tables
#define PICKUP_WEIGHT_TABLE_NUM 4
short PickupWeight[][PICKUP_NTYPES] = {
    // The whirlpool is injected by the boat racing redistribution only, so it
    // never appears in car races.
    {5, 18, 5, 10, 5, 18, 18, 4, 8, 9, 0, 0},       // 1st
    {10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 0, 0}, // mid
    {20, 3, 15, 2, 15, 2, 2, 21, 13, 2, 5, 0},      // last
    {10, 10, 5, 10, 10, 5, 15, 15, 10, 10, 0, 0},   // CPU cars
};

short PickupWeightPos[MAX_PICKUP_PLAYERS + 1][PICKUP_NTYPES];

/*
    PICKUP_TYPE_SHOCKWAVE = 0,
    PICKUP_TYPE_FIREWORK,
    PICKUP_TYPE_FIREWORKPACK,
    PICKUP_TYPE_PUTTYBOMB,
    PICKUP_TYPE_WATERBOMB,
    PICKUP_TYPE_ELECTROPULSE,
    PICKUP_TYPE_OILSLICK,
    PICKUP_TYPE_CHROMEBALL,
    PICKUP_TYPE_TURBO,
    PICKUP_TYPE_CLONE,
    PICKUP_TYPE_GLOBAL,
*/

////////////////////////////////////////////////////////////////
//
// Initialise the pickup array
//
////////////////////////////////////////////////////////////////

void InitPickupArray() {
    int iPickup;
    PICKUP* pickup;

    NPickups = 0;

    for (iPickup = 0; iPickup < MAX_PICKUPS; iPickup++) {

        pickup = &PickupArray[iPickup];

        pickup->ID = iPickup;
        pickup->RenderFlags.envmap = TRUE;
        pickup->RenderFlags.envonly = FALSE;
        pickup->RenderFlags.litsimple = FALSE;
        pickup->RenderFlags.reflect = TRUE;
        pickup->RenderFlags.fog = TRUE;
        pickup->RenderFlags.meshfx = TRUE;
        pickup->RenderFlags.shadow = FALSE;

        pickup->RenderFlags.light = FALSE;
        pickup->RenderFlags.glare = TRUE;

        pickup->EnvOffsetX = 0.0f;
        pickup->EnvOffsetY = 0.0f;
        pickup->EnvScale = 1.0f;

        InitOnePickup(pickup);
    }
}

void InitOnePickup(PICKUP* pickup) {
    pickup->Clone = FALSE;
    pickup->Mode = PICKUP_STATE_FREE;
    pickup->EnvRGB = 0xffff80;
    SetVecZero(&pickup->GenPos);
    SetVecZero(&pickup->Pos);
    pickup->Timer = ZERO;
    SetVecZero(&pickup->Vel);
    pickup->Light = NULL;
}

////////////////////////////////////////////////////////////////
// Init pickup weight tables
////////////////////////////////////////////////////////////////
void InitPickupWeightTables(void) {
    // The PC startup calls this once. Reinitializing a race must not normalize
    // the already cumulative values for a second time.
    static long initialized = FALSE;
    if (initialized)
        return;
    initialized = TRUE;
    int i, c;
    int total;
    int weight, cur;

    for (i = 0; i < PICKUP_WEIGHT_TABLE_NUM; i++) {
        // Sum total weights
        total = 0;
        for (c = 0; c < PICKUP_NTYPES; c++)
            total += PickupWeight[i][c];

        // Create weights
        cur = 0;
        for (c = 0; c < PICKUP_NTYPES; c++) {
            weight = (PickupWeight[i][c] << 15) / total;
            PickupWeight[i][c] = cur + weight;
            cur += weight;
        }
    }
}

////////////////////////////////////////////////////////////////
// Init pickup weight tables
////////////////////////////////////////////////////////////////
// The original PC weighted selection, shared with the exhaustive distribution test.
long SelectPickupForRoll(long position, long computer, long roll) {
    long pos = computer ? MAX_PICKUP_PLAYERS : position;
    if (!computer) {
        if (pos < 0)
            pos = 0;
        if (pos >= StartData.PlayerNum)
            pos = StartData.PlayerNum > 0 ? StartData.PlayerNum - 1 : 0;
    }
    long previous = 0, c;
    if (FrBoatRacingActive()) {
        // Chrome balls make no sense on water and the global pulse is left
        // out: re-spread the roll over the remaining weapons, keeping their
        // relative weights, and inject the boat-only whirlpool.
        long weight[PICKUP_NTYPES], total = 0;
        for (c = 0; c < PICKUP_NTYPES; ++c) {
            const long cumulative = PickupWeightPos[pos][c];
            weight[c] = cumulative > previous ? cumulative - previous : 0;
            if (cumulative > previous)
                previous = cumulative;
            if (c == PICKUP_TYPE_CHROMEBALL || c == PICKUP_TYPE_GLOBAL)
                weight[c] = 0;
            total += weight[c];
        }
        weight[PICKUP_TYPE_WHIRLPOOL] = 9;
        total += weight[PICKUP_TYPE_WHIRLPOOL];
        if (total > 0) {
            const long scaled = long(((__int64)roll * total) >> 15);
            long cumulative = 0;
            for (c = 0; c < PICKUP_NTYPES; ++c) {
                cumulative += weight[c];
                if (weight[c] && scaled < cumulative)
                    return c;
            }
            for (c = PICKUP_NTYPES - 1; c >= 0; --c)
                if (weight[c])
                    return c;
        }
        previous = 0;
    }
    for (c = 0; c < PICKUP_NTYPES - 1; ++c) {
        if (previous != PickupWeightPos[pos][c] && roll < PickupWeightPos[pos][c])
            break;
        previous = PickupWeightPos[pos][c];
    }
    return c;
}
void InitPickupRaceWeightTables(void) {
    InitPickupWeightTables();
    int i, c;
    int weight[2];

    // not if 1 player game

    if (StartData.PlayerNum <= 1) {
        for (int c = 0; c < PICKUP_NTYPES; ++c) {
            PickupWeightPos[0][c] = PickupWeight[0][c];
            PickupWeightPos[MAX_PICKUP_PLAYERS][c] = PickupWeight[PICKUP_WEIGHT_TABLE_NUM - 1][c];
        }
        PickupWeightPos[0][PICKUP_NTYPES - 2] = PickupWeightPos[0][PICKUP_NTYPES - 1] = 32767;
        PickupWeightPos[MAX_PICKUP_PLAYERS][PICKUP_NTYPES - 2] =
            PickupWeightPos[MAX_PICKUP_PLAYERS][PICKUP_NTYPES - 1] = 32767;
        return;
    }

    // Create pickup weights based on position.  1st to MidTable
    for (i = 0; i < StartData.PlayerNum / 2; i++) {
        weight[1] = (i * 32768) / (StartData.PlayerNum - 1);
        weight[0] = 32768 - weight[1];
        for (c = 0; c < PICKUP_NTYPES; c++)
            PickupWeightPos[i][c] =
                ((PickupWeight[0][c] * weight[0]) + (PickupWeight[1][c] * weight[1])) >> 15;

        // Make sure values add up to 32768
        if (PickupWeightPos[i][PICKUP_NTYPES - 1] != 32767) {
            if (PickupWeightPos[i][PICKUP_NTYPES - 1] == PickupWeightPos[i][PICKUP_NTYPES - 2])
                PickupWeightPos[i][PICKUP_NTYPES - 2] = 32767;
            PickupWeightPos[i][PICKUP_NTYPES - 1] = 32767;
        }
    }

    // Create pickup weights based on position.  MidTable to Last
    for (i = StartData.PlayerNum / 2; i < StartData.PlayerNum; i++) {
        weight[1] = (i * 32768) / (StartData.PlayerNum - 1);
        weight[0] = 32768 - weight[1];
        for (c = 0; c < PICKUP_NTYPES; c++)
            PickupWeightPos[i][c] =
                ((PickupWeight[1][c] * weight[0]) + (PickupWeight[2][c] * weight[1])) >> 15;

        // Make sure values add up to 32768
        if (PickupWeightPos[i][PICKUP_NTYPES - 1] != 32767) {
            if (PickupWeightPos[i][PICKUP_NTYPES - 1] == PickupWeightPos[i][PICKUP_NTYPES - 2])
                PickupWeightPos[i][PICKUP_NTYPES - 2] = 32767;
            PickupWeightPos[i][PICKUP_NTYPES - 1] = 32767;
        }
    }

    // Create pickup weights for computer cars
    i = MAX_PICKUP_PLAYERS;
    for (c = 0; c < PICKUP_NTYPES; c++)
        PickupWeightPos[i][c] = PickupWeight[PICKUP_WEIGHT_TABLE_NUM - 1][c];

    // Make sure values add up to 32768
    if (PickupWeightPos[i][PICKUP_NTYPES - 1] != 32767) {
        if (PickupWeightPos[i][PICKUP_NTYPES - 1] == PickupWeightPos[i][PICKUP_NTYPES - 2])
            PickupWeightPos[i][PICKUP_NTYPES - 2] = 32767;
        PickupWeightPos[i][PICKUP_NTYPES - 1] = 32767;
    }
}

////////////////////////////////////////////////////////////////
//
// AllocOnePickup:
//
////////////////////////////////////////////////////////////////

PICKUP* AllocOnePickup(long clone) {
    int iPickup;

    // Make sure there are some left
    if (NPickups >= MAX_PICKUPS)
        return NULL;

    // Find the first empty slot
    for (iPickup = clone ? MAX_PICKUPS_NORMAL : 0; iPickup < (clone ? MAX_PICKUPS : MAX_PICKUPS_NORMAL);
         iPickup++) {
        if (PickupArray[iPickup].Mode == PICKUP_STATE_FREE) {
            NPickups++;
            return &PickupArray[iPickup];
        }
    }

    // No spare slots
    return NULL;
}

////////////////////////////////////////////////////////////////
//
// FreeOnePickup
//
////////////////////////////////////////////////////////////////

void FreeOnePickup(PICKUP* pickup) {
    if (pickup->Mode == PICKUP_STATE_FREE)
        return;

    NPickups--;

    if (pickup->Light) {
        FreeLight(pickup->Light);
    }

    InitOnePickup(pickup);
}

////////////////////////////////////////////////////////////////
//
// FreeAllPickups
//
////////////////////////////////////////////////////////////////

void FreeAllPickups() {
    int iPickup;

    for (iPickup = 0; iPickup < MAX_PICKUPS; iPickup++) {
        FreeOnePickup(&PickupArray[iPickup]);
    }
    NPickups = 0;
}

////////////////////////////////////////////////////////////////
//
// InitPickups:  Turn on random selection of pickups
//
////////////////////////////////////////////////////////////////

void InitPickups(void) {
    int i, max;

    if (EditMode)
        max = NPickups;
    else
        max = MAX_PICKUPS_ALLOWED * StartData.PlayerNum + INITIAL_PICKUPS;

    for (i = 0; i < max; i++) {
        AllowOnePickup(i);
    }
}

////////////////////////////////////////////////////////////////
//
// Activate one more pickup
//
////////////////////////////////////////////////////////////////

void AllowOnePickup(long alive) {
    long i, num, iPickup;
    PICKUP* pickup;

    // Don't do this in replay mode
    if (ReplayMode)
        return;

    // get nth 'held' pickup to allow
    if (alive == -1) {
        num = NPickups - (MAX_PICKUPS_ALLOWED * StartData.PlayerNum + INITIAL_PICKUPS) + 1;
        if (num < 1)
            num = 1;
    } else {
        num = NPickups - alive;
        if (num < 1)
            return;
    }

    i = rand() % num;

    // find it
    for (iPickup = 0; iPickup < MAX_PICKUPS; iPickup++) {
        pickup = &PickupArray[iPickup];
        if (pickup->Clone)
            continue;
        if (pickup->Mode != PICKUP_STATE_INACTIVE)
            continue;

        if (!i--) {
            // Set pickup to appear
            pickup->Mode = PICKUP_STATE_GENERATING;
            pickup->Timer = PICKUP_GEN_TIME;
            CopyVec(&pickup->GenPos, &pickup->Pos);

            // Store replay event
            if (RPL_RecordReplay) {
                StoreGeneratePickup(pickup);
            }

            break;
        }
    }
}

////////////////////////////////////////////////////////////////
//
// UpdateAllPickups
//
////////////////////////////////////////////////////////////////

void UpdateAllPickups() {
    int iPickup;

    if (GameSettings.AllowPickups) {
        CalcPickupMatrix();
    }

    for (iPickup = 0; iPickup < MAX_PICKUPS; iPickup++) {
        PickupHandler(&PickupArray[iPickup]);
    }

    if (GlobalPickupFlash) {
        GlobalPickupFlash -= TimeStep;
        if (GlobalPickupFlash < 0)
            GlobalPickupFlash = 0;
    }
}

////////////////////////////////////////////////////////////////
//
// Calculate the pickup's rotation matrix
//
////////////////////////////////////////////////////////////////

void CalcPickupMatrix() {
    RotMatrixY(&PickupMatrix, TIME2MS(TimerCurrent) * 0.0005f);
}

////////////////////////////////////////////////////////////////
//
// pickup generator handler
//
////////////////////////////////////////////////////////////////

void FrUpdatePickupVisual(PICKUP* pickup, unsigned long visualTime) {
    if (pickup->Mode != PICKUP_STATE_ACTIVE && pickup->Mode != PICKUP_STATE_DYING) return;
    RotMatrixY(&pickup->WMatrix, TIME2MS(visualTime) * 0.0005f);
    if (pickup->Mode == PICKUP_STATE_DYING) {
        const float mul = pickup->Timer * 2.0f + 1.0f;
        pickup->WMatrix.m[XX] *= mul;
        pickup->WMatrix.m[YY] *= mul;
        pickup->WMatrix.m[ZZ] *= mul;
        long col; FTOL(-pickup->Timer * 255.0f + 255.0f, col);
        col = col < 0 ? 0 : col > 255 ? 255 : col;
        pickup->EnvRGB = col >> 1 | col << 8 | col << 16;
    } else {
        pickup->EnvRGB = 0xffff80;
        if (pickup->Timer >= 1.6f) return;
        float mul;
        if (pickup->Timer < 0.5f) mul = 0;
        else if (pickup->Timer < 1.0f) mul = (pickup->Timer - 0.5f)*2 + (float)sin((pickup->Timer - 0.5f)*RAD)*0.6667f;
        else if (pickup->Timer < 1.35f) mul = 1 - (float)sin((pickup->Timer - 1)*2.85714f*PI)/6;
        else mul = 1 + (float)sin((pickup->Timer - 1.35f)*4*PI)/12;
        VecMulScalar(&pickup->WMatrix.mv[R], mul);
        VecMulScalar(&pickup->WMatrix.mv[U], mul);
        VecMulScalar(&pickup->WMatrix.mv[L], mul);
    }
}
void PickupHandler(PICKUP* pickup) {
    long col;
    FrObjectInitArg flag[2];
    REAL mul;
    FrPlayer* player;

    // act on mode

    switch (pickup->Mode) {

            // waiting to generate?

        case 0:

            pickup->Timer -= TimeStep;
            if (pickup->Timer <= 0) {
                pickup->Mode = 1;
                pickup->Timer = 0.0f;
                pickup->EnvRGB = 0xffff80;
#ifdef OLD_AUDIO
                PlaySfx3D(SFX_PICKUP_REGEN, SFX_MAX_VOL, 22050, &pickup->Pos, 2);
#else  // !OLD_AUDIO
       // TODO (JHarding): At level creation, this slams our 3d budget
                g_SoundEngine.Play3DSound(EFFECT_PickupGen, FALSE, pickup->Pos.v[0], pickup->Pos.v[1],
                                          pickup->Pos.v[2]);
#endif // !OLD_AUDIO
            }

            return;
            break;

            // alive

        case 1:

            // inc age

            pickup->Timer += TimeStep;

            // spin

            // RotMatrixY(&obj->body.Centre.WMatrix, TIME2MS(CurrentTimer()) / 2000.0f);
            FrUpdatePickupVisual(pickup, TimerCurrent);

            // need a light source?

            if (!pickup->Light) {
                pickup->Light = AllocLight();
                if (pickup->Light) {
                    CopyVec(&pickup->Pos, (FrVector3*)&pickup->Light->x);
                    pickup->Light->Reach = 512;
                    pickup->Light->Flag = LIGHT_FIXED | LIGHT_MOVING;
                    pickup->Light->Type = LIGHT_OMNI;
                }
            }

            // maintain light

            if (pickup->Light) {
                if (pickup->Timer < 0.75f) {
                    FTOL(pickup->Timer * 340.0f, col);
                } else {
                    col = 255;
                }

                pickup->Light->r = col / 2;
                pickup->Light->g = col * 3 / 8;
                pickup->Light->b = 0;
            }

            // look for car collision

            for (player = PLR_PlayerHead; player; player = player->next) {
                if (((!player->PickupNum && !player->PickupCycleSpeed) || pickup->Clone) &&
                    !player->Spectator) {
                    if (BBTestXZY(&pickup->BBox, &player->car.BBox)) {
                        pickup->Mode = 2;
                        pickup->Timer = 0.0f;

                        SetVector(&pickup->Vel, player->ownedObject->body.Centre.Vel.v[X] / 2.0f, -64.0f,
                                  player->ownedObject->body.Centre.Vel.v[Z] / 2.0f);

                        if (!pickup->Clone) {
#ifdef OLD_AUDIO
                            PlaySfx3D(SFX_PICKUP, SFX_MAX_VOL, 22050, &pickup->Pos, 2);
#else  // !OLD_AUDIO
                            g_SoundEngine.Play3DSound(EFFECT_Pickup, FALSE, pickup->Pos.v[0],
                                                      pickup->Pos.v[1], pickup->Pos.v[2]);
#endif // !OLD_AUDIO
                            if (player->type == PLAYER_REMOTE) {
                                GivePickupToPlayer(player, PICKUP_TYPE_DUMMY);
                            } else {
                                player->PickupCycleDest =
                                    (REAL)SelectPickupForRoll(player->driverState.racePosition,
                                                              player->type != PLAYER_LOCAL, rand() & 32767);
                                player->PickupCycleSpeed = Real(PICKUP_CYCLE_TIME);
                            }
                        } else {
#ifdef OLD_AUDIO
                            PlaySfx3D(SFX_PUTTYBOMB_BANG, SFX_MAX_VOL, 22050, &pickup->Pos, 2);
#else  // !OLD_AUDIO
                            g_SoundEngine.Play3DSound(EFFECT_PuttyBombBang, FALSE, pickup->Pos.v[0],
                                                      pickup->Pos.v[1], pickup->Pos.v[2]);
#endif // !OLD_AUDIO
                            flag[0] = (FrObjectInitArg)player;
                            flag[1] = TRUE;
                            CreateObject(&player->car.Body->Centre.Pos, &player->car.Body->Centre.WMatrix,
                                         OBJECT_TYPE_PUTTYBOMB, flag);
                        }

                        break;
                    }
                }
            }

            return;
            break;

            // dissappearing

        case 2:

            // inc age

            pickup->Timer += TimeStep;

            // spin

            FrUpdatePickupVisual(pickup, TimerCurrent);
            FTOL(-pickup->Timer * 255.0f + 255.0f, col);

            // maintain light

            if (pickup->Light) {
                pickup->Light->r = col / 2;
                pickup->Light->g = col * 3 / 8;
                pickup->Light->b = 0;
            }

            // set pos

            VecPlusScalarVec(&pickup->GenPos, pickup->Timer, &pickup->Vel, &pickup->Pos);

            // done?

            if (pickup->Timer > 1.0f) {
                if (pickup->Light) {
                    FreeLight(pickup->Light);
                    pickup->Light = NULL;
                }

                if (pickup->Clone) {
                    pickup->Mode = PICKUP_STATE_FREE;
                    return;
                } else {
                    if (IsMultiPlayer()) {
                        pickup->Mode = PICKUP_STATE_GENERATING;
                        pickup->Timer = PICKUP_GEN_TIME;
                        CopyVec(&pickup->GenPos, &pickup->Pos);
                    } else {
                        pickup->Mode = PICKUP_STATE_INACTIVE;
                        AllowOnePickup(-1);
                    }
                }
            }

            return;
            break;

            // holding - waiting for permission to generate

        case 3:
            return;
            break;
    }
}

////////////////////////////////////////////////////////////////
//
// GivePickupToPlayer:
//
////////////////////////////////////////////////////////////////

void GivePickupToPlayer(FrPlayer* player, unsigned long type, unsigned count) {

    // init the pickup

    player->PickupType = type;
    player->PickupTarget = NULL;
    player->PickupCycleSpeed = 0;

    switch (player->PickupType) {
        case PICKUP_TYPE_FIREWORKPACK:
            player->PickupNum = 3;
            break;
        case PICKUP_TYPE_WATERBOMB:
            player->PickupNum = 3;
            break;
        default:
            player->PickupNum = 1;
            break;
    }

    if (count)
        player->PickupNum = count > 99 ? 99 : count;

    // turn on target if necessary

    if (player->PickupType == PICKUP_TYPE_FIREWORK || player->PickupType == PICKUP_TYPE_FIREWORKPACK) {
        PlayerTargetOn(player);
        if (IsMultiPlayer())
            SendTargetStatus(player->PlayerID, TRUE);
    } else {
        PlayerTargetOff(player);
    }

    // Store replay event if necessary
    if (RPL_RecordReplay) {
        ReplayStoreGotPickup(player->ownedObject, count);
    }

    // If it is the putty bomb, activate it straight away
    if (player->PickupType == PICKUP_TYPE_PUTTYBOMB && !AllWeapons && !count) {
        FirePlayerWeapon(player->ownedObject);
    }
}

//***********************************************************************************************************

////////////////////////////////////////////////////////////////
//
// PSX Draw Pickup stuff
//
////////////////////////////////////////////////////////////////
