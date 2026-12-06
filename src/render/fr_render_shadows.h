//-----------------------------------------------------------------------------
// File: fr_render_shadows.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_RENDER_SHADOWS_H
#define FR_RENDER_SHADOWS_H

// macros

typedef struct {
    FrVector3 Pos;
    float tu, tv;
} SHADOW_VERT;

// prototypes

extern void DrawShadow(FrVector3* p0, FrVector3* p1, FrVector3* p2, FrVector3* p3, REAL tu, REAL tv,
                       REAL twidth, REAL theight, long rgb, REAL yoff, REAL maxy, long semi, long tpage,
                       BOUNDING_BOX* box);
extern void ClipShadowEdge(SHADOW_VERT* sv0, SHADOW_VERT* sv1, float mul, SHADOW_VERT* svout);

#endif // FR_RENDER_SHADOWS_H
