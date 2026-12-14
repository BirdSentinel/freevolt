#include "system/fr_system_pointer_types.h"
//-----------------------------------------------------------------------------
// File: fr_object_factory.h
//
// Desc: Initialization (and destruction) functions for objects.
//       This is a companion file to ai_init.cpp that intializes the object's
//       AI variables.
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_OBJECT_FACTORY_H
#define FR_OBJECT_FACTORY_H

#include "object/fr_object_registry.h"
#include "render/fr_render_models.h"

#include "editor/fr_editor_object.h"

#include "render/fr_render_pipeline.h"

// Forward declarations
struct LightStruct;
struct PlayerStruct;

// defines and macros

#define SPEEDUP_GEN_HEIGHT Real(22.0f)
#define SPEEDUP_GEN_WIDTH Real(15.0f)
#define CLOUD_NUM 64
#define CLOUD_DIST Real(1024.0f)

#define PLANET_SUN 11
#define DRAGON_FIRE_NUM 50
#define DISSOLVE_PARTICLE_SIZE Real(8.0f)
#define SUN_STAR_NUM 2048
#define SUN_OVERLAY_NUM 4

#define SPLASH_POLY_NUM 150

// object enum list

enum {
    OBJECT_TYPE_CAR = -1,

    OBJECT_TYPE_BARREL,
    OBJECT_TYPE_BEACHBALL,
    OBJECT_TYPE_PLANET,
    OBJECT_TYPE_PLANE,
    OBJECT_TYPE_COPTER,
    OBJECT_TYPE_DRAGON,
    OBJECT_TYPE_WATER,
    OBJECT_TYPE_TROLLEY,
    OBJECT_TYPE_BOAT,
    OBJECT_TYPE_SPEEDUP,
    OBJECT_TYPE_RADAR,
    OBJECT_TYPE_BALLOON,
    OBJECT_TYPE_HORSE,
    OBJECT_TYPE_TRAIN,
    OBJECT_TYPE_STROBE,
    OBJECT_TYPE_FOOTBALL,
    OBJECT_TYPE_SPARKGEN,
    OBJECT_TYPE_SPACEMAN,

    OBJECT_TYPE_SHOCKWAVE,
    OBJECT_TYPE_FIREWORK,
    OBJECT_TYPE_PUTTYBOMB,
    OBJECT_TYPE_WATERBOMB,
    OBJECT_TYPE_ELECTROPULSE,
    OBJECT_TYPE_OILSLICK,
    OBJECT_TYPE_OILSLICK_DROPPER,
    OBJECT_TYPE_CHROMEBALL,
    OBJECT_TYPE_CLONE,
    OBJECT_TYPE_TURBO,
    OBJECT_TYPE_ELECTROZAPPED,
    OBJECT_TYPE_SPRING,
    OBJECT_TYPE_PICKUP,
    OBJECT_TYPE_DISSOLVEMODEL,
    OBJECT_TYPE_FLAP,
    OBJECT_TYPE_LASER,
    OBJECT_TYPE_SPLASH,
    OBJECT_TYPE_BOMBGLOW,
    OBJECT_TYPE_WEEBEL,
    OBJECT_TYPE_PROBELOGO,
    OBJECT_TYPE_CLOUDS,
    OBJECT_TYPE_NAMEWHEEL,
    OBJECT_TYPE_SPRINKLER,
    OBJECT_TYPE_SPRINKLER_HOSE,
    OBJECT_TYPE_OBJECT_THROWER,
    OBJECT_TYPE_BASKETBALL,
    OBJECT_TYPE_TRACKSCREEN,
    OBJECT_TYPE_CLOCK,
    OBJECT_TYPE_CARBOX,
    OBJECT_TYPE_STREAM,
    OBJECT_TYPE_CUP,
    OBJECT_TYPE_3DSOUND,
    OBJECT_TYPE_STAR,
    OBJECT_TYPE_FOX,
    OBJECT_TYPE_TUMBLEWEED,
    OBJECT_TYPE_SMALLSCREEN,
    OBJECT_TYPE_LANTERN,
    OBJECT_TYPE_SKYBOX,
    OBJECT_TYPE_SLIDER,
    OBJECT_TYPE_BOTTLE,
    OBJECT_TYPE_BUCKET,
    OBJECT_TYPE_CONE,
    OBJECT_TYPE_CAN,
    OBJECT_TYPE_LILO,
    OBJECT_TYPE_GLOBAL,
    OBJECT_TYPE_RAIN,
    OBJECT_TYPE_LIGHTNING,
    OBJECT_TYPE_SHIPLIGHT,
    OBJECT_TYPE_PACKET,
    OBJECT_TYPE_ABC,
    OBJECT_TYPE_WATERBOX,
    OBJECT_TYPE_RIPPLE,
    OBJECT_TYPE_FLAG,
    OBJECT_TYPE_DOLPHIN,
    OBJECT_TYPE_GARDEN_FOG,
    OBJECT_TYPE_FOGBOX,
    OBJECT_TYPE_WHIRLPOOL,

