//-----------------------------------------------------------------------------
// File: fr_physics_force_fields.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_PHYSICS_FORCE_FIELDS_H
#define FR_PHYSICS_FORCE_FIELDS_H

/////////////////////////////////////////////////////////////////////
//
// Field.h: Force field header file
//
// Fields are allocated from a static linked list of available fields.
// When a field is created, a field from the empty list is transferred
// to the active field list. When a field is deleted, it is moved from
// the active list to the empty list.
//
// The fields apply an impulse to particles. The field impulses must be
// applied before any collision response is calculated.
//
/////////////////////////////////////////////////////////////////////

#define MAX_FIELDS 1024

#define FIELD_PARENT_NONE -1

enum { FIELD_PRIORITY_MAX = 0, FIELD_PRIORITY_MID, FIELD_PRIORITY_MIN };

enum {
    FIELD_ACC,
    FIELD_FORCE,
    FIELD_FORCE_ACC,

};

typedef struct LinearParamsStruct {
    FrVector3 Size;
    FrVector3 Dir;
    REAL Mag;
    REAL Damping;
    long ForceType; // 0 == Acceleration field; 1 == Force field; 2 == Force field unless object very light
} LINEAR_FIELD_PARAMS;

typedef struct LinearTwistParamsStruct {
    FrVector3 Size;
    FrVector3 Dir;
    REAL Mag;
    REAL Damping;
    FrVector3 Torque;
} LINEARTWIST_FIELD_PARAMS;

typedef struct VelocityParamsStruct {
    FrVector3 Size;
    FrVector3 Dir;
    REAL Mag;
} VELOCITY_FIELD_PARAMS;

typedef struct SphericalParamsStruct {
    REAL RadStart, RadEnd;   // Start and end radii squared
    REAL GradStart, GradEnd; // Start and end gradient
} SPHERICAL_FIELD_PARAMS;

typedef struct CylindricalParamsStruct {
    FrVector3 Dir;
    REAL RadStart, RadEnd;   // Start and end radii squared
    REAL GradStart, GradEnd; // Start and end gradient
} CYLINDRICAL_FIELD_PARAMS;

typedef struct OrientationParamsStruct {
    FrVector3 Size;
    FrVector3 Dir;
    REAL Mag;
    REAL Damping;
} ORIENTATION_FIELD_PARAMS;

typedef struct LocalParamsStruct {
    FrVector3 Size;
    FrVector3* DirPtr;
    REAL Mag;
    REAL Damping;
} LOCAL_FIELD_PARAMS;

typedef struct VortexParamsStruct {
    FrVector3 Size;
    FrVector3 Dir;
    REAL Mag;
    REAL RMin;
    REAL RMax;
} VORTEX_FIELD_PARAMS;

typedef struct FieldDataStruct {
    long ObjectID;
    long Priority;
    FrVector3* Pos;
    FrVector3* Vel;
    FrVector3* AngVel;
    FrMatrix3* Mat;
    QUATERNION* Quat;
    REAL Mass;
} FIELD_DATA;

typedef struct ForceFieldStruct {
    long Status;
    long Type;
    long ParentID;
    long Priority;

    FrVector3* PosPtr; // World position of centre of force field
    FrMatrix3* MatPtr; // World matrix of field
    BBOX BBox;         // Local axis-aligned bounding box
    union ForceFieldParamsUnion {
        LINEAR_FIELD_PARAMS LinearParams;
        LINEARTWIST_FIELD_PARAMS LinearTwistParams;
        LOCAL_FIELD_PARAMS LocalParams;
        VELOCITY_FIELD_PARAMS VelocityParams;
        SPHERICAL_FIELD_PARAMS SphericalParams;
        CYLINDRICAL_FIELD_PARAMS CylindricalParams;
        ORIENTATION_FIELD_PARAMS OrientationParams;
        VORTEX_FIELD_PARAMS VortexParams;
    } Params;
    bool (*FieldCollTest)(struct ForceFieldStruct* field,
                          FrVector3* pos); // Check if pos is in field area of effect
    void (*AddFieldImpulse)(struct ForceFieldStruct* field, FIELD_DATA* data, FrVector3* imp,
                            FrVector3* angImp); // Apply impulse to particle or body from field

    struct ForceFieldStruct* Prev;
    struct ForceFieldStruct* Next;

} FORCE_FIELD;

////////////////////////////////////////////////////////////////
//
// Wind specific stuff
//
////////////////////////////////////////////////////////////////

typedef struct WindFieldDataStruct {
    FrVector3 Dir;
    REAL Mag;
    REAL Time;
} WIND_DATA;

#define MAX_WIND_DATA 32
#define MAX_WIND_TIME TO_TIME(Real(30))
#define MIN_WIND_TIME TO_TIME(Real(5))

#define FieldPriorityTest(fieldPriority, objectPriority) ((objectPriority) >= (fieldPriority))

#define FIELD_LINEAR 0
#define FIELD_SPHERICAL 1
#define FIELD_VELOCITY 2
#define FIELD_ORIENTATION 4
#define FIELD_VORTEX 8
#define FIELD_LOCAL 16
#define FIELD_LINEARTWIST 32

