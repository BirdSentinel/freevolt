//-----------------------------------------------------------------------------
// File: fr_camera_camera.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_CAMERA_CAMERA_H
#define FR_CAMERA_CAMERA_H

#include "vehicle/fr_vehicle_car.h"
#include "object/fr_object_registry.h"

// macros

#define MAX_CAMERAS 8

#define CAMERA_LEFT (Keys[DIK_A])
#define CAMERA_RIGHT (Keys[DIK_D])
#define CAMERA_UP (Keys[DIK_W])
#define CAMERA_DOWN (Keys[DIK_S])
#define CAMERA_BACKWARDS (Keys[DIK_Q])
#define CAMERA_FORWARDS (Keys[DIK_E])

#define LENS_DIST_MOD 0.25f
#define MIN_LENS (-HALF * BaseGeomPers)

enum {
    CAM_FOLLOW,
    CAM_ATTACHED,
    CAM_RAIL,
    CAM_FREEDOM,
    CAM_NEWFOLLOW,
    CAM_EDIT,
    CAM_SWEEP,

    CAM_NTYPES
};
typedef long CAMTYPE;

enum {
    CAMERA_FLAG_FREE,
    CAMERA_FLAG_PRIMARY,
    CAMERA_FLAG_SECONDARY,
};

typedef struct CameraStruct {

    // Camera type
    long Type;
    long SubType;

    // Position and matrix function pointers
    void (*CalcCamPos)(struct CameraStruct* camera);
    void (*CalcCamLook)(struct CameraStruct* camera);

    // Camera Orientation
    FrMatrix3 WMatrix;
    QUATERNION Quat;

    // Camera's world position (this and last frame)
    FrVector3 WPos;
    FrVector3 OldWPos;
    FrVector3 Vel;

    // Camera's object-relative offset (if Object != NULL) or the world destination position
    FrVector3 DestOffset;     // desired pre-rotated offset
    FrVector3 PosOffset;      // current pre-rotated offset
    FrVector3 WorldPosOffset; // current post-rotated offset

    // Camera's destination quaternion for free cameras
    QUATERNION DestQuat;

    // Camera's object-relative look-at position
    FrVector3 LookOffset;
    FrVector3 OldLookOffset;

    // The object which the camera is looking at, or NULL for static cameras
    OBJECT* Object;

    // Field of view and clipping info
    REAL Lens;
    REAL NearClip;
    REAL ZoomMod;

    REAL Timer;
    REAL Shake;

    // View screen collision
    NEWCOLLPOLY CollPoly;

    // Scale factor to shrink camera pole when object being viewed is not in line of sight
    REAL LosScale;

    FrVector3 CollPos;
    FrVector3 OldCollPos;

    REAL X, Y, Xsize, Ysize;
    long Flag;

    // special fog flags
    long SpecialFog;
    long SpecialFogColor;

    // Misc flags
    bool Collide;
    bool Zoom;
    bool Change;
    bool HasCollided;
    bool HasCollidedWithWall;
    bool LoS;
    bool UnderWater;
    bool bPad;

} CAMERA;

/////////////////////////////////////////////////////////////////////
//
// Camera Collision info
//
/////////////////////////////////////////////////////////////////////

/////////////////////////////////////////////////////////////////////
// Camera node stuff
//
enum CamNodeTypeEnum {
    CAMNODE_MONORAIL,
    CAMNODE_STATIC,
    CAMNODE_WATCHPOINT,

    CAMNODE_NTYPES
};

typedef struct CamNodeStruct {
    long Type;
    long ID;
    long RailType;
    FrVector3 Pos;
    FrVector3 Look;
    REAL ZoomMod;
    long Link;
    VISIMASK VisiMask;
} CAMNODE;

#define CAMERA_MAX_NODES (1024)
#define MAX_CAMNODE_DIST (OGU2GU_LENGTH * 10000.0f)

/////////////////////////////////////////////////////////////////////
// Camera offset data
//

typedef struct CamFollowDataStruct {
    bool Collide;
    FrVector3 PosOffset;
    FrVector3 LookOffset;
} CAMFOLLOWDATA;

typedef struct CamAttachedDataStruct {
    FrVector3 PosOffset;
    bool Forward;
} CAMATTACHEDDATA;

enum { // FollowType
    CAM_FOLLOW_BEHIND,
    CAM_FOLLOW_CLOSE,
    CAM_FOLLOW_LEFT,
    CAM_FOLLOW_RIGHT,
    CAM_FOLLOW_FRONT,
    CAM_FOLLOW_ROTATE,
    CAM_FOLLOW_WATCH,