    OBJECT_TYPE_MAX
};

// structures

typedef struct {
    long (*InitFunc)(OBJECT* obj, FrObjectInitArg* flags);
    long AllocSize;
} OBJECT_INIT_DATA;

typedef struct {
    long FadeUp, FadeDown;
    REAL Range;
    MODEL_RGB rgb;
    FrVector3 GlowOffset;
} STROBE_TABLE;

//
// object sub-structures
//

typedef struct {
    REAL SpinSpeed;
} BARREL_OBJ;

typedef struct {
    long OwnPlanet, OrbitPlanet;
    REAL OrbitSpeed, SpinSpeed;
    FrVector3 OrbitOffset;
    FrMatrix3 OrbitMatrix;
    VISIMASK VisiMask;
} PLANET_OBJ;

typedef struct {
    long r, g, b, rgb;
    REAL Rot, RotVel;
} SUN_OVERLAY;

typedef struct {
    FrVector3 Pos;
    long rgb;
} SUN_STAR;

typedef struct {
    PLANET_OBJ Planet;
    SUN_OVERLAY Overlay[SUN_OVERLAY_NUM];
    SUN_STAR Star[SUN_STAR_NUM];
    VERTEX_TEX0 Verts[SUN_STAR_NUM];
    VISIMASK VisiMask;
} SUN_OBJ;

typedef struct {
    long PropModel;
    REAL Rot, Speed;
    FrVector3 GenPos, Offset, PropPos;
    FrMatrix3 BankMatrix, PropMatrix;
} PLANE_OBJ;

#define COPTER_FLYING (0)
#define COPTER_TURNING (1)
#define COPTER_WAIT (2)

typedef struct {
    long BladeModel1, BladeModel2;
    FrVector3 BladePos1, BladePos2;
    FrMatrix3 BladeMatrix1, BladeMatrix2;

    long State;
    QUATERNION OldInitialQuat;
    QUATERNION InitialQuat;
    QUATERNION CurrentUpQuat;
    REAL TurnTime;
    BBOX FlyBox;
    FrVector3 Destination;
    FrVector3 Direction;
    REAL MaxVel;
    REAL Acc;

} COPTER_OBJ;

typedef struct {
    long rgb;
    REAL Time, MinSize, Size, Spin, SpinSpeed;
    FrVector3 Pos;
    FrMatrix3 Matrix;
} DRAGON_FIRE;

typedef struct {
    long BodyModel, HeadModel, FireGenTime;
    REAL Count;
    FrVector3 FireGenPoint, FireGenDir;
    DRAGON_FIRE Fire[DRAGON_FIRE_NUM];
} DRAGON_OBJ;

typedef struct {
    REAL Height, Time, TotalTime;
} WATER_VERTEX;

typedef struct {
    long VertNum;
    REAL Scale;
    WATER_VERTEX Vert[1];
} WATER_OBJ;

typedef struct {
    REAL Height;
    REAL TimeX, TotalTimeX;
    REAL TimeHeight, TotalTimeHeight;
    REAL TimeZ, TotalTimeZ;
    REAL SteamTime;
    FrMatrix3 Ori;
} BOAT_OBJ;

typedef struct {
    REAL Time;
} RADAR_OBJ;

typedef struct {
    REAL Time, Height;
} BALLOON_OBJ;

typedef struct {
    REAL CreakFlag, Time;
    FrMatrix3 Mat;
} HORSE_OBJ;

typedef struct {
    FrVector3 WheelPos[4];
    long FrontWheel, BackWheel, WhistleFlag;
    REAL TimeFront, TimeBack, SteamTime;
    FrVector3 RouteStart;
    REAL RouteLength, RouteProgress;
} TRAIN_OBJ;

typedef struct {
    long StrobeCount, StrobeNum;
    long FadeUp, FadeDown;
    long r, g, b;
    REAL Range, Glow;
    FrVector3 LightPos;
} STROBE_OBJ;

typedef struct {
} SPACEMAN_OBJ;

