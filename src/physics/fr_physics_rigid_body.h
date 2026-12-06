//-----------------------------------------------------------------------------
// File: fr_physics_rigid_body.h
//
// Desc: Describe the physics of a solid 3D object.
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_PHYSICS_RIGID_BODY_H
#define FR_PHYSICS_RIGID_BODY_H

#include "math/fr_math_geometry.h"
#include "render/fr_render_particles.h"
#include "physics/fr_physics_collision.h"

#define SMALL_ANGVEL TO_ANGVEL(Real(0.000001))

#define REMOVE_JITTER FALSE

#define CLOSE_BODY_COLL TO_LENGTH(Real(15.0f))
#define CLOSE_BODY_COLL_DOT Real(0.1f)

#define BODY_COLL_CONVEX 0x0
#define BODY_COLL_SPHERE 0x1
#define BODY_COLL_POLY 0x2

#define MAX_SPARKS_PER_BODY 10
#define MAX_SMOKES_PER_BODY 2

#define MAX_SCRAPE_TIME Real(0.05f)

#define MIN_KNOCK_VEL TO_VEL(Real(300))

struct BodyCollInfoStruct;

typedef struct NewBodyStruct {
    PARTICLE Centre; // centre of mass properties

    FrMatrix3 BodyInertia;    // Mass Matrix                  (note: could be made into a vector
    FrMatrix3 BodyInvInertia; // Inverse Mass Matrix                      since it is diagonal)

    FrMatrix3 WorldInvInertia; // Inverse inertia matrix in world frame

    FrVector3 AngVel;     // Angular velocity
    FrVector3 AngAcc;     // Angular acceleration
    FrVector3 AngImpulse; // Angular Impulse

    REAL DefaultAngRes;
    REAL AngResMod;
    REAL AngResistance;

    COLLSKIN CollSkin; // Collision skin: array of convex polytopes

    // Stuff to remove jitter
#if REMOVE_JITTER
    FrVector3 LastAngVel; // Angular Impulse from last frame
    bool IsJittering;     // Whether body is jittering
    int JitterCount;      // Number of times the object has "jittered"
    int JitterCountMax;   // Max number of jitters allowed
    int JitterFrames;     // Number of frames between last and next jitter
    int JitterFramesMax;  // Max number of frames between jitters for it to count as a jitter
#endif

    // Info on the number of cantact points this frame
    COLLINFO_BODY* BodyCollHead; // Contact point list head
    int NBodyColls;              // Number of body contact points

    int NWorldContacts;
    int NOtherContacts;
    REAL NoContactTime;

    bool Stacked; // Whether this body currently forms part of a stack

    bool AllowSparks;    // Whether this body sparks against hard materials or not
    long ScrapeMaterial; // The type of material the car is scraping against (or MATERIAL_NONE)
    REAL LastScrapeTime; // Time between scrapes

    REAL NoMoveTime; // Time that body has not moved for

    bool Banged;
    REAL BangMag;
    PLANE BangPlane;

    FrVector3 FrontPointVel; // Velocity at front point of car
    FrVector3 RearPointVel;  // Velocity at rear point of car
    REAL FrontPointVelDotRight;
    REAL RearPointVelDotRight;

} NEWBODY;

/////////////////////////////////////////////////////////////////////
//
// Defined functions
//

// void ApplyBodyAngImpulse(NEWBODY *body, VEC *angImpulse)
#define ApplyBodyAngImpulse(body, angImpulse)                                                                \
    {                                                                                                        \
        VecPlusEqVec(&(body)->AngImpulse, (angImpulse));                                                     \
    }

// void CalcAngImpulse(VEC *impulse, VEC *pos, VEC *angImp)
#define CalcAngImpulse(impulse, pos, angImp)                                                                 \
    {                                                                                                        \
        VecCrossVec((pos), (impulse), (angImp));                                                             \
    }

