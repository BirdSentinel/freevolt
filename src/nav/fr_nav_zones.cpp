//-----------------------------------------------------------------------------
// File: fr_nav_zones.cpp
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "vehicle/fr_vehicle_car.h"
#include "vehicle/fr_vehicle_controls.h"
#include "object/fr_object_registry.h"
#include "race/fr_race_players.h"
#include "system/fr_system_globals.h"
#include "editor/fr_editor_zone.h"
#include "math/fr_math_geometry.h"
#include "nav/fr_nav_zones.h"
#include "nav/fr_nav_nodes.h"
#include "object/fr_object_triggers.h"

// globals

long AiZoneNum, AiZoneNumID;
AIZONE* AiZones;
AIZONE_HEADER* AiZoneHeaders;

///////////////////
// load ai zones //
///////////////////
void LoadAiZones(char* file) {
    long i, j, k;
    FILE* fp;
    FILE_ZONE taz;
    AIZONE zone;
    FrVector3 pos[2];
    int c1, c2;

    // zero mem ptrs

    AiZones = NULL;
    AiZoneHeaders = NULL;
    AiZoneNum = 0;
    AiZoneNumID = 0;

    // open zone file

    fp = fopen(file, "rb");
    if (!fp) {
        return;
    }

    // read zone num

    fread(&AiZoneNum, sizeof(AiZoneNum), 1, fp);
    if (!AiZoneNum) {
        fclose(fp);
        return;
    }

    // alloc ram for zones

    AiZones = (AIZONE*)malloc(sizeof(AIZONE) * AiZoneNum);
    if (!AiZones) {
        fclose(fp);
        DumpMessage(NULL, "Can't alloc memory for AI zones!");
        QuitGame();
        return;
    }

    // load and convert each file zone

    for (i = 0; i < AiZoneNum; i++) {

        // read file zone

        fread(&taz, sizeof(taz), 1, fp);

        // set ID

        AiZones[i].ID = taz.ID;
        AiZones[i].Index = i;

        // set XYZ size
        AiZones[i].Size[0] = TO_LENGTH(taz.Size[0]);
        AiZones[i].Size[1] = TO_LENGTH(taz.Size[1]);
        AiZones[i].Size[2] = TO_LENGTH(taz.Size[2]);
        // AiZones[i].Size[0] = (taz.Size[0]);
        // AiZones[i].Size[1] = (taz.Size[1]);
        // AiZones[i].Size[2] = (taz.Size[2]);

        // save Ccentre pos
        AiZones[i].Pos.v[0] = TO_LENGTH(taz.Pos.v[0]);
        AiZones[i].Pos.v[1] = TO_LENGTH(taz.Pos.v[1]);
        AiZones[i].Pos.v[2] = TO_LENGTH(taz.Pos.v[2]);

        // build 3 planes

        AiZones[i].Plane[0].v[A] = taz.Matrix.m[RX];
        AiZones[i].Plane[0].v[B] = taz.Matrix.m[RY];
        AiZones[i].Plane[0].v[C] = taz.Matrix.m[RZ];
        AiZones[i].Plane[0].v[D] = -DotProduct(&taz.Matrix.mv[R], &taz.Pos);

        AiZones[i].Plane[1].v[A] = taz.Matrix.m[UX];
        AiZones[i].Plane[1].v[B] = taz.Matrix.m[UY];
        AiZones[i].Plane[1].v[C] = taz.Matrix.m[UZ];
        AiZones[i].Plane[1].v[D] = -DotProduct(&taz.Matrix.mv[U], &taz.Pos);

        AiZones[i].Plane[2].v[A] = taz.Matrix.m[LX];
        AiZones[i].Plane[2].v[B] = taz.Matrix.m[LY];
        AiZones[i].Plane[2].v[C] = taz.Matrix.m[LZ];
        AiZones[i].Plane[2].v[D] = -DotProduct(&taz.Matrix.mv[L], &taz.Pos);

        // Create axis aligned bounding box
        AiZones[i].boundsMin.v[0] = LARGEDIST;
        AiZones[i].boundsMin.v[1] = LARGEDIST;
        AiZones[i].boundsMin.v[2] = LARGEDIST;
        AiZones[i].boundsMax.v[0] = -LARGEDIST;
        AiZones[i].boundsMax.v[1] = -LARGEDIST;
        AiZones[i].boundsMax.v[2] = -LARGEDIST;

        for (c1 = 0; c1 < 8; c1++) {
            if (c1 & 1)
                pos[0].v[0] = -AiZones[i].Size[0];
            else
                pos[0].v[0] = AiZones[i].Size[0];

            if (c1 & 2)
                pos[0].v[1] = -AiZones[i].Size[1];
            else
                pos[0].v[1] = AiZones[i].Size[1];

            if (c1 & 4)
                pos[0].v[2] = -AiZones[i].Size[2];
            else
                pos[0].v[2] = AiZones[i].Size[2];

            RotVector(&taz.Matrix, &pos[0], &pos[1]);

            pos[1].v[0] += AiZones[i].Pos.v[0];
            pos[1].v[1] += AiZones[i].Pos.v[1];
            pos[1].v[2] += AiZones[i].Pos.v[2];

            for (c2 = 0; c2 < 3; c2++) {
                if (AiZones[i].boundsMin.v[c2] > pos[1].v[c2])
                    AiZones[i].boundsMin.v[c2] = pos[1].v[c2];
                if (AiZones[i].boundsMax.v[c2] < pos[1].v[c2])
                    AiZones[i].boundsMax.v[c2] = pos[1].v[c2];
            }
        }
    }

    // sort zones

    for (i = AiZoneNum - 1; i; i--)
        for (j = 0; j < i; j++)
            if (AiZones[j].ID > AiZones[j + 1].ID) {
                zone = AiZones[j];
                AiZones[j] = AiZones[j + 1];
                AiZones[j + 1] = zone;
            }

    // set zone ID num

    AiZoneNumID = AiZones[AiZoneNum - 1].ID + 1;

    // alloc memory for zone headers

    AiZoneHeaders = (AIZONE_HEADER*)malloc(sizeof(AIZONE_HEADER) * AiZoneNumID);
    if (!AiZoneHeaders) {
        fclose(fp);
        DumpMessage(NULL, "Can't alloc memory for AI zone headers!");
        QuitGame();
        return;
    }

    // setup zone headers

    for (i = 0; i < AiZoneNumID; i++) {
        j = 0;
        while (AiZones[j].ID != i && j < AiZoneNum)
            j++;
        if (j == AiZoneNum) {
            AiZoneHeaders[i].Zones = AiZones;
            AiZoneHeaders[i].Count = 0;
        } else {
            AiZoneHeaders[i].Zones = &AiZones[j];
            k = 0;
            while ((j < AiZoneNum) && (AiZones[j].ID == i))
                j++, k++;
            AiZoneHeaders[i].Count = k;
        }
    }

    // close file

    fclose(fp);
}

