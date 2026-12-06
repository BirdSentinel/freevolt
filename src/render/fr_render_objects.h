//-----------------------------------------------------------------------------
// File: fr_render_objects.h
//
// Desc: Header file for drawing objects like the car, wheels, and aerial.
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_RENDER_OBJECTS_H
#define FR_RENDER_OBJECTS_H

#include "vehicle/fr_vehicle_controls.h"
#include "object/fr_object_registry.h"
#include "race/fr_race_players.h"
#include "render/fr_render_pipeline.h"

// macros

enum {
    SPHERE_OUT,
    SPHERE_CLIP,
    SPHERE_IN,
};

typedef struct {
    REAL Left, Right, Front, Back, Height;
    REAL tu, tv, twidth, theight;
} CAR_SHADOW_TABLE;

// prototypes

extern long TestSphereToFrustum(FrVector3* pos, float rad, float* z);
extern void BuildAllCarWorldMatrices(void);
extern void BuildCarMatricesNew(FrCar* car);
extern void DrawAllCars(void);
extern void DrawAllGhostCars(void);
extern void DrawCar(FrPlayer* player);
extern void DrawCarGhost(FrPlayer* player);
extern void DrawAllCarShadows(void);
extern void DrawSkidMarks();
extern void BuildAerialSectionMatrix(AERIALSECTION* section);
extern void DrawCarAerial2(AERIAL* aerial, MODEL* secModel, MODEL* topModel, short flag);
// extern void DrawCarAerial2(CAR *car, short flag);
extern void DrawCarBoundingBoxes(FrCar* car);
extern void DrawObjects(void);
extern void RenderObject(OBJECT* obj);
extern bool RenderObjectModel(FrMatrix3* mat, FrVector3* pos, MODEL* model, long envrgb, REAL envoffx,
                              REAL envoffy, REAL envscale, struct renderflags renderflag, long scaled);
extern void RenderPlanet(OBJECT* obj);
extern void RenderSun(OBJECT* obj);
extern void RenderPlane(OBJECT* obj);
extern void RenderCopter(OBJECT* obj);
extern void RenderDragon(OBJECT* obj);
extern void RenderTrolley(OBJECT* obj);
extern void DrawGridCollPolys(COLLGRID* grid);
extern void RenderTrain(OBJECT* obj);
extern void RenderStrobe(OBJECT* obj);
extern void DrawAllPickups();
extern void RenderStar(OBJECT* obj);
extern void RenderFox(OBJECT* obj);
extern void RenderDissolveModel(OBJECT* obj);
extern void RenderLaser(OBJECT* obj);
extern void RenderSplash(OBJECT* obj);
extern void RenderSpeedup(OBJECT* obj);
extern void RenderClouds(OBJECT* obj);
extern void RenderNameWheel(OBJECT* obj);
extern void RenderSprinkler(OBJECT* obj);
extern void RenderClock(OBJECT* obj);
extern void DrawCup(OBJECT* obj);
extern void DrawDemoLogo(REAL alphaMod, int posIndex);
extern void DrawDemoMessage();
extern void DrawReplayMessage();
extern void DrawSmallScreen(OBJECT* obj);
extern void RenderLantern(OBJECT* obj);
extern void RenderSkybox(void);
extern void RenderSlider(OBJECT* obj);
extern void RenderRain(OBJECT* obj);
extern void RenderLightning(OBJECT* obj);
extern void RenderShipLight(OBJECT* obj);
extern void RenderWaterBox(OBJECT* obj);
extern void RenderUnderWaterPoly(void);
extern void RenderRipple(OBJECT* obj);
extern void RenderStream(OBJECT* obj);
extern void RenderDolphin(OBJECT* obj);

extern void MotionBlurInit(void);
extern void MotionBlurAdd(FrVector3* pP0, FrVector3* pP1, FrVector3* pP2, FrVector3* pP3, long rgb1,
                          long rgb2);
extern void MotionBlurRender(void);
extern void RenderFlag(OBJECT* obj);

// globals

extern FACING_POLY SunFacingPoly, DragonFireFacingPoly;

#endif // FR_RENDER_OBJECTS_H
