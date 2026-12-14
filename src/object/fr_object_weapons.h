#include "system/fr_system_pointer_types.h"
//-----------------------------------------------------------------------------
// File: fr_object_weapons.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_OBJECT_WEAPONS_H
#define FR_OBJECT_WEAPONS_H

//
// #include "sfx.h"
#include "sound/fr_sound_effect_engine.h"
//$END_MODIFICATIONS
#include "render/fr_render_pipeline.h"
#include "render/fr_render_models.h"
#include "physics/fr_physics_collision.h"
#include "render/fr_render_particles.h"
#include "physics/fr_physics_rigid_body.h"
#include "object/fr_object_registry.h"
// #include "spark.h"

#define PSX_COMPILE_WEAPONS

#define PSX_COMPILE_SPARKS
// #define PSX_SPARKS_FOR_ALL_WEAPONS

struct SparkTrailStruct;

enum {
    HALOTYPE_CIRCLE,
    HALOTYPE_ELLIPSE,
    HALOTYPE_4POINTSTAR,
    HALOTYPE_RING,
    HALOTYPE_CIRCLEHORIZ,
    HALOTYPE_SPINNER,
    HALOTYPE_SMOKE,
    HALOTYPE_MALTESECROSS,
    HALOTYPE_CIRCLE_STEF_SUN,
    HALOTYPE_PICKUP_INNER,
    HALOTYPE_PICKUP_OUTER,
    HALOTYPE_WINDMILL,
    HALOTYPE_REPOS_CIRCLE,
    HALOTYPE_REPOS_RING1,
    HALOTYPE_REPOS_RING2,
    HALOTYPE_REPOS_REDRING,

    HALOTYPE_HALO_COUNT,
};

// macros
enum { // Define types of environment mapping
    ENVTYPE_NONE,
    ENVTYPE_STANDARD,
    ENVTYPE_ELECTROPULSE,
    ENVTYPE_TURBO,
};

#define TARGET_BLINKMUL Real(10)
#define TARGET_ANIM_TIME TO_TIME(Real(0.5))
#define TARGET_SIZE Real(30)
#define TARGET_RANGE_MIN TO_LENGTH(Real(100.0))
#define TARGET_RANGE_MAX TO_LENGTH(Real(6000.0))

#define TURBO_NTRAILS 4

#define SHOCKWAVE_VEL TO_VEL(Real(6000.0f))
#define SHOCKWAVE_MIN_VEL TO_VEL(Real(1500.0f))
#define SHOCKWAVE_MAX_AGE TO_TIME(Real(2.0f))
#define SHOCKWAVE_RAD TO_LENGTH(Real(40.0f))
#define SHOCKWAVE_PULL_MAX_MUL (Real(0.1f))
#define SHOCKWAVE_PULL_MIN_MUL (Real(0.5f))

#define OILSLICK_LIST_MAX 64

#define OILY_WHEEL_TIME TO_TIME(Real(2.5))

#define OILSLICK_GRAV Real(2048.0f)
#define OILSLICK_MIN_SIZE Real(32.0f)
#define OILSLICK_MAX_SIZE Real(128.0f)

#define FIREWORK_MAX_AGE TO_TIME(Real(1.2))
#define FIREWORK_RADIUS TO_LENGTH(Real(100.0f))
#define FIREWORK_RADIUS_SQ (FIREWORK_RADIUS * FIREWORK_RADIUS)
#define FIREWORK_EXPLODE_RADIUS TO_LENGTH(Real(500.0f))
#define FIREWORK_EXPLODE_RADIUS_SQ (FIREWORK_EXPLODE_RADIUS * FIREWORK_EXPLODE_RADIUS)
#define FIREWORK_EXPLODE_MIN_RADIUS TO_LENGTH(Real(75.0f))
#define FIREWORK_EXPLODE_MIN_RADIUS_SQ (FIREWORK_EXPLODE_MIN_RADIUS * FIREWORK_EXPLODE_MIN_RADIUS)
#define FIREWORK_EXPLODE_OFFSET TO_LENGTH(Real(50.0f))
#define FIREWORK_EXPLODE_IMPULSE Real(100000.0f)
#define FIREWORK_EXPLODE_IMPULSE2 Real(100000.0f)
#define FIREWORK_RANGE_OFFSET Real(200.0)
#define FIREWORK_DIR_OFFSET Real(0.25)

#define DROPPER_GAP Real(64.0f)