#define SetBodyConvex(body) ((body)->CollSkin.CollType = BODY_COLL_CONVEX)
#define IsBodyConvex(body) ((body)->CollSkin.CollType == BODY_COLL_CONVEX)
#define SetBodySphere(body) ((body)->CollSkin.CollType = BODY_COLL_SPHERE)
#define IsBodySphere(body) ((body)->CollSkin.CollType == BODY_COLL_SPHERE)
#define SetBodyPoly(body) ((body)->CollSkin.CollType = BODY_COLL_POLY)
#define IsBodyPoly(body) ((body)->CollSkin.CollType == BODY_COLL_POLY)

#define BodyAllowsSparks(body) ((body)->AllowSparks)

/////////////////////////////////////////////////////////////////////
//
// Function prototypes
//

extern void ApplyBodyImpulse(NEWBODY* body, FrVector3* impulse, FrVector3* impulsePos);
extern void UpdateBody(NEWBODY* body, REAL dt);
extern void BodyPointVel(NEWBODY* body, FrVector3* dR, FrVector3* vel);

extern void InitBodyDefault(NEWBODY* body);
extern void SetBodyPos(NEWBODY* body, FrVector3* pos, FrMatrix3* mat);
extern void SetBodyInertia(NEWBODY* body, FrMatrix3* inertia);
extern void BuildCuboidInertia(REAL mass, REAL xDim, REAL yDim, REAL zDim, FrVector3* mat);
extern void MoveInertiaAxis(FrMatrix3* inIn, REAL mass, REAL dx, REAL dy, REAL dz, FrMatrix3* inOut);
extern void GetFrameInertia(FrMatrix3* bodyInvInertia, FrMatrix3* transform, FrMatrix3* worldInvInertia);
extern REAL BodyKE(NEWBODY* body);

extern void BuildOneBodyColMat(NEWBODY* body, FrVector3* colPos, FrVector3* colPos2, FrMatrix3* colMat);
extern void BuildTwoBodyColMat(NEWBODY* body1, NEWBODY* body2, FrVector3* colPos1, FrVector3* relPos1,
                               FrVector3* colPos2, FrVector3* relPos2, FrMatrix3* colMat);

extern REAL OneBodyZeroFrictionImpulse(NEWBODY* body, FrVector3* pos, FrVector3* normal, REAL deltaVel);
extern REAL TwoBodyZeroFrictionImpulse(NEWBODY* body1, NEWBODY* body2, FrVector3* pos1, FrVector3* pos2,
                                       FrVector3* normal, REAL deltaVel);

extern void SetBodyBBoxes(NEWBODY* body);

extern void DetectBodyWorldColls(NEWBODY* body);
extern int DetectBodyBodyColls(NEWBODY* body1, NEWBODY* body2);
extern void DetectBodyPolyColls(NEWBODY* body, NEWCOLLPOLY* collPoly);
extern int DetectConvexHullPolyColls(NEWBODY* body, NEWCOLLPOLY* collPoly);
extern int DetectHullHullColls(NEWBODY* body1, NEWBODY* body2);
extern void DetectSpherePolyColls(NEWBODY* body, NEWCOLLPOLY* collPoly);
extern int DetectSphereSphereColls(NEWBODY* body1, NEWBODY* body2);
extern int DetectSphereHullColls(NEWBODY* body1, NEWBODY* body2);
extern void PreProcessBodyColls(NEWBODY* body);
extern void ProcessBodyColls3(NEWBODY* body);
extern void PostProcessBodyColls(NEWBODY* body);
extern void AddBodyFriction(NEWBODY* body, FrVector3* impulse, COLLINFO_BODY* collInfo);
extern void BodyTurboBoost(NEWBODY* body);

extern void SetupMassiveBody();

extern void RemoveBodyColl(NEWBODY* body, COLLINFO_BODY* collInfo);
extern COLLINFO_BODY* AddBodyColl(NEWBODY* body, COLLINFO_BODY* newHead);

/////////////////////////////////////////////////////////////////////
//
// Externed globals
//

extern REAL BDY_Tolerance;
extern NEWBODY BDY_MassiveBody;

#endif // FR_PHYSICS_RIGID_BODY_H
