//-----------------------------------------------------------------------------
// File: fr_render_particles.h
//
// Desc: Describes the state and physics controlling a point-mass particle
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_RENDER_PARTICLES_H
#define FR_RENDER_PARTICLES_H

typedef struct ParticleStruct {
    REAL Mass, InvMass;
    FrVector3 OldPos;  // previous world position
    FrVector3 Pos;     // current world position
    FrVector3 Vel;     // velocity
    FrVector3 Acc;     // acceleration
    FrVector3 Impulse; // net impulse

    QUATERNION Quat; // Current orientation quaternion
    // QUATERNION    OldQuat;        // previous quaternion

    FrMatrix3 WMatrix;    // current orientation matrix
    FrMatrix3 OldWMatrix; // previous orientation matrix

    REAL Hardness;   // coefficient of restitution
    REAL Resistance; // "air" resistance
    REAL Grip;
    REAL StaticFriction;
    REAL KineticFriction;
    REAL Gravity;
    REAL Boost;

    FrVector3 Shift; // Used to make sure objects aren't intersecting at end of frame

    // Stuff to remove jitter
    FrVector3 LastVel;
    //  bool    IsJitteringx;       // Whether body is jittering
    //  bool    IsJitteringy;       // Whether body is jittering
    //  bool    IsJitteringz;       // Whether body is jittering
    //  bool    IsJittering;        // Whether body is jittering
    //  int     JitterCount;        // Number of times the object has "jittered"
    //  int     JitterCountMax;     // Max number of jitters allowed
    //  int     JitterFrames;       // Number of frames between last and next jitter
    //  int     JitterFramesMax;    // Max number of frames between jitters for it to count as a jitter

} PARTICLE;

extern void SetParticleMass(PARTICLE* particle, REAL newMass);
extern void ApplyParticleImpulse(PARTICLE* particle, FrVector3* impulse);
extern void UpdateParticle(PARTICLE* particle, REAL dt);
extern void ParticleWorldColls(PARTICLE* particle);

#endif // FR_RENDER_PARTICLES_H