typedef struct {
    long Mode, Clone;
    REAL Timer;
    FrVector3 Pos, Vel;
} PICKUP_OBJ;

typedef struct {
    long Mode, ID;
    REAL Timer;
    FrVector3 Pos, Vel;
} STAR_OBJ;

typedef struct {
    FrVector3 Vel, Rot;
} DISSOLVE_PARTICLE;

typedef struct {
    REAL Age;
    MODEL Model;
    long EnvRGB;
} DISSOLVE_OBJ;

typedef struct {
    FrVector3 Dest;     // Lasers destination point (first world collision poly)
    FrVector3 Delta;    // Vector from laser pos to destination
    REAL Dist;          // Fraction of Delta to first object collision
    REAL Width;         // Laser beam width
    REAL RandWidth;     // Width modifier maximum
    REAL Length;        // Full length of laser
    REAL AlarmTimer;    // Alarm timeout
    long Phase;         // Phase difference
    bool ObjectCollide; // Whether to check against objects
    VISIMASK VisiMask;  // Visibox mask
} LASER_OBJ;

typedef struct {
    FrVector3 Pos[4];
    FrVector3 Vel[4];
    REAL Frame, FrameAdd;
} SPLASH_POLY;

typedef struct {
    long Count;
    SPLASH_POLY Poly[SPLASH_POLY_NUM];
} SPLASH_OBJ;

struct CollPolyStruct;
typedef struct {
    REAL Width, Height;
    REAL LoSpeed, HiSpeed, Speed;
    REAL ChangeTime, Time;
    struct CollPolyStruct CollPoly;
    FrVector3 PostPos[2];
    REAL HeightMod[2];
} SPEEDUP_OBJ;

typedef struct {
    long Type;
    REAL Radius;
    FrVector3 Centre;
    FrVector3 Pos[4];
} CLOUD;

typedef struct {
    CLOUD Cloud[CLOUD_NUM];
} CLOUDS_OBJ;

struct NAMEWHEEL_OBJ {
    //  FLOAT   Angle, DestAngle;
    FrVector3 WheelPos;
    long StandModel;
    long WheelModel;
    long WheelModel2;
};

typedef struct {
    long ID, NextSfx; //, OnHose;
    long BaseModel, HeadModel;
    FrVector3 HeadPos;
    FrMatrix3 HeadMat;
    REAL HeadRot, LastRot, Sine, Reach;
    REAL OnHoseTimer;
} SPRINKLER_OBJ;

typedef struct {
    long ID;
    SPRINKLER_OBJ* Sprinkler;
} SPRINKLER_HOSE_OBJ;

typedef struct {
    long ID;
    long ObjectType;
    REAL Speed;
    long ReUse;
} OBJECT_THROWER_OBJ;

enum {
    TRACKSCREEN_STEADY,
    TRACKSCREEN_WOBBLY,

    TRACKSCREEN_NSTATES
};

struct OBJECT_TRACKSCREEN_OBJ {
    FrVector3 Corner[4];
    unsigned long State;
    long CurrentLevel;
    REAL Timer;
    long TPage;
    DRAW_3D_POLY Poly;
};

typedef struct {
    REAL SmallHandAngle;
    REAL LargeHandAngle;
    REAL DiscAngle;
    long BodyModel;
    long SmallHandModel;
    long LargeHandModel;
    long DiscModel;
} OBJECT_CLOCK_OBJ;

////////////////////////////////////////////////////////////////
// Car Box
enum {
    CARBOX_STACKED = 0,
    CARBOX_SELECTED,
    CARBOX_CHOOSABLE,
    CARBOX_OPENING,
    CARBOX_OPEN,

    CARBOX_NSTATES
};

struct OBJECT_CARBOX_OBJ {
    long CarType;
    long BoxModel;
    long PlainBoxModel;
    REAL Timer[4];
    unsigned long State[4];
    long AtHome[4];
    FrVector3 HomePos[4];
    QUATERNION HomeQuat[4];
    MODEL_POLY* FacePoly;

    //
    FrVector3 Pos[4];
    QUATERNION Quat[4];
    FrMatrix3 WMatrix[4];
    //$END_ADDITION
};

////////////////////////////////////////////////////////////////

typedef struct {
    REAL Height, Time, TotalTime;
    REAL Uoff, Voff;
} STREAM_VERTEX;

typedef struct {
    long VertNum;
    REAL Scale;
    VISIMASK VisiMask;
    STREAM_VERTEX Vert[1];
} STREAM_OBJ;

#define RIPPLE_TABLE_DIM 128

