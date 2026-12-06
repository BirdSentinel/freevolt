//-----------------------------------------------------------------------------
// File: fr_object_antenna.h
//
// Desc: Describe the motion and state of a wobbly aerial
//
//       An aerial is divided into up to ARIAL_MAX_SECTIONS stright sections
//       which are attached to the previous section.
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_OBJECT_ANTENNA_H
#define FR_OBJECT_ANTENNA_H

#include "render/fr_render_particles.h"

#define AERIAL_NSECTIONS 3   // Odd number > 2
#define AERIAL_LASTSECTION 2 // AERIAL_NSECTIONS - 1
#define AERIAL_SKIP 1        // (AERIAL_NSECTIONS - 1) / 2
#define AERIAL_START 1       // always = AERIAL_SKIP

#define AERIAL_NTOTSECTIONS 5            // Total number of sections to draw
#define AERIAL_UNITLEN Real(1.0f / 4.0f) // 1.0 / (AERIAL_NTOTSECTIONS - 1)

typedef PARTICLE AERIALSECTION;

typedef struct {
    // VEC BasePos;              // Position of aerial base relative to car CoM
    FrVector3 Direction;
    REAL Length;                             // Length of each aerial section in world coords
    REAL Stiffness;                          // Stiffness of the linear spring connecting nodes
    REAL Damping;                            // Damping of the linear spring
    REAL AntiGrav;                           // "gravity" which keeps aerial straight
    AERIALSECTION Section[AERIAL_NSECTIONS]; // array of aerial sections
    FrVector3 thisPos[AERIAL_NTOTSECTIONS];
    FrVector3 lastPos[AERIAL_NTOTSECTIONS];
    bool visibleLast;

    FrVector3 WorldDirection;
} AERIAL;

// prototypes

extern AERIAL* CreateAerial();
extern void DestroyAerial(AERIAL* aerial);
extern void SetAerialSprings(AERIAL* aerial, REAL stiffness, REAL damping, REAL antiGrav);
extern void InitAerial(AERIAL* aerial, FrVector3* direction, REAL secLength, REAL mass, REAL hardness,
                       REAL resistance, REAL gravity);

// globals

#endif // FR_OBJECT_ANTENNA_H
