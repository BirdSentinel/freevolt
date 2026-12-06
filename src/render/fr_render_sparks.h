//-----------------------------------------------------------------------------
// File: fr_render_sparks.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_RENDER_SPARKS_H
#define FR_RENDER_SPARKS_H

#include "system/fr_system_types.h"
#include "render/fr_render_pipeline.h"

struct object_def;

// The different kinds of sparks
typedef enum SparkTypeEnum {
    SPARK_NONE = -1,
    SPARK_SPARK = 0,
    SPARK_SPARK2,
    SPARK_SNOW,
    SPARK_POPCORN,
    SPARK_GRAVEL,
    SPARK_SAND,
    SPARK_GRASS,
    SPARK_ELECTRIC,
    SPARK_WATER,
    SPARK_DIRT,
    SPARK_SMOKE1,
    SPARK_SMOKE2,
    SPARK_SMOKE3,
    SPARK_BLUE,
    SPARK_BIGBLUE,
    SPARK_SMALLORANGE,
    SPARK_SMALLRED,
    SPARK_EXPLOSION1,
    SPARK_EXPLOSION2,
    SPARK_STAR,
    SPARK_PROBE_SMOKE,
    SPARK_SPRINKLER,
    SPARK_SPRINKLER_BIG,
    SPARK_DOLPHIN,
    SPARK_DOLPHIN_BIG,
    SPARK_SPARK3,
    SPARK_ROADDUST,
    SPARK_GRASSDUST,
    SPARK_SOILDUST,
    SPARK_GRAVELDUST,
    SPARK_SANDDUST,

    SPARK_DEFAULT_NTYPES,
    // Track properties can define additional particle types in slots 31..63.
    SPARK_NTYPES = 64
} SPARK_TYPE;

/////////////////////////////////////////////////////////////////////
//
// Spark trail info
//
/////////////////////////////////////////////////////////////////////

enum {
    TRAIL_NONE = -1,
    TRAIL_FIREWORK = 0,
    TRAIL_SPARK,
    TRAIL_SMOKE,

    TRAIL_DEFAULT_NTYPES,
    TRAIL_NTYPES = 32
};

#define MAX_TRAILS (256)
#define TRAIL_MAX_BITS (16)

#define TRAIL_FADES (0x1)
#define TRAIL_SHRINKS (0x2)
#define TRAIL_EXPANDS (0x4)

typedef struct TrailDataStruct {
    REAL U, V, Usize, Vsize;
    REAL EndU, EndV;
    long A, R, G, B;
    long Type;
    REAL LifeTime;
    REAL Width;
    long MaxTrails;
    long TexturePage;
} TRAIL_DATA;

typedef struct SparkTrailStruct {
    bool Free;
    FrVector3 Pos[TRAIL_MAX_BITS];
    TRAIL_DATA* Data;
    long FirstTrail;
    long MaxTrails;
    long NTrails;
} TRAIL;

/////////////////////////////////////////////////////////////////////
//
// The static info for each different spark type
//
/////////////////////////////////////////////////////////////////////

typedef struct SparkDataStruct {
    FACING_POLY FacingPoly;
    long SparkType;    // Bit flags for spark subtypes
    REAL Mass;         // Mass
    REAL Resistance;   // Air resistance
    REAL Friction;     // Sliding friction
    REAL Restitution;  // Bounciness
    REAL LifeTime;     // Max lifetime
    REAL LifeTimeVar;  // Randomly subratcted from lifetime
    REAL SpinRateBase; // Average spin rate (radians per second)
    REAL SpinRateVar;  // Variation about spin rate
    REAL SizeVar;      // Variation about size
    REAL GrowRateBase; // Average grow rate
    REAL GrowRateVar;  // Variation about grow rate
    long TrailType;    // The trail number
} SPARK_DATA;

#define SPARK_WORLD_COLLIDE (0x1)   // Collides with world?
#define SPARK_OBJECT_COLLIDE (0x2)  // Collides with objects?
#define SPARK_CREATE_TRAIL (0x4)    // Has a trail?
#define SPARK_FIELD_AFFECT (0x8)    // Affected by force fields?
#define SPARK_SPINS (0x10)          // Spin?
#define SPARK_GROWS (0x20)          // Expand/ shrink?
#define SPARK_CAMERA_COLLIDE (0x40) // Collide with camera
#define SPARK_SEMI (0x80)           // Draw poly semi transparent
#define SPARK_FLAT (0x100)          // Draw poly horizontal?

/////////////////////////////////////////////////////////////////////
//
// The spark variables
//
/////////////////////////////////////////////////////////////////////

typedef struct SparkStruct {
    // Status
    bool Free; // Whether spark is available
    VISIMASK VisiMask;

    FrVector3 Pos; // Current position
    FrVector3 Vel; // Current velocity

    REAL Spin, SpinRate; // Current angle and rate of spin
    REAL Grow, GrowRate; // Rate of expansion/ contraction

    TRAIL* Trail; // the spark trail number if it exists
    REAL TrailTime;

    SPARK_DATA* Data; // Information on type of spark

    REAL Age; // Current age
} SPARK;

// Spark generator
typedef struct SparkGenStruct {
    SPARK_TYPE Type;   // Type of spark
    VISIMASK VisiMask; // Visibox mask

    struct object_def* Parent; // Parent object

    FrVector3 SparkVel; // Average (parent-relative) velocity
    REAL SparkVelVar;   // Variation about velocity

    REAL Time, MaxTime; // Time and max time between sparks
} SPARK_GEN;

#define MAX_SPARKS 1024 // max number of sparks in game

#define MIN_SPARK_VEL Real(100.0f)  // No sparks below this speed
#define MAX_SPARK_VEL Real(1600.0f) // Always sparks above this speed

#define MIN_DUST_IMPULSE Real(3.0f)
#define DUST_PROBABILITY Real(0.2f)
#define DUST_SCALE Real(50.0f)
#define DUST_RND_SCALE Real(30.0f)

/////////////////////////////////////////////////////////////////////
//
// External function prototypes
//
extern void InitSparks();
extern void ProcessSparks();
extern unsigned FrSparkGeneration(int index);
extern long FrSetRecordedSparkPlayback(long enabled);
extern void ReserveWeaponSparks(int count);
extern SPARK* CreateSpark(SPARK_TYPE type, FrVector3* pos, FrVector3* vel, REAL velVar, VISIMASK mask);
extern void DrawSparks();
extern REAL SparkProbability(REAL vel);

extern TRAIL* GetFreeTrail(long trailType);
extern void FreeTrail(TRAIL* trail);
extern void UpdateTrail(TRAIL* trail, FrVector3* newPos);
extern void ModifyFirstTrail(TRAIL* trail, FrVector3* newPos);
extern void DrawTrails(void);

/////////////////////////////////////////////////////////////////////
//
// Externed Gloabl variables
//

extern SPARK Sparks[MAX_SPARKS];
extern int NActiveSparks;

extern TRAIL SparkTrail[MAX_TRAILS];
extern int NActiveTrails;

extern REAL gSparkDensity;
extern REAL gSmokeDensity;

#endif // FR_RENDER_SPARKS_H