#define ELECTRO_RANGE 384
#define ELECTRO_KILL_TIME TO_TIME(Real(3.0f))
#define ELECTROPULSE_NO_RETURN_TIME TO_TIME(Real(3.0))

#define CHROMEBALL_MIN_RAD TO_LENGTH(Real(4.0f))
#define CHROMEBALL_MAX_RAD TO_LENGTH(Real(64.0f))

#define WATERBOMB_RADIUS TO_LENGTH(Real(45.0f))
#define WATERBOMB_MAX_AGE TO_TIME(Real(30.0f))
#define WATERBOMB_MAX_WATER_TIME TO_TIME(Real(1.5f)) // floating time before bursting
#define WATERBOMB_BANG_VAR Real(2000.0f)
#define WATERBOMB_BANG_MIN Real(500.0f)

#define WATERBOMB_EXPLODE_RADIUS Real(700.0f)
#define WATERBOMB_EXPLODE_RADIUS_SQ (WATERBOMB_EXPLODE_RADIUS * WATERBOMB_EXPLODE_RADIUS)
#define WATERBOMB_EXPLODE_MIN_RADIUS Real(50.0f)
#define WATERBOMB_EXPLODE_MIN_RADIUS_SQ (WATERBOMB_EXPLODE_MIN_RADIUS * WATERBOMB_EXPLODE_MIN_RADIUS)
#define WATERBOMB_EXPLODE_OFFSET Real(50.0f)
#define WATERBOMB_EXPLODE_IMPULSE Real(100000.0f)
#define WATERBOMB_EXPLODE_IMPULSE2 Real(800000.0f)

#define PUTTYBOMB_COUNTDOWN TO_TIME(Real(10.0f))
#define PUTTYBOMB_COUNTDOWN2 TO_TIME(Real(1.0f))
#define PUTTYBOMB_NORETURN_TIME TO_TIME(Real(3.0f))
#define PUTTYBOMB_BANG_NUM 64
#define PUTTYBOMB_BANG_TIME TO_TIME(Real(2.5f))
#define PUTTYBOMB_ONE_BANG_TIME TO_TIME(Real(2.0f))
#define PUTTYBOMB_SPHERE_TIME TO_TIME(Real(0.5f))
#define PUTTYBOMB_BANG_STAGGER (PUTTYBOMB_BANG_TIME - PUTTYBOMB_ONE_BANG_TIME)
#define PUTTYBOMB_BANG_RADIUS TO_LENGTH(Real(128.0f))
#define PUTTYBOMB_SCORCH_RADIUS TO_LENGTH(Real(256.0f))
#define PUTTYBOMB_PUSH_RANGE TO_LENGTH(Real(64.0f))
#define PUTTYBOMB_BANG_IMPULSE_RANGE TO_LENGTH(Real(128.0f))
#define PUTTYBOMB_SMOKE_NUM 8

// structures

#include <pshpack1.h> // one-byte alignment for structs sent over network frequently
typedef struct {
    FrVector3 Pos;
    char QuatX, QuatY, QuatZ, QuatW;
    unsigned long ID;
    long Weapon;
    GLOBAL_ID GlobalID;
    unsigned long Time;
} WEAPON_REMOTE_DATA;
#include <poppack.h>

#include <pshpack1.h> // one-byte alignment for structs sent over network frequently
typedef struct {
    unsigned long ID;
    long Status;
} TARGET_STATUS_DATA;
#include <poppack.h>

typedef struct {
    FrVector3 Pos;
    FrVector3 Vel;
    short Angle;
    short Spin;

} SHOCK_SPINNER;

typedef struct {
    long Alive;
    REAL Age, Reach;
    double TrailParticles; // Fractional emission carried between render frames.
    FrVector3 OldPos;
    BBOX Box;

} SHOCKWAVE_OBJ;

typedef struct {
    OBJECT* Target;
    bool Exploded;
    REAL Age;
    REAL SmokeTime;
    REAL SparkTime;
    struct SparkTrailStruct* Trail;
    REAL TrailTime;

} FIREWORK_OBJ;

typedef struct {
    FrVector3 Pos, Vel;
    REAL Age, Size, Life;
} PUTTYBOMB_BANG;

typedef struct {
    REAL Timer, SphereRadius;
    REAL OrigAerialLen;
    FrVector3 Pos;
    BBOX Box;
    PUTTYBOMB_BANG Bang[PUTTYBOMB_BANG_NUM];
    long SmokeVert[PUTTYBOMB_SMOKE_NUM];
    REAL SmokeTime;
} PUTTYBOMB_OBJ;

