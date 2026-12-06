//-----------------------------------------------------------------------------
// File: fr_nav_zones.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_NAV_ZONES_H
#define FR_NAV_ZONES_H

#include "vehicle/fr_vehicle_car.h"

// macros

typedef struct {
    long ID, Index;
    FrVector3 Pos;
    REAL Size[3];
    PLANE Plane[3];
    FrVector3 boundsMin, boundsMax;
    //  struct _AINODE_ZONE *ZoneNodes;
    int Count;
    AINODE* FirstNode;
} AIZONE;

typedef struct {
    long Count;
    AIZONE* Zones;
} AIZONE_HEADER;

// prototypes

extern void LoadAiZones(char* file);
extern void FreeAiZones(void);
extern char UpdateCarAiZone(struct PlayerStruct* Player);
extern long FindAiZone(FrVector3* Pos);

bool AIZ_IsPointInZone(FrVector3* pPos, AIZONE* pZone);
bool AIZ_IsCarInZoneID(struct PlayerStruct* playerPointer, int ID);

// globals

extern long AiZoneNum, AiZoneNumID;
extern AIZONE* AiZones;
extern AIZONE_HEADER* AiZoneHeaders;

#endif // FR_NAV_ZONES_H
