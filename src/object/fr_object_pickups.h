//-----------------------------------------------------------------------------
// File: fr_object_pickups.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_OBJECT_PICKUPS_H
#define FR_OBJECT_PICKUPS_H

#include "physics/fr_physics_collision.h"
#include "object/fr_object_registry.h"

struct LightStruct;
struct PlayerStruct;

#define MAX_PICKUPS_NORMAL 192
#define MAX_PICKUPS_CLONE 64
#define MAX_PICKUPS                                                                                          \
    (MAX_PICKUPS_NORMAL + MAX_PICKUPS_CLONE) //                  // Max number of pickup generating positions
#define MAX_PICKUPS_ALLOWED 2                // Max number of pickups per player
#define INITIAL_PICKUPS 5                    // initial number of pickups
#define PICKUP_GEN_TIME Real(5.0f)           // Time for pickup to generate
#define PICKUP_CYCLE_TIME TO_TIME(Real(4.0f))
#define PICKUP_CYCLE_TIME_CUBED TO_TIME(Real(4.0f * 4.0f * 4.0f))

typedef enum PickupStateEnum {
    PICKUP_STATE_GENERATING,
    PICKUP_STATE_ACTIVE,
    PICKUP_STATE_DYING,
    PICKUP_STATE_INACTIVE,
    PICKUP_STATE_FREE,

    PICKUP_NSTATES
} PICKUP_STATE;

enum {
    PICKUP_TYPE_NONE = -1,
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
    PICKUP_TYPE_WHIRLPOOL,

    PICKUP_NTYPES,
    PICKUP_TYPE_DUMMY,
};

////////////////////////////////////////////////////////////////
//
// Pickip data structure
//
////////////////////////////////////////////////////////////////

typedef struct PickupStruct {

    unsigned long ID;
    long Mode, Clone;
    long EnvRGB;
    long DefaultModel;
    REAL Timer;
    FrVector3 Pos;
    FrMatrix3 WMatrix;
    FrVector3 GenPos, Vel;
    BBOX BBox;
    struct LightStruct* Light;
    struct renderflags RenderFlags;
    REAL EnvOffsetX;
    REAL EnvOffsetY;
    REAL EnvScale;

} PICKUP;

extern PICKUP* AllocOnePickup(long clone = FALSE);
extern void FreeOnePickup(PICKUP* pickup);
extern void FreeAllPickups();

extern void InitPickups(void);
extern void InitOnePickup(PICKUP* pickup);
extern void InitPickupArray();
  extern void UpdateAllPickups();
  // Visual-only update shared by live races and replay; never awards a pickup.
  extern void FrUpdatePickupVisual(PICKUP* pickup, unsigned long visualTime);
extern void AllowOnePickup(long alive);
extern void GivePickupToPlayer(struct PlayerStruct* player, unsigned long type, unsigned count = 0);

extern void InitPickupWeightTables(void);
extern long SelectPickupForRoll(long position, long computer, long roll);
extern void InitPickupRaceWeightTables(void);

extern PICKUP PickupArray[MAX_PICKUPS];
extern long NPickups;
extern REAL GlobalPickupFlash;

extern short PickupWeight[][PICKUP_NTYPES];

#endif // FR_OBJECT_PICKUPS_H
