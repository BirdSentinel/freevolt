//-----------------------------------------------------------------------------
// File: fr_render_visibility.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_RENDER_VISIBILITY_H
#define FR_RENDER_VISIBILITY_H

#include "render/fr_render_world.h"

// macros

#define VISIBOX_MAX 1024
#define VISIBOX_MAX_ID 64

#define VISIBOX_CAMERA 1
#define VISIBOX_CUBE 2

enum {
    VISI_AXIS_XY,
    VISI_AXIS_XZ,
    VISI_AXIS_ZY,
    VISI_AXIS_X,
    VISI_AXIS_Y,
    VISI_AXIS_Z,
};

typedef struct {
    char Flag, ID, pad[2];
    float xmin, xmax;
    float ymin, ymax;
    float zmin, zmax;
} VISIBOX;

typedef struct {
    VISIMASK Mask;
    long ID;
    float xmin, xmax;
    float ymin, ymax;
    float zmin, zmax;
} PERM_VISIBOX;

typedef struct {
    long Count;
    PERM_VISIBOX* VisiBoxes;
} PERM_VISIBOX_HEADER;

// prototypes

extern void LoadVisiBoxes(char* file);
extern void SaveVisiBoxes(char* file);
extern void EditVisiBoxes(void);
extern void DisplayVisiBoxInfo(VISIBOX* visibox);
extern void DisplayCamVisiMask(void);
extern void DrawVisiBoxes(void);
extern VISIBOX* AllocVisiBox(void);
extern void FreeVisiBox(VISIBOX* visibox);

extern void InitVisiBoxes(void);
extern void SetPermVisiBoxes(void);
extern VISIMASK SetObjectVisiMask(BOUNDING_BOX* box);
extern char TestObjectVisiboxes(BOUNDING_BOX* box);
extern void SetCameraVisiMask(FrVector3* pos);

// globals

extern VISIMASK CamVisiMask;
extern long CubeVisiBoxCount, VisiPerPoly;
extern VISIBOX* CurrentVisiBox;

extern PERM_VISIBOX CubeVisiBox[VISIBOX_MAX];

#endif // FR_RENDER_VISIBILITY_H