typedef struct {
    REAL Time, TimeAdd;
} PUTTYBOMB_VERT;

typedef struct {
    REAL Age, BangTol, ScalarHoriz, ScalarVert;
    REAL WaterTime; // time spent floating on water
} WATERBOMB_OBJ;

typedef struct {
    REAL Age;
    MODEL Model;
    long JumpFlag;
    FrVector3 JumpPos1[MAX_NUM_PLAYERS], JumpPos2[MAX_NUM_PLAYERS];
    void* Player[MAX_NUM_PLAYERS];
#ifdef OLD_AUDIO
    SAMPLE_3D* ZapSfx;
#else
    CSoundEffectInstance* pZapSound;
#endif
} ELECTROPULSE_OBJ;

typedef struct {
    long Mode;
    REAL Age, LandHeight, Size, MaxSize, Ymin, Ymax;
    // Boat Racing: the slick floats flat on the water surface instead of
    // projecting onto the terrain below.
    long Floating;
    FrVector3 Pos[4], Vel[4];
} OILSLICK_OBJ;

typedef struct {
    long Count;
    REAL Age;
    FrVector3 LastPos;
} OILSLICK_DROPPER_OBJ;

// Whirlpool: an underwater cyclone spinning on the water surface in boat
// races. It is a sabotage weapon: boats near it are yanked around, heeled over
// and spun, the harder the closer they get to the centre; a boat that runs
// over the core is swallowed at once, at any speed, dragged under and repositioned.
// A boat running a battery turbo skims straight over it untouched.
#define WHIRLPOOL_PULL_RADIUS 520.0f
#define WHIRLPOOL_CORE_RADIUS 140.0f
#define WHIRLPOOL_COLLAPSE_TIME 2.0f // the funnel contracts to nothing over this at the end
#define WHIRLPOOL_LIFETIME 25.0f
#define WHIRLPOOL_SINK_TIME 1.4f    // caught boats are reset after this at the latest
#define WHIRLPOOL_SINK_DEPTH 500.0f

typedef struct {
    REAL Age;
    REAL Strength;                    // 0..1 grow-in / fade-out factor
    REAL SurfaceY;                    // Y of the water surface at the centre
    REAL TrapTime[MAX_NUM_PLAYERS];   // time spent inside the core, per player slot
    REAL SinkTime[MAX_NUM_PLAYERS];   // time spent being dragged under, per player slot
} WHIRLPOOL_OBJ;

typedef struct {
    REAL Age, Radius;
} CHROMEBALL_OBJ;

typedef struct {
} CLONE_OBJ;

typedef struct {
    REAL Time, TimeAdd;
    REAL Size, Offset;
} TURBO2_VERT;

typedef struct {
    REAL Age, LifeTime, SparkTime, TrailTime;
    REAL Force;
} TURBO_OBJ;

typedef struct {
    REAL Age, LifeTime;
    MODEL Model;
} TURBO2_OBJ;

typedef struct {
} SPRING_OBJ;

typedef struct {
    REAL Time, TimeAdd;
} ELECTROPULSE_VERT;

typedef struct {
    REAL X, Z, Radius, SquaredRadius;
    REAL Ymin, Ymax;
} OILSLICK_LIST;

typedef struct {
    MODEL Model;
} ELECTROZAPPED_OBJ;

typedef struct {
    REAL Time, TimeAdd;
} ELECTROZAPPED_VERT;

typedef struct {
    REAL Timer;
    MODEL Model;
} BOMBGLOW_OBJ;

typedef struct {
    REAL Time, TimeAdd;
} BOMBGLOW_VERT;

typedef struct {
    int Age;
} DUMMYPICKUP_OBJ;

#include <pshpack1.h> // one-byte alignment for structs sent over network frequently
typedef struct {
    GLOBAL_ID ObjID;
    unsigned long Player1ID;
    unsigned long Player2ID;
} BOMB_TRANSFER_DATA;
#include <poppack.h>

// prototypes
struct PlayerStruct;

extern void ResetOilSlickList(void);
extern void SendWeaponNew(FrVector3* pos, FrMatrix3* mat, unsigned long id, long weapon, GLOBAL_ID GlobalID);
extern int ProcessWeaponNew(void);
extern void SendTargetStatus(unsigned long id, long status);
extern int ProcessTargetStatus(void);

