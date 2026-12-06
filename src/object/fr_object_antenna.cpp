//-----------------------------------------------------------------------------
// File: fr_object_antenna.cpp
//
// Desc: Wobbly aerial implementation
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "object/fr_object_antenna.h"
#include "math/fr_math_geometry.h"

/////////////////////////////////////////////////////////////////////
//
// CreateAerial:    create an aerial with the specified number of section
//
/////////////////////////////////////////////////////////////////////
AERIAL* CreateAerial(void) {
    // Allocate space for the aerial structure
    return (AERIAL*)malloc(sizeof(AERIAL));
}

/////////////////////////////////////////////////////////////////////
//
// DestroyAerial: deallocate the space created for the aerial object
//
/////////////////////////////////////////////////////////////////////
void DestroyAerial(AERIAL* aerial) {
    free(aerial);
}

/////////////////////////////////////////////////////////////////////
//
// SetAerialSprings: setup the aerial's springs
//
/////////////////////////////////////////////////////////////////////

void SetAerialSprings(AERIAL* aerial, REAL stiffness, REAL damping, REAL antiGrav) {
    aerial->Stiffness = stiffness;
    aerial->Damping = damping;
    aerial->AntiGrav = antiGrav;
}

/////////////////////////////////////////////////////////////////////
//
// InitCarAerial: initialise the aerial data structure
//
// inputs:
//      car         - the car whose aerial is to be initalised
//      pos         - the initial position of the aerial base
//                      in world coords
//      direction   - the direction in which the aerial points
//      secLength   - the length of the aerial sections
//
//  note:
//      initialises ALL aerial sections (not just the ones used)
/////////////////////////////////////////////////////////////////////

void InitAerial(AERIAL* aerial, FrVector3* direction, REAL secLength, REAL mass, REAL hardness,
                REAL resistance, REAL gravity) {
    int iSec;
    PARTICLE* pSection;

    aerial->Length = secLength;

    CopyVec(direction, &aerial->Direction);

    // Set the mass, hardness and resistance
    for (iSec = 0; iSec < AERIAL_NSECTIONS; iSec++) {
        // Store a pointer to the current section (avoid excessive dereferencing)
        pSection = &aerial->Section[iSec];

        SetParticleMass(pSection, mass);

        pSection->Hardness = hardness;
        pSection->Resistance = resistance;
        pSection->Gravity = gravity;
    }
}