//
// N64 version
//

///////////////////
// free ai zones //
///////////////////

void FreeAiZones(void) {
    free(AiZones);
    free(AiZoneHeaders);

    AiZones = NULL;
    AiZoneHeaders = NULL;
}

////////////////////////////////////////////////////
// update car zone - return TRUE if completed lap //
////////////////////////////////////////////////////

char UpdateCarAiZone(FrPlayer* Player) {
    long i, j, flag, lastzone, nextzone;
    REAL dist;
    AIZONE* zone;
    FrCar* car = &Player->car;

    // quit if no zones

    if (!AiZones)
        return FALSE;

    // Is player in same zone ?
    zone = AiZoneHeaders[Player->driverState.ZoneID].Zones;
    for (i = 0; i < AiZoneHeaders[Player->driverState.ZoneID].Count; i++, zone++) {
        if (AIZ_IsPointInZone(&car->Body->Centre.Pos, zone))
            return TRUE;
    }

    // loop thru all zones with next ID

    nextzone = (Player->driverState.ZoneID + 1) % AiZoneNumID;
    zone = AiZoneHeaders[nextzone].Zones;

    for (i = 0; i < AiZoneHeaders[nextzone].Count; i++, zone++) {

        // test car against next zones

        flag = FALSE;
        for (j = 0; j < 3; j++) {
            dist = PlaneDist(&zone->Plane[j], &car->Body->Centre.Pos);

            if ((dist < -zone->Size[j]) || (dist > zone->Size[j])) {
                flag = TRUE;
                break;
            }
        }

        // entered next zone?

        if (!flag) {

            // yep, update zone ID

            Player->driverState.ZoneID = nextzone;
            return TRUE;
        }
    }

    // loop thru all zones with prev ID

    lastzone = (Player->driverState.ZoneID + AiZoneNumID - 1) % AiZoneNumID;
    zone = AiZoneHeaders[lastzone].Zones;

    for (i = 0; i < AiZoneHeaders[lastzone].Count; i++, zone++) {

        // test car against last zones

        flag = FALSE;
        for (j = 0; j < 3; j++) {

            dist = PlaneDist(&zone->Plane[j], &car->Body->Centre.Pos);
            if (dist < -zone->Size[j] || dist > zone->Size[j]) {
                flag = TRUE;
                break;
            }
        }

        // entered last zone?

        if (!flag) {

            // yep, update zone ID

            Player->driverState.ZoneID = lastzone;
            return TRUE;
        }
    }

    //  return false

    return FALSE;
}

/********************************************************************************
 * AIZ_IsPointInZone()
 *
 * Checks if the specified point is in a zone or not.
 ********************************************************************************/
bool AIZ_IsPointInZone(FrVector3* pPos, AIZONE* pZone) {
    long kk;
    REAL dist;

    // Is point in zone bounds ?
    for (kk = 0; kk < 3; kk++) {
        if (pPos->v[kk] < pZone->boundsMin.v[kk])
            return FALSE;
        if (pPos->v[kk] > pZone->boundsMax.v[kk])
            return FALSE;
    }

    // Is point in zone planes ?
    for (kk = 0; kk < 3; kk++) {
        dist = PlaneDist(&pZone->Plane[kk], pPos);
        if ((dist < -pZone->Size[kk]) || (dist > pZone->Size[kk]))
            return FALSE;
    }

    return TRUE;
}

/********************************************************************************
 * AIZ_IsCarInZoneID()
 *
 * Checks if the specified point is in a zone ID or not.
 ********************************************************************************/
bool AIZ_IsCarInZoneID(FrPlayer* playerPointer, int ID) {
    long jj;
    AIZONE* zone;

    for (jj = 0; jj < AiZoneHeaders[ID].Count; jj++) {
        zone = AiZoneHeaders[ID].Zones + jj;

        if (AIZ_IsPointInZone(&playerPointer->car.Body->Centre.Pos, zone)) {
            playerPointer->driverState.LastValidZone = playerPointer->driverState.CurZone;
            playerPointer->driverState.CurZone = zone->Index;
            playerPointer->driverState.CurZoneID = ID;
            playerPointer->driverState.CurZoneBBox = jj;
            return TRUE;
        }
    }

    return FALSE;
}