extern long InitShockwave(OBJECT* obj, FrObjectInitArg* flags);
extern long InitFirework(OBJECT* obj, FrObjectInitArg* flags);
extern long InitPuttyBomb(OBJECT* obj, FrObjectInitArg* flags);
extern long InitWaterBomb(OBJECT* obj, FrObjectInitArg* flags);
extern long InitElectroPulse(OBJECT* obj, FrObjectInitArg* flags);
extern long InitOilSlick(OBJECT* obj, FrObjectInitArg* flags);
extern long InitOilSlickDropper(OBJECT* obj, FrObjectInitArg* flags);
extern long InitWhirlpool(OBJECT* obj, FrObjectInitArg* flags);
extern long InitChromeBall(OBJECT* obj, FrObjectInitArg* flags);
extern long InitClone(OBJECT* obj, FrObjectInitArg* flags);
extern long InitTurbo(OBJECT* obj, FrObjectInitArg* flags);
extern long InitTurbo2(OBJECT* obj, FrObjectInitArg* flags);
extern long InitSpring(OBJECT* obj, FrObjectInitArg* flags);
extern long InitElectroZapped(OBJECT* obj, FrObjectInitArg* flags);
extern long InitBombGlow(OBJECT* obj, FrObjectInitArg* flags);

extern void ShockwaveHandler(OBJECT* obj);
extern void FireworkHandler(OBJECT* obj);
extern void PuttyBombHandler(OBJECT* obj);
extern void PuttyBombBang(OBJECT* obj);
extern void WaterBombHandler(OBJECT* obj);
extern void ElectroPulseHandler(OBJECT* obj);
extern void OilSlickHandler(OBJECT* obj);
extern void OilSlickDropperHandler(OBJECT* obj);
extern void WhirlpoolHandler(OBJECT* obj);
extern void FrDrawWhirlpools(void);
extern void ChromeBallHandler(OBJECT* obj);
extern void CloneHandler(OBJECT* obj);
extern void Turbo2Handler(OBJECT* obj);
extern void FrDrawFloatingOilSlicks();
extern void SpringHandler(OBJECT* obj);
extern void ElectroZappedHandler(OBJECT* obj);
extern void BombGlowHandler(OBJECT* obj);
extern void TransferBomb(OBJECT* obj, struct PlayerStruct* player1, struct PlayerStruct* player2);

extern void RenderShockwave(OBJECT* obj);
extern void RenderElectroPulse(OBJECT* obj);
extern void RenderChromeBall(OBJECT* obj);
extern void RenderPuttyBombBang(OBJECT* obj);
extern void RenderElectroZapped(OBJECT* obj);
extern void RenderWaterBomb(OBJECT* obj);
extern void RenderOilSlick(OBJECT* obj);

extern void ShockwaveWorldMeshFxChecker(void* data);
extern void ShockwaveModelMeshFxChecker(void* data);
extern void PuttyBombWorldMeshFxChecker(void* data);
extern void PuttyBombModelMeshFxChecker(void* data);

extern void RenderTurbo2(OBJECT* obj);
extern void RenderBombGlow(OBJECT* obj);
extern void PuttyBombMove(OBJECT* obj);

extern OBJECT* WeaponTarget(OBJECT* playerObj);

extern long InitPickup(OBJECT* obj, FrObjectInitArg* flags);

// globals

extern long OilSlickCount;
extern OILSLICK_LIST OilSlickList[];

#ifdef N64
extern FrVector3 WaterBombVel extern FrVector3 WaterBombOff extern FrVector3 BombSmokeVel
#endif

#ifdef PSX

    // void DrawOil(VEC *p0, VEC *p1, VEC *p2, VEC *p3, REAL tu, REAL tv, REAL twidth, REAL theight, long *
    // OT,  MATRIX *Cam, VECTOR * CamPos );
    void
    RenderWeapons(long* OT, CAMERA* Cam);
void OilSlick(FrCar* car, long* OT, MATRIX* Cam, VECTOR* CamPos);
void RenderRepositionStuff(unsigned long* ot, FrCar* car, MATRIX* cam_mat, VECTOR* cam_pos);
void RenderHalo_2D(long* ot, short x, short y, int in_col, int out_col, short halo_type, short ot_offset,
                   short scale);
void InitHaloPolys(void);

#endif

#endif