/////////////////////////////////////////////////////////////////////
//
// GLOBAL FUNCTIONS
//
/////////////////////////////////////////////////////////////////////

extern void FreeForceFields();
extern void InitFields(void);
extern void RemoveField(FORCE_FIELD* field);
extern FORCE_FIELD* FirstField(void);
extern FORCE_FIELD* NextField(FORCE_FIELD* field);
extern void AllFieldImpulses(FIELD_DATA* data, FrVector3* imp, FrVector3* angImp);

extern FORCE_FIELD* AddLinearField(long parentID, long priority, FrVector3* posPtr, FrMatrix3* matPtr,
                                   BBOX* bBox, FrVector3* size, FrVector3* dir, REAL mag, REAL damping,
                                   long accField);
extern bool LinearFieldCollTest(FORCE_FIELD* field, FrVector3* pos);
extern void LinearFieldImpulse(FORCE_FIELD* field, FIELD_DATA* data, FrVector3* imp, FrVector3* angImp);

extern FORCE_FIELD* AddLinearTwistField(long parentID, long priority, FrVector3* posPtr, FrMatrix3* matPtr,
                                        BBOX* bBox, FrVector3* size, FrVector3* dir, REAL mag,
                                        FrVector3* torque, REAL damping);
extern bool LinearTwistFieldCollTest(FORCE_FIELD* field, FrVector3* pos);
extern void LinearTwistFieldImpulse(FORCE_FIELD* field, FIELD_DATA* data, FrVector3* imp, FrVector3* angImp);

extern FORCE_FIELD* AddLocalField(long parentID, long priority, FrVector3* posPtr, FrMatrix3* matPtr,
                                  BBOX* bBox, FrVector3* size, FrVector3* dir, REAL mag, REAL damping);
extern bool LocalFieldCollTest(FORCE_FIELD* field, FrVector3* pos);
extern void LocalFieldImpulse(FORCE_FIELD* field, FIELD_DATA* data, FrVector3* imp, FrVector3* angImp);

extern FORCE_FIELD* AddVelocityField(long parentID, long priority, FrVector3* posPtr, FrMatrix3* matPtr,
                                     BBOX* bBox, FrVector3* size, FrVector3* dir, REAL mag);
extern bool VelocityFieldCollTest(FORCE_FIELD* field, FrVector3* pos);
extern void VelocityFieldImpulse(FORCE_FIELD* field, FIELD_DATA* data, FrVector3* imp, FrVector3* angImp);

extern FORCE_FIELD* AddSphericalField(long parentID, long priority, FrVector3* posPtr, REAL rStart, REAL rEnd,
                                      REAL gStart, REAL gEnd);
extern bool SphericalFieldCollTest(FORCE_FIELD* field, FrVector3* pos);
extern void SphericalFieldImpulse(FORCE_FIELD* field, FIELD_DATA* data, FrVector3* imp, FrVector3* angImp);

extern FORCE_FIELD* AddCylindricalField(long parentID, long priority, FrVector3* posPtr, FrVector3* dir,
                                        REAL rStart, REAL rEnd, REAL gStart, REAL gEnd);
extern bool CylindricalFieldCollTest(FORCE_FIELD* field, FrVector3* pos);
extern void CylindricalFieldImpulse(FORCE_FIELD* field, FIELD_DATA* data, FrVector3* imp, FrVector3* angImp);

extern FORCE_FIELD* AddVortexField(long parentID, long priority, FrVector3* posPtr, FrMatrix3* matPtr,
                                   BBOX* bBox, FrVector3* size, FrVector3* dir, REAL mag, REAL rMin,
                                   REAL rMax);
extern bool VortexFieldCollTest(FORCE_FIELD* field, FrVector3* pos);
extern void VortexFieldImpulse(FORCE_FIELD* field, FIELD_DATA* data, FrVector3* imp, FrVector3* angImp);

extern FORCE_FIELD* AddOrientationField(long parentID, long priority, FrVector3* posPtr, FrMatrix3* matPtr,
                                        BBOX* bBox, FrVector3* size, FrVector3* dir, REAL mag, REAL damping);
extern bool OrientationFieldCollTest(FORCE_FIELD* field, FrVector3* pos);
extern void OrientationFieldImpulse(FORCE_FIELD* field, FIELD_DATA* data, FrVector3* imp, FrVector3* angImp);

extern void GenerateWindFieldData(FORCE_FIELD* field);
extern void InitWindField();
extern void UpdateWindField();

extern void UpdateGravityField(REAL time, REAL xMag, REAL zMag, REAL xTime, REAL zTime);

/////////////////////////////////////////////////////////////////////
//
// GLOBALS
//
/////////////////////////////////////////////////////////////////////

extern int FLD_NForceFields;
extern REAL FLD_Gravity;
extern BBOX FLD_GlobalBBox;
extern FrVector3 FLD_GlobalSize;
extern FORCE_FIELD* FLD_GravityField;
extern FrVector3 FLD_GravityVector;

extern FORCE_FIELD* FLD_WindField;
extern FrVector3 FLD_WindSize;
extern FrVector3 FLD_WindDir;
extern REAL FLD_WindMag;
extern REAL FLD_WindDamping;

#endif // FR_PHYSICS_FORCE_FIELDS_H
