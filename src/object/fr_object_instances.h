//-----------------------------------------------------------------------------
// File: fr_object_instances.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_OBJECT_INSTANCES_H
#define FR_OBJECT_INSTANCES_H

#include "math/fr_math_geometry.h"
#include "render/fr_render_models.h"

// macros

#define MAX_INSTANCES 1024 // Extended custom-track capacity.
#define MAX_INSTANCE_MODELS 1024

#define MAX_INSTANCE_FILENAME 9
#define MAX_INSTANCE_LOD 5

#define INSTANCE_ENV 1
#define INSTANCE_HIDE 2
#define INSTANCE_NO_MIRROR 4
#define INSTANCE_NO_FILE_LIGHTS 8
#define INSTANCE_SET_MODEL_RGB 16
#define INSTANCE_NO_OBJECT_COLLISION 32
#define INSTANCE_NO_CAMERA_COLLISION 64

enum {
    INSTANCE_AXIS_XY,
    INSTANCE_AXIS_XZ,
    INSTANCE_AXIS_ZY,
    INSTANCE_AXIS_X,
    INSTANCE_AXIS_Y,
    INSTANCE_AXIS_Z,
};

typedef struct {
    unsigned char Model, Priority, Flag, FrigMirrors;
    char r, g, b, pad2;
    unsigned long EnvRGB, MirrorFlag;
    float LodBias, MirrorHeight;
    VISIMASK VisiMask;
    FrVector3 WorldPos;
    FrMatrix3 WorldMatrix;
    POLY_RGB* rgb[MAX_INSTANCE_LOD];

    BOUNDING_BOX Box;
    NEWCOLLPOLY* CollPoly; // Pointer to first collision poly in world coll poly list
    COLLCOUNT NCollPolys;  // Number of collisions polys
} INSTANCE;

typedef struct {
    char Name[MAX_INSTANCE_FILENAME];
    char r, g, b;
    unsigned long EnvRGB;
    unsigned char Priority, Flag, pad[2];
    float LodBias;
    FrVector3 WorldPos;
    FrMatrix3 WorldMatrix;
} FILE_INSTANCE;

typedef struct {
    long Count;
    char Name[MAX_INSTANCE_FILENAME];
    MODEL Models[MAX_INSTANCE_LOD];
    NEWCOLLPOLY* CollPoly;
    COLLCOUNT NCollPolys;
} INSTANCE_MODELS;

// prototypes

extern void LoadInstances(char* file);
extern void SaveInstances(char* file);
extern void EditInstances(void);
extern void DrawInstances(void);
extern void DisplayInstanceInfo(INSTANCE* inst);
extern INSTANCE* AllocInstance(void);
extern void FreeInstance(INSTANCE* inst);
extern void LoadInstanceModels(void);
extern void FreeInstanceModels(void);
extern void FreeInstanceRGBs(void);
extern void FreeOneInstanceRGB(INSTANCE* inst);
extern void AllocOneInstanceRGB(INSTANCE* inst);
extern void SetInstanceBoundingBoxes(INSTANCE* inst);
extern void BuildInstanceCollPolys();

// globals

extern long InstanceNum;
extern INSTANCE* CurrentInstance;
extern INSTANCE Instances[];
extern long InstanceModelNum;
extern INSTANCE_MODELS* InstanceModels;

#endif // FR_OBJECT_INSTANCES_H