typedef struct {
    long Tpage, Width, Height, Dolphin, DolphinCount;
    long OffsetX, OffsetY, Master;
    REAL Timer, Scale;
    PLANE PlaneX, PlaneZ;
    BBOX Box;
    REAL WaterTable1[RIPPLE_TABLE_DIM * RIPPLE_TABLE_DIM];
    REAL WaterTable2[RIPPLE_TABLE_DIM * RIPPLE_TABLE_DIM];
    REAL *WaterTableCurrent, *WaterTableLast;
    VISIMASK VisiMask;
} RIPPLE_OBJ;

typedef struct {
    REAL Timer;
    long JumpFlag;
    FrVector3 JumpVec1, JumpVec2;
    struct PlayerStruct* FromPlayer;
    MODEL Model;
} FOX_OBJ;

typedef struct {
    REAL Time, TimeAdd;
} FOX_VERT;

typedef struct {
    long Type;
} OBJECT_CUP_OBJ;

typedef struct {
    long CurrentLevel;
    REAL Timer;
    long TPage;
    DRAW_3D_POLY Poly;
} SMALLSCREEN_OBJ;

typedef struct {
    REAL Brightness;
} LANTERN_OBJ;

typedef struct _SLIDER_OBJ {
    long ID;
    REAL LastTime, Time;
    FrVector3 Origin;
} SLIDER_OBJ;

#define SOUND_3D_MAX_WAIT Real(20)

#ifdef OLD_AUDIO
typedef struct {
    long Sfx;
    long Mode;
    REAL Range;
    REAL Timer;
} SOUND3D_OBJ;
#else
typedef struct {
    long Sfx;
    long Mode;
    REAL Range;
    REAL Timer;
} SOUND3D_OBJ;
#endif // OLD_AUDIO

enum {
    RAINDROP_SLEEP,
    RAINDROP_FALL,
    RAINDROP_SPLASH,
};

#define RAINDROP_NUM 500
#define RAIN_YTOL 50.0f
#define RAIN_XTOL 320.0f
#define RAIN_ZMIN -1000.0f
#define RAIN_ZMAX 3000.0f

typedef struct {
    long Mode;
    REAL Timer, HitHeight;
    FrVector3 Pos;
    FrVector3 Velocity;
    PLANE* Plane;
} RAINDROP;

typedef struct {
    RAINDROP Drop[RAINDROP_NUM * 4]; // Independent weather around each local camera.
    VERTEX_TEX0 Vert[RAINDROP_NUM * 2];
} RAIN_OBJ;

typedef struct {
    long Mode;
    REAL Timer;
} LIGHTNING_OBJ;

typedef struct {
    REAL Time;
    BOUNDING_BOX Box;
} WATERBOX_OBJ;

typedef struct {
    REAL Time;
    BOUNDING_BOX Box;
    long RealFogRGB;
} FOGBOX_OBJ;

typedef struct {
    FrVector3 pos, vel, imp;
    REAL length;
    REAL invMass;
} FLAG_PARTICLE;

typedef struct {

    VISIMASK VisiMask;

    int tpage;
    int w, h;
    int cVert;
    int cTris;
    REAL length, lengthD;
    FLAG_PARTICLE* pParticle;

    REAL cxRipple;
    REAL cyRipple;
    REAL czRipple;
    REAL amplitude;

    VERTEX_TEX1* pVert;
    unsigned short* pIndex;

} FLAG_DATA_OBJ;

typedef struct {
    VISIMASK VisiMask;
    REAL Time;
} DOLPHIN_OBJ;

// external function prototypes

extern long TotalStarNum, StarModelNum;

extern void LoadObjects(char* file);
extern long CountFileStars(long levnum);
extern OBJECT* CreateObject(FrVector3* pos, FrMatrix3* mat, long ID, FrObjectInitArg* flags);
extern void InitStars(void);

//
// Macro used to register object init data.
// This macro creates a static constructor that gets executed when the app
// starts up. This guarantees the object init data is registered before any
// objects are actually created.
#define REGISTER_OBJECT(Type, InitFn, Size)                                                                  \
    struct REGISTER_##Type {                                                                                 \
        REGISTER_##Type() {                                                                                  \
            ObjInitData[Type].InitFunc = InitFn;                                                             \
            ObjInitData[Type].AllocSize = Size;                                                              \
        }                                                                                                    \
    };                                                                                                       \
    static REGISTER_##Type _##Type;

// external global variables
extern OBJECT_INIT_DATA ObjInitData[];
//$END_ADDITION(mwetzel)

#endif // FR_OBJECT_FACTORY_H