    CAM_FOLLOW_NTYPES
};

enum { // AttachedType
    CAM_ATTACHED_INCAR,
    CAM_ATTACHED_LEFT,
    CAM_ATTACHED_RIGHT,
    CAM_ATTACHED_REARVIEW,
    CAM_ATTACHED_NTYPES
};

enum { // Rail camera types
    CAM_RAIL_DYNAMIC_MONO,
    CAM_RAIL_STATIC_NEAREST,

    CAM_RAIL_NTYPES
};

enum {
    CAM_RAILTYPE_RANDOM,
    CAM_RAILTYPE_TRACK,
    CAM_RAILTYPE_REVERSE,

    CAM_RAILTYPE_NTYPES
};

// prototypes

extern void (*CameraFunction[])(void);
extern void SetCameraView(FrMatrix3* cammat, FrVector3* campos, REAL shake);
extern void SetViewport(REAL x, REAL y, REAL xsize, REAL ysize, REAL pers);
extern CAMERA* AddCamera(REAL x, REAL y, REAL xsize, REAL ysize, long flag);
extern void RemoveCamera(CAMERA* camera);
extern void InitCameras(void);
extern void SetProjMatrix(REAL n, REAL f, REAL fov);

extern CAMNODE* FindNearestCameraPath(FrVector3* pos, long* nodeNum, long* linkNum);

extern void UpdateCamera(CAMERA* camera);

extern void SetCameraFollow(CAMERA* camera, OBJECT* object, long type);
extern void SetCameraAttached(CAMERA* camera, OBJECT* object, long type);
extern void SetCameraFreedom(CAMERA* camera, OBJECT* object, long unUsed);
extern void SetCameraRail(CAMERA* camera, OBJECT* object, long type);
extern void SetCameraEdit(CAMERA* camera, OBJECT* object, long unUsed);
extern void SetCameraNewFollow(CAMERA* camera, OBJECT* object, long type);
extern void SetCameraSweep(CAMERA* camera, OBJECT* object, long gridIndex, int playerSlot = 0);
// Player-selected driving view: behind, close, incar. Cinematic cameras never write it.
extern long FrPreferredCamera[4];
extern void FrRememberDrivingCamera(const CAMERA* camera, int playerSlot = 0);
extern void FrStartDrivingCamera(CAMERA* camera, OBJECT* object, int playerSlot = 0);
extern void FrSetDrivingCameraView(CAMERA* camera, OBJECT* object, long view);

extern void InitCamPos(CAMERA* camera);

extern void TriggerCamera(struct PlayerStruct* player, long flag, long n, PLANE* planes);
extern void TriggerCameraShorten(struct PlayerStruct* player, long flag, long n, PLANE* planes);

extern void AttachObjectToCamera(OBJECT* obj, CAMERA* cam);
extern void DetachObjectFromCamera(CAMERA* cam);
extern void DetachCamerasFromObject(OBJECT* obj);
extern void CameraWorldColls(CAMERA* camera);

extern long LoadCameraNodes(FILE* fp);

// globals

extern char CameraCount;
extern REAL CameraHomeHeight;
extern FrMatrix3 ViewMatrixScaled, ViewMatrix, ViewCameraMatrix, ViewMatrixScaledMirrorY;
extern FrVector3 ViewTransScaled, ViewTrans, ViewCameraPos;

extern FrVector3 CameraHomePos;
extern REAL MouseXpos, MouseYpos, MouseXrel, MouseYrel;
extern REAL CameraEditXrel, CameraEditYrel, CameraEditZrel;
extern char MouseLeft, MouseRight, MouseLastLeft, MouseLastRight;
extern PLANE CameraPlaneLeft, CameraPlaneRight, CameraPlaneTop, CameraPlaneBottom;
extern CAMERA Camera[];
extern CAMERA* CAM_MainCamera;

extern CAMNODE CAM_CameraNode[CAMERA_MAX_NODES];

extern long CAM_NCameraNodes;
extern long CAM_ValidRailCamNode;
extern D3DRECT ViewportRect;

extern bool gAllowCameraChange;

extern CAMERA* CAM_WeaponCamera;
extern CAMERA* CAM_RearCamera;
extern CAMERA* CAM_OtherCamera;

extern CAMERA* CAM_MainCamera;

extern void SetRandomCameraType(CAMERA* camera, OBJECT* obj);

#endif // FR_CAMERA_CAMERA_H
