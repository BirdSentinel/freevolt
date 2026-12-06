//-----------------------------------------------------------------------------
// File: fr_nav_nodes.cpp
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h"
#include "nav/fr_nav_nodes.h"
#include "nav/fr_nav_zones.h"
#include "editor/fr_editor_ai.h"
#include "vehicle/fr_vehicle_car.h"
#include "vehicle/fr_vehicle_controls.h"
#include "object/fr_object_registry.h"
#include "input/fr_input_dispatch.h"
#include "race/fr_race_players.h"
#include "object/fr_object_weapons.h"
#include "object/fr_object_factory.h"

// #define AIN_RECURSIVE_SEARCH

//
// Global varaibles
//

short AiNodeNum;
short AiSingleNodeNum;
short AiLinkNodeNum;
AINODE* AiNode;
AINODE_ZONE* AiNodeZone;

//
// Global function declarations
//
void LoadAiNodes(char* file);
void FreeAiNodes(void);

AINODE* AIN_NearestNode(FrPlayer* Player, REAL* Dist);
// AINODE *AIN_GetForwardNode(PLAYER *Player, REAL MinDist, REAL *Dist);

void PostLoadProcessAiNodes(void);

int AIN_IsNodeInsideZones(AINODE* nodePointer, AIZONE** ppZonesInside, int* piZonesInside);

long AiStartNode;
REAL AiNodeTotalDist;

///////////////////
// load ai nodes //
///////////////////
void LoadAiNodes(char* file) {
    long i, j;
    FILE* fp;
    FILE_AINODE fan;
    AINODE* nodePointer;

    // open ai node file

    AiNode = NULL;
    AiNodeNum = 0;
    AiSingleNodeNum = 0;
    AiLinkNodeNum = 0;

    fp = fopen(file, "rb");
    if (!fp)
        return;

    // alloc ram

    if (fread(&AiSingleNodeNum, sizeof(AiSingleNodeNum), 1, fp) != 1 ||
        fread(&AiLinkNodeNum, sizeof(AiLinkNodeNum), 1, fp) != 1 ||
        AiSingleNodeNum <= 0 || AiSingleNodeNum > SHRT_MAX / 2 || AiLinkNodeNum < 0) {
        fclose(fp);
        AiSingleNodeNum = AiLinkNodeNum = 0;
        return;
    }
    // Link counts in custom tracks can be stale. Reserve one split per source
    // node, then count only the splits actually initialized below.
    AiNodeNum = AiSingleNodeNum;

    AiNode = (AINODE*)calloc(AiSingleNodeNum * (AiLinkNodeNum ? 2 : 1), sizeof(AINODE));
    if (!AiNode) {
        fclose(fp);
        AiNodeNum = 0;
        return;
    }

    // loop thru all ai nodes
    nodePointer = AiNode;
    //  for (i = 0; i < AiNodeNum ; i++)
    for (i = 0; i < AiSingleNodeNum; i++) {
        // load one file ai node
        if (fread(&fan, sizeof(fan), 1, fp) != 1) {
            fclose(fp);
            FreeAiNodes();
            AiNodeNum = AiSingleNodeNum = AiLinkNodeNum = 0;
            return;
        }

        // PSX conversion

        // setup ai node
        nodePointer->Node[0].Pos = fan.Node[1].Pos;
        nodePointer->Node[0].Speed = fan.Node[1].Speed;
        nodePointer->Node[1].Pos = fan.Node[0].Pos;
        nodePointer->Node[1].Speed = fan.Node[0].Speed;
        nodePointer->Priority = fan.Priority;
        nodePointer->StartNode = fan.StartNode;
        nodePointer->RacingLine = fan.RacingLine;
        nodePointer->RacingLineSpeed = fan.RacingLineSpeed;
        nodePointer->CentreSpeed = fan.CentreSpeed;
        nodePointer->FinishDist = fan.FinishDist;
        nodePointer->OvertakingLine = fan.OvertakingLine;
        nodePointer->link.flags = fan.flags[0];
        //      pNode->linkInfo[0].flags    = fan.flags[0];
        //      pNode->linkInfo[1].flags    = fan.flags[1];

        nodePointer->Centre.v[X] = nodePointer->Node[0].Pos.v[X] +
                                   MulScalar((nodePointer->Node[1].Pos.v[X] - nodePointer->Node[0].Pos.v[X]),
                                             nodePointer->RacingLine);
        nodePointer->Centre.v[Y] = nodePointer->Node[0].Pos.v[Y] +
                                   MulScalar((nodePointer->Node[1].Pos.v[Y] - nodePointer->Node[0].Pos.v[Y]),
                                             nodePointer->RacingLine);
        nodePointer->Centre.v[Z] = nodePointer->Node[0].Pos.v[Z] +
                                   MulScalar((nodePointer->Node[1].Pos.v[Z] - nodePointer->Node[0].Pos.v[Z]),
                                             nodePointer->RacingLine);

        for (j = 0; j < MAX_AINODE_LINKS; j++) {
            if (fan.Prev[j] >= 0 && fan.Prev[j] < AiSingleNodeNum)
                nodePointer->Prev[j] = AiNode + fan.Prev[j];
            else
                nodePointer->Prev[j] = NULL;

            if (fan.Next[j] >= 0 && fan.Next[j] < AiSingleNodeNum)
                nodePointer->Next[j] = AiNode + fan.Next[j];
            else
                nodePointer->Next[j] = NULL;
        }

        //      printf( "%2d : %d %d %d\n", i, pNode->Centre.v[0], pNode->Centre.v[1], pNode->Centre.v[2] );

        if (nodePointer->Next[1])
            nodePointer->ZoneID = -1;
        else
            nodePointer->ZoneID = LONG_MAX;

        nodePointer++;
    }

    // load start node

    AiStartNode = 0;
    fread(&AiStartNode, sizeof(AiStartNode), 1, fp);
    if (AiStartNode < 0 || AiStartNode >= AiSingleNodeNum)
        AiStartNode = 0;

    // load total dist

    AiNodeTotalDist = 0;
    fread(&AiNodeTotalDist, sizeof(AiNodeTotalDist), 1, fp);

    // close ai node file

    fclose(fp);

    // Post Process
    PostLoadProcessAiNodes();
}

///////////////////
// free ai nodes //
///////////////////

void FreeAiNodes(void) {
    free(AiNode);
    free(AiNodeZone);

    AiNode = NULL;
    AiNodeZone = NULL;
}

/********************************************************************************
 * SetupNewMethodLinkNodes()
 ********************************************************************************/
void SetupNewMethodLinkNodes(void) {
    AINODE *nodePointer, *pNodeNew;
    int i;
    int cLink;

    // Is this the new format ?
    if (!AiLinkNodeNum)
        return;

    // Re-organize nodes
    nodePointer = AiNode;
    pNodeNew = AiNode + AiSingleNodeNum;
    for (i = 0; i < AiSingleNodeNum; i++, nodePointer++) {
        // Does this node have a double link ?
        if ((nodePointer->ZoneID == -1) && (nodePointer->Next[1])) {
            nodePointer->ZoneID = LONG_MAX;
            *pNodeNew = *nodePointer;

            pNodeNew->Next[0] = nodePointer->Next[1];
            pNodeNew->Next[1] = nodePointer->Next[1] = NULL;

            for (cLink = 0; cLink < MAX_AINODE_LINKS; cLink++) {
                if (pNodeNew->Next[0]->Prev[cLink] == nodePointer)
                    pNodeNew->Next[0]->Prev[cLink] = pNodeNew;

                // Setup links from previous node
                if ((nodePointer->Prev[cLink]) && (nodePointer->Prev[cLink]->Next[0] == nodePointer)) {
                    Assert(!nodePointer->Prev[cLink]->Next[1]);
                    nodePointer->Prev[cLink]->Next[1] = pNodeNew;
                    nodePointer->Prev[cLink]->ZoneID = LONG_MAX;
                }
            }

            pNodeNew->Priority = pNodeNew->Next[0]->Priority;
            if (nodePointer->Next[0])
                nodePointer->Priority = nodePointer->Next[0]->Priority;

            // Move to next new node
            pNodeNew++;
        }
    }
    AiNodeNum = short(pNodeNew - AiNode);
    AiLinkNodeNum = AiNodeNum - AiSingleNodeNum;
}

/********************************************************************************
 * PostLoadProcessAiNodes()
 ********************************************************************************/
void PostLoadProcessAiNodes(void) {
    AINODE* nodePointer;
    AINODE* pNodeN;
    FrVector3 rVec, uVec, tVec;
    REAL dist[2];
    int i, j, cNode;
    int convexFlag = 0;

    // Setup link nodes - New method
    SetupNewMethodLinkNodes();

    // Create node linkinfo data
    nodePointer = AiNode;
    for (i = 0; i < AiNodeNum; i++, nodePointer++) {
        // Set default overtaking line

        //      for (j = 0 ; j < MAX_AINODE_LINKS ; j++)
        j = 0;
        {
            if (pNodeN = nodePointer->Next[j]) {
                // Setup node bounds
                nodePointer->link.boundsMin[X] = FLT_MAX;
                nodePointer->link.boundsMin[Y] = FLT_MAX;
                nodePointer->link.boundsMax[X] = -FLT_MAX;
                nodePointer->link.boundsMax[Y] = -FLT_MAX;

                for (cNode = 0; cNode < 2; cNode++) {
                    if (nodePointer->link.boundsMin[X] > nodePointer->Node[cNode].Pos.v[X])
                        nodePointer->link.boundsMin[X] = nodePointer->Node[cNode].Pos.v[X];
                    if (nodePointer->link.boundsMax[X] < nodePointer->Node[cNode].Pos.v[X])
                        nodePointer->link.boundsMax[X] = nodePointer->Node[cNode].Pos.v[X];

                    if (nodePointer->link.boundsMin[Y] > nodePointer->Node[cNode].Pos.v[Z])
                        nodePointer->link.boundsMin[Y] = nodePointer->Node[cNode].Pos.v[Z];
                    if (nodePointer->link.boundsMax[Y] < nodePointer->Node[cNode].Pos.v[Z])
                        nodePointer->link.boundsMax[Y] = nodePointer->Node[cNode].Pos.v[Z];

                    if (nodePointer->link.boundsMin[X] > pNodeN->Node[cNode].Pos.v[X])
                        nodePointer->link.boundsMin[X] = pNodeN->Node[cNode].Pos.v[X];
                    if (nodePointer->link.boundsMax[X] < pNodeN->Node[cNode].Pos.v[X])
                        nodePointer->link.boundsMax[X] = pNodeN->Node[cNode].Pos.v[X];

                    if (nodePointer->link.boundsMin[Y] > pNodeN->Node[cNode].Pos.v[Z])
                        nodePointer->link.boundsMin[Y] = pNodeN->Node[cNode].Pos.v[Z];
                    if (nodePointer->link.boundsMax[Y] < pNodeN->Node[cNode].Pos.v[Z])
                        nodePointer->link.boundsMax[Y] = pNodeN->Node[cNode].Pos.v[Z];
                }

                // Calc. forward vector & distance to next node
                VecMinusVec(&pNodeN->Centre, &nodePointer->Centre, &nodePointer->link.forwardVec);
                nodePointer->link.dist = VecLen(&nodePointer->link.forwardVec);

                nodePointer->link.invDist = DivScalar(Real(1), nodePointer->link.dist);

                nodePointer->link.forwardVec.v[Y] = 0;
                NormalizeVector(&nodePointer->link.forwardVec);

                // Calc. right vector
                VecMinusVec(&nodePointer->Node[1].Pos, &nodePointer->Node[0].Pos, &rVec);
                NormalizeVector(&rVec);

                VecCrossVec(&nodePointer->link.forwardVec, &rVec, &uVec);
                NormalizeVector(&uVec);
                VecCrossVec(&uVec, &nodePointer->link.forwardVec, &nodePointer->link.rightVec);
                NormalizeVector(&nodePointer->link.rightVec);

                //              pNode->linkInfo[j].rightVec.v[X] = pNode->Node[1].Pos.v[X] -
                //              pNode->Node[0].Pos.v[X]; pNode->linkInfo[j].rightVec.v[Y] =
                //              pNode->Node[1].Pos.v[Y] - pNode->Node[0].Pos.v[Y];
                //              pNode->linkInfo[j].rightVec.v[Z] = pNode->Node[1].Pos.v[Z] -
                //              pNode->Node[0].Pos.v[Z]; NormalizeVector(&pNode->linkInfo[j].rightVec);

                // Create plane equations for left/right edges of node box
                uVec.v[X] = nodePointer->Node[0].Pos.v[X];
                uVec.v[Y] = nodePointer->Node[0].Pos.v[Y] - Real(64);
                uVec.v[Z] = nodePointer->Node[0].Pos.v[Z];
                ///             BuildPlane(&pNode->Node[0].Pos, &uVec, &pNodeN->Node[0].Pos,
                ///             &pNode->Node[0].plane);
                //              BuildPlane(&pNode->Node[0].Pos, &pNodeN->Node[0].Pos, &uVec,
                //              &pNode->Node[0].plane);
                BuildPlane(&nodePointer->Node[0].Pos, &pNodeN->Node[0].Pos, &uVec,
                           &nodePointer->link.planeEdge[0]);

                uVec.v[X] = nodePointer->Node[1].Pos.v[X];
                uVec.v[Y] = nodePointer->Node[1].Pos.v[Y] - Real(64);
                uVec.v[Z] = nodePointer->Node[1].Pos.v[Z];
                //              BuildPlane(&pNode->Node[1].Pos, &uVec, &pNodeN->Node[1].Pos,
                //              &pNode->Node[1].plane);
                BuildPlane(&nodePointer->Node[1].Pos, &uVec, &pNodeN->Node[1].Pos,
                           &nodePointer->link.planeEdge[1]);
            } else {
                nodePointer->link.dist = Real(0);
            }

            // Calc. width of track at node
            VecMinusVec(&nodePointer->Node[1].Pos, &nodePointer->Node[0].Pos, &tVec);
            nodePointer->trackWidth = VecLen(&tVec);
            nodePointer->trackWidthL = MulScalar(nodePointer->trackWidth, nodePointer->RacingLine);
            nodePointer->trackWidthR = nodePointer->trackWidth - nodePointer->trackWidthL;

            nodePointer->trackHotDist[1] = MulScalar(Real(0.25), nodePointer->trackWidth);
            nodePointer->trackHotDist[0] = -nodePointer->trackHotDist[1];

            dist[0] = -nodePointer->trackWidthL + TO_LENGTH(Real(200));
            if (dist[0] > Real(0.0))
                dist[0] = Real(0.0);
            dist[1] = nodePointer->trackWidthR - TO_LENGTH(Real(200));
            if (dist[1] < Real(0.0))
                dist[1] = Real(0.0);

            if (nodePointer->trackHotDist[0] < dist[0])
                nodePointer->trackHotDist[0] = dist[0];
            if (nodePointer->trackHotDist[1] > dist[1])
                nodePointer->trackHotDist[1] = dist[1];
        }
    }

    // Search for Jank nodes
    nodePointer = AiNode;
    for (i = 0; i < AiNodeNum; i++, nodePointer++) {
        REAL d[4];
        int s[4];
        int sum;

        if (pNodeN = nodePointer->Next[0]) {
            d[0] = VecDotPlane(&nodePointer->Node[0].Pos, &nodePointer->link.planeEdge[1]);
            d[1] = VecDotPlane(&pNodeN->Node[0].Pos, &nodePointer->link.planeEdge[1]);
            d[2] = VecDotPlane(&nodePointer->Node[1].Pos, &nodePointer->link.planeEdge[0]);
            d[3] = VecDotPlane(&pNodeN->Node[1].Pos, &nodePointer->link.planeEdge[0]);
            s[0] = Sign(d[0]);
            s[1] = Sign(d[1]);
            s[2] = Sign(d[2]);
            s[3] = Sign(d[3]);
            sum = s[0] + s[1] + s[2] + s[3];
        }
    }
}

/********************************************************************************
 * ZoneAiNodes()
 *
 * zone up ai node
 ********************************************************************************/
#define PSX_ZONE_SHIFT 2

void ZoneAiNodes(void) {
    AINODE *nodePointer, *pNodeN, *pNodeP;
    AIZONE* pZone;
    AIZONE* pZonesInside[10];
    int iZonesInside[10];
    int cZonesInside;
    int cNode, cZone;

    // Quit if no zones or nodes
    if ((!AiZones) || (!AiNode))
        return;

    // Find which zones the node is in
    for (nodePointer = AiNode, cNode = 0; cNode < AiNodeNum; cNode++, nodePointer++) {
        nodePointer->ZoneID = LONG_MAX;

        for (cZone = 0; cZone < MAX_AINODE_LINKS; cZone++)
            nodePointer->CheckNext[cZone] = FALSE;

        cZonesInside = AIN_IsNodeInsideZones(nodePointer, pZonesInside, iZonesInside);

        // If the node was only in one zone, it is valid
        if (cZonesInside == 1) {
            nodePointer->ZoneID = iZonesInside[0];
        }
    }

    // Setup nodes that are inside multiple zones
    for (nodePointer = AiNode, cNode = 0; cNode < AiNodeNum; cNode++, nodePointer++) {
        if (nodePointer->ZoneID == LONG_MAX) {
            //          pNode->CheckNext[0] = TRUE;

            pNodeN = AIN_FindFirstValidNodeIDN(nodePointer);
            pNodeP = AIN_FindFirstValidNodeIDP(nodePointer);

            if (pNodeN && pNodeP) {
                cZonesInside = AIN_IsNodeInsideZones(nodePointer, pZonesInside, iZonesInside);

                for (cZone = 0; cZone < cZonesInside; cZone++) {
                    if ((iZonesInside[cZone] >= pNodeP->ZoneID) && (iZonesInside[cZone] <= pNodeN->ZoneID)) {
                        if ((nodePointer->ZoneID == LONG_MAX) || (nodePointer->ZoneID < iZonesInside[cZone]))
                            nodePointer->ZoneID = iZonesInside[cZone];
                    }
                }
            }
        }

        if (nodePointer->ZoneID == LONG_MAX) {
            for (cZone = 0; cZone < cZonesInside; cZone++) {
                if (nodePointer->ZoneID > iZonesInside[cZone])
                    nodePointer->ZoneID = iZonesInside[cZone];
            }
        }
    }

    // Setup nodes CheckNext vars

    // Setup zone headers
    for (pZone = AiZones, cZone = 0; cZone < AiZoneNum; cZone++, pZone++) {
        pZone->Count = 0;
        pZone->FirstNode = NULL;

        pNodeP = NULL;
        for (nodePointer = AiNode, cNode = 0; cNode < AiNodeNum; cNode++, nodePointer++) {
            if (nodePointer->ZoneID == cZone) {
                if (!pZone->FirstNode)
                    pZone->FirstNode = nodePointer;

                if (pNodeP)
                    pNodeP->ZoneNext = nodePointer;

                nodePointer->ZonePrev = pNodeP;
                nodePointer->ZoneNext = NULL;

                pNodeP = nodePointer;

                pZone->Count++;
            }
        }
    }

    // Check nodes are valid
}

/********************************************************************************
 * AIN_IsNodeInsideZones
 ********************************************************************************/
int AIN_IsNodeInsideZones(AINODE* nodePointer, AIZONE** ppZonesInside, int* piZonesInside) {
    AIZONE* pZone;
    int cZonesInside;
    int cZone, cPlane;
    REAL dist;

    cZonesInside = 0;

    for (pZone = AiZones, cZone = 0; cZone < AiZoneNum; cZone++, pZone++) {
        // Check if node is inside the zones bounds
        for (cPlane = 0; cPlane < 3; cPlane++) {
            dist = PlaneDist(&pZone->Plane[cPlane], &nodePointer->Centre);
            if ((dist < -pZone->Size[cPlane]) || (dist > pZone->Size[cPlane]))
                break;
        }

        // Is the node inside the zone ?
        if (cPlane == 3) {
            ppZonesInside[cZonesInside] = pZone;
            piZonesInside[cZonesInside] = cZone;
            cZonesInside++;
        }
    }

    return cZonesInside;
}

/********************************************************************************
 * AIN_FindFirstValidNodeIDN
 ********************************************************************************/
AINODE* AIN_FindFirstValidNodeIDN(AINODE* nodePointer) {
    AINODE* pNodeFound;
    int i;

    // #ifdef AIN_RECURSIVE_SEARCH

    // Is node's zone ID valid
    if (nodePointer->ZoneID != LONG_MAX)
        return nodePointer;

    // Check link ?
    for (i = 0; i < MAX_AINODE_LINKS; i++) {
        if (nodePointer->Next[i]) {
            if (pNodeFound = AIN_FindFirstValidNodeIDN(nodePointer->Next[i]))
                return pNodeFound;
        }
    }

    // None found
    return NULL;
}

/********************************************************************************
 * AIN_FindFirstValidNodeIDP
 ********************************************************************************/
AINODE* AIN_FindFirstValidNodeIDP(AINODE* nodePointer) {
    AINODE* pNodeFound;
    int i;

    // #ifdef AIN_RECURSIVE_SEARCH

    // Is node's zone ID valid
    if (nodePointer->ZoneID != LONG_MAX)
        return nodePointer;

    // Check link ?
    for (i = 0; i < MAX_AINODE_LINKS; i++) {
        if (nodePointer->Prev[i]) {
            if (pNodeFound = AIN_FindFirstValidNodeIDP(nodePointer->Prev[i]))
                return pNodeFound;
        }
    }

    // None found
    return NULL;
}

//--------------------------------------------------------------------------------------------------------------------------
// AIN_NearestNode
//
// Locates the nearest node to the specified car, biased to the x and z plane, with nearest y.
// The car's grid position is established and all of the nodes in that grid location are scanned against the
// car centre
//  to find the nearest.
//

//--------------------------------------------------------------------------------------------------------------------------

//
// AIN_GetForwardNode
//
// Returns node "in front of" the specified car's current position at a distance greater than MinDist
//

/********************************************************************************
 * AINODE *AIN_GetForwardNodeInRange(PLAYER *Player, REAL MaxDist, REAL *Dist)
 ********************************************************************************/
AINODE* AIN_GetForwardNodeInRange(FrPlayer* Player, REAL MaxDist, REAL* Dist) {
    AINODE* nodePointer;
    AINODE* pNodeN;
    REAL maxDist2; // Max distance squared

    // Is the car out of nodes ?
    if (!(nodePointer = Player->driverState.pCurNode)) {
        // Is the last valid node valid ?
        if (!(nodePointer = Player->driverState.pLastValidNode))
            return NULL;

        MaxDist += MaxDist + MaxDist; // Extend search distance
    }

    maxDist2 = MaxDist;
    if (pNodeN =
            AIN_IsPlayerInNodeRecurseN(Player, nodePointer, Player->driverState.iRouteCurNode, &maxDist2))
        return pNodeN;

    maxDist2 = MaxDist;
    if (pNodeN =
            AIN_IsPlayerInNodeRecurseP(Player, nodePointer, Player->driverState.iRouteCurNode, &maxDist2))
        return pNodeN;

    return NULL;
}

/********************************************************************************
 *
 ********************************************************************************/

/////////////////////////////
// Track Next Nodes
AINODE* AIN_IsPlayerInNodeRecurseN(FrPlayer* playerPointer, AINODE* nodePointer, long iRoute, REAL* pDist) {
    while (nodePointer && (*pDist > Real(0))) {
        // Is point in node ?
        iRoute = CAI_ChooseNodeRoute(playerPointer, nodePointer);
        if (AIN_IsPointInNodeBounds(&playerPointer->car.Body->Centre.Pos, nodePointer, iRoute))
            return nodePointer;

        // Is point in link node route #1 ?
        iRoute = CAI_ChooseNodeRoute(playerPointer, nodePointer);

        *pDist -= nodePointer->link.dist;
        if (nodePointer->Next[iRoute])
            nodePointer = nodePointer->Next[iRoute];
        else
            nodePointer = nodePointer->Next[!iRoute];
    }

    // Not in these nodes
    return NULL;
}

/////////////////////////////
// Track Previous Nodes
AINODE* AIN_IsPlayerInNodeRecurseP(FrPlayer* playerPointer, AINODE* nodePointer, long iRoute, REAL* pDist) {
    // #ifndef _PSX

    // Continue searching ?
    while (nodePointer && (*pDist > Real(0))) {
        // Is point in node ?
        if (AIN_IsPointInNodeBounds(&playerPointer->car.Body->Centre.Pos, nodePointer, iRoute))
            return nodePointer;

        // Is point in link node route #1 ?
        if (nodePointer->Prev[iRoute]) {
            nodePointer = nodePointer->Prev[iRoute];
            *pDist -= nodePointer->link.dist;
        } else if (nodePointer->Prev[!iRoute]) {
            nodePointer = nodePointer->Prev[!iRoute];
            *pDist -= nodePointer->link.dist;
        } else
            return NULL;
    }

    // Not in these nodes
    return NULL;
}

/********************************************************************************
 * AINODE *AIN_FindNodeAhead(PLAYER *pPlayer, int iRoute, REAL dist)
 ********************************************************************************/
AINODE* AIN_FindNodeAhead(FrPlayer* playerPointer, REAL dist, FrVector3* pPos) {
    AINODE *nodePointer, *pNodeN, *pNodeS;
    int iRoute, iRouteN, iRouteP;
    FrVector3 center[2];
    REAL a, b, t;

    iRoute = playerPointer->driverState.iRouteCurNode;

    // Get current node
    if (!(nodePointer = playerPointer->driverState.pCurNode)) {
        // Get last valid node
        if (!(nodePointer = playerPointer->driverState.pLastValidNode)) {
            CopyVec(&playerPointer->car.Body->Centre.Pos, pPos);
            return NULL;
        }
    } else {
        dist += playerPointer->driverState.distAlongNode;
    }

    pNodeS = nodePointer;
    iRouteN = iRoute;
    while (1) {
        iRouteP = CAI_ChooseNodeRoute(playerPointer, nodePointer);
        Assert(nodePointer->Next[iRouteP] != NULL); // Shouldn't need this !!!

        iRouteN = iRouteP;
        dist -= nodePointer->link.dist;
        if (dist < ZERO)
            break;

        // GAZZA NEW
        //      if (pNode->Next[iRouteN]->link.flags & (AIN_LF_WALL_LEFT | AIN_LF_WALL_RIGHT))
        //          break;

        nodePointer = nodePointer->Next[iRouteN];
    }

    // Setup position
    pNodeN = nodePointer->Next[iRouteN];

    //  a = pPlayer->CarAI.curRacingLine;
    //  b = pPlayer->CarAI.curRacingLine;
    a = nodePointer->RacingLine + MulScalar(nodePointer->OvertakingLine - nodePointer->RacingLine,
                                            playerPointer->driverState.curRacingLine);
    b = pNodeN->RacingLine +
        MulScalar(pNodeN->OvertakingLine - pNodeN->RacingLine, playerPointer->driverState.curRacingLine);

    dist += nodePointer->link.dist;
    if (nodePointer->link.dist != 0)
        t = DivScalar(dist, nodePointer->link.dist);
    else
        t = dist;

    InterpVec(&nodePointer->Node[0].Pos, &nodePointer->Node[1].Pos, a, &center[0]);
    InterpVec(&pNodeN->Node[0].Pos, &pNodeN->Node[1].Pos, b, &center[1]);
    InterpVec(&center[0], &center[1], t, pPos);

    // Return found node
    return nodePointer;
}

/********************************************************************************
 * AINODE *AIN_FindNodeAheadNoWall(PLAYER *pPlayer, int iRoute, REAL dist)
 ********************************************************************************/

/********************************************************************************
 * AIN_GetAngleToRacingLine(PLAYER *pPlayer)
 *
 * Calculates the angle from the car to the racing line.
 *
 * Inputs:
 *   pPlayer     Player structure
 *   pDir        Location to store racing direction.
 *
 * Outputs:
 *   Return      1-Cos of the angle of the car's direction to racing line ((-65536 to 65536) neg = left of
 *racing line) pDir         1 = Car facing in the direction of the racing line 0 = Car facing about 90 degress
 *to the racing line -1 = Car facing in the opposite direction of the racing line
 *
 ********************************************************************************/
REAL CAI_GetAngleToRacingLine(FrPlayer* playerPointer, FrVector3* pFVec, FrVector3* pRVec, REAL* pSide) {
    AINODE* pNodeAhead;
    REAL angle;
    FrVector3 tVec, destPos;
    FrPlayer* pPlayer2;
    //  REAL            dist;
    REAL nodeEdgeDist;

    // Has the CPU player got a putty bomb ?
    if ((playerPointer->type == PLAYER_CPU) && (playerPointer->car.IsBomb))
    //      if ((pPlayer->PickupType == PICKUP_PUTTYBOMB))
    {
        pPlayer2 = NULL;
        //      if ((pPlayer->CarAI.pNearestCarBehind) && (pPlayer->CarAI.distNearestCarBehind <
        //      TO_LENGTH(Real(200*3))))
        //          pPlayer2 = pPlayer->CarAI.pNearestCarBehind;
        //      else
        if ((playerPointer->driverState.pNearestCarInFront) &&
            (playerPointer->driverState.distNearestCarInFront < TO_LENGTH(Real(200 * 3))))
            pPlayer2 = playerPointer->driverState.pNearestCarInFront;

        //          if ((pPlayer->CarAI.pNearestCarInFront) && (pPlayer->CarAI.distNearestCarInFront <
        //          TO_LENGTH(Real(200*10))))
        //              pPlayer2 = pPlayer->CarAI.pNearestCarInFront;

        if (pPlayer2) {
            // Set destination position to the target car's position
            CopyVec(&pPlayer2->car.Body->Centre.Pos, &playerPointer->driverState.destPos);

            // Set forward vector
            pFVec->v[Y] = 0;
            pFVec->v[X] = playerPointer->driverState.destPos.v[X] - playerPointer->car.Body->Centre.Pos.v[X];
            pFVec->v[Z] = playerPointer->driverState.destPos.v[Z] - playerPointer->car.Body->Centre.Pos.v[Z];
            NormalizeVec(pFVec);

            // Set right vector
            pRVec->v[X] = pFVec->v[Z];
            pRVec->v[Y] = 0;
            pRVec->v[Z] = -pFVec->v[X];

            // Get cosine of angle between car's forward vector & racing line right vector
            *pSide = VecDotVec(pRVec, &playerPointer->driverState.forwardVec);

            // Get cosine of angle between car's forward vector & racing line forward vector
            return (abs(VecDotVec(pFVec, &playerPointer->driverState.forwardVec)));
        }
    }

    // Get vector to destination
    if (playerPointer->driverState.AIState != CAI_S_RACE)
        playerPointer->driverState.lookAheadDist = TO_LENGTH(Real(200 * 1));
    else if (playerPointer->driverState.pCurNode)
        playerPointer->driverState.lookAheadDist =
            TO_LENGTH(Real(200 * 3)) + MulScalar(playerPointer->driverState.speedCur, Real(0.1));
    else
        playerPointer->driverState.lookAheadDist = TO_LENGTH(Real(200 * 10));

    if (!(playerPointer->driverState.pDestNode = pNodeAhead =
              AIN_FindNodeAhead(playerPointer, playerPointer->driverState.lookAheadDist,
                                &playerPointer->driverState.destPos))) {
        *pSide = 0;
        return ONE;
    }

    // Set forward vector
    pFVec->v[Y] = 0;
    pFVec->v[X] = playerPointer->driverState.destPos.v[X] - playerPointer->car.Body->Centre.Pos.v[X];
    pFVec->v[Z] = playerPointer->driverState.destPos.v[Z] - playerPointer->car.Body->Centre.Pos.v[Z];
    NormalizeVec(pFVec);

    // Set right vector
    pRVec->v[X] = pFVec->v[Z];
    pRVec->v[Y] = 0;
    pRVec->v[Z] = -pFVec->v[X];
    //  tVec.v[X] = Real(0);
    //  tVec.v[Y] = Real(-1);
    //  tVec.v[Z] = Real(0);
    //  VecCrossVec(pFVec, &tVec, pRVec);   // *** Should probably do a special case as I know which elements
    //  are zero !!! NormalizeVec(pRVec);

#ifdef OLD_AI_VERSION

    // Get cosine of angle between car's forward vector & racing line right vector
    *pSide = VecDotVec(pRVec, &playerPointer->driverState.forwardVec);

    // Get cosine of angle between car's forward vector & racing line forward vector
    angle = VecDotVec(pFVec, &playerPointer->driverState.forwardVec);

#else

    // Calc. distance to plane edges.
    playerPointer->driverState.dstNodeEdgeDist[0] =
        VecDotPlane(&playerPointer->driverState.destPos, &pNodeAhead->link.planeEdge[0]);
    playerPointer->driverState.dstNodeEdgeDist[1] =
        VecDotPlane(&playerPointer->driverState.destPos, &pNodeAhead->link.planeEdge[1]);
    if (playerPointer->driverState.dstNodeEdgeDist[0] < playerPointer->driverState.dstNodeEdgeDist[1])
        nodeEdgeDist = playerPointer->driverState.dstNodeEdgeDist[0];
    else
        nodeEdgeDist = playerPointer->driverState.dstNodeEdgeDist[1];
    nodeEdgeDist = abs(nodeEdgeDist - playerPointer->driverState.biasEdge);
    if (nodeEdgeDist > playerPointer->driverState.biasMaxSize)
        nodeEdgeDist = playerPointer->driverState.biasMaxSize;

    // Get cosine of angle between car's forward vector & racing line right vector
    tVec.v[Y] = 0;
    tVec.v[X] =
        MulScalar(playerPointer->driverState.lookAheadDist, playerPointer->driverState.forwardVec.v[X]) +
        playerPointer->car.Body->Centre.Pos.v[X];
    tVec.v[Z] =
        MulScalar(playerPointer->driverState.lookAheadDist, playerPointer->driverState.forwardVec.v[Z]) +
        playerPointer->car.Body->Centre.Pos.v[Z];
    tVec.v[X] -= playerPointer->driverState.destPos.v[X];
    tVec.v[Z] -= playerPointer->driverState.destPos.v[Z];

    *pSide = VecDotVec(pRVec, &tVec);

    if ((*pSide < -playerPointer->driverState.biasSize) || (*pSide > playerPointer->driverState.biasSize)) {
        playerPointer->driverState.biasSize += MulScalar(TimeStep, playerPointer->driverState.biasExpandRate);
        if (playerPointer->driverState.biasSize > nodeEdgeDist)
            playerPointer->driverState.biasSize = nodeEdgeDist;

        if (*pSide > playerPointer->driverState.biasSize) {
            destPos.v[X] = playerPointer->driverState.destPos.v[X] +
                           MulScalar(playerPointer->driverState.biasSize, pRVec->v[X]);
            destPos.v[Z] = playerPointer->driverState.destPos.v[Z] +
                           MulScalar(playerPointer->driverState.biasSize, pRVec->v[Z]);
        } else {
            destPos.v[X] = playerPointer->driverState.destPos.v[X] -
                           MulScalar(playerPointer->driverState.biasSize, pRVec->v[X]);
            destPos.v[Z] = playerPointer->driverState.destPos.v[Z] -
                           MulScalar(playerPointer->driverState.biasSize, pRVec->v[Z]);
        }

        pFVec->v[Y] = 0;
        pFVec->v[X] = playerPointer->driverState.destPos.v[X] - playerPointer->car.Body->Centre.Pos.v[X];
        pFVec->v[Z] = playerPointer->driverState.destPos.v[Z] - playerPointer->car.Body->Centre.Pos.v[Z];
        NormalizeVec(pFVec);

        pRVec->v[X] = pFVec->v[Z];
        pRVec->v[Y] = 0;
        pRVec->v[Z] = -pFVec->v[X];

        // Get cosine of angle between car's forward vector & racing line forward vector
        angle = VecDotVec(pFVec, &playerPointer->driverState.forwardVec);
    } else {
        playerPointer->driverState.biasSize -= MulScalar(TimeStep, playerPointer->driverState.biasShrinkRate);
        if (playerPointer->driverState.biasSize < TO_LENGTH(Real(50)))
            playerPointer->driverState.biasSize = TO_LENGTH(Real(50));

        // Get cosine of angle between car's forward vector & racing line forward vector
        //      angle = Real(0.990);//ONE;

        angle = MulScalar(VecDotVec(pFVec, &playerPointer->driverState.forwardVec), Real(1.5));
    }
#endif
    if (angle < -ONE)
        angle = -ONE;
    else if (angle > ONE)
        angle = ONE;

    return angle;
}

/********************************************************************************
 * AINODE *AIN_FindNodePlayerIsIn(PLAYER *pPlayer)
 *
 * Finds which node the player is in.  This function assumes that the player is
 * inside a valid Zone & checks the nodes inside it.
 ********************************************************************************/
AINODE* AIN_FindNodePlayerIsIn(FrPlayer* playerPointer) {
    // PC Stunt Arena has no racing nodes. Do not dereference its empty zone chain.
    if (!AiNode || AiNodeNum <= 0)
        return NULL;

    AIZONE* pZone;
    AINODE* nodePointer;
    int i;

    if (playerPointer->driverState.ZoneID >= 0) {
        if (pZone = &AiZones[playerPointer->driverState.ZoneID]) {
            nodePointer = pZone->FirstNode;
            for (i = 0; i < pZone->Count; i++, nodePointer = nodePointer->ZoneNext) {
                if (AIN_IsPointInNodeBounds(&playerPointer->car.Body->Centre.Pos, nodePointer, -1))
                    return nodePointer;
            }
        }
    }

    return NULL;
}

/********************************************************************************
 * AINODE *AIN_FindNodePlayerIsIn(PLAYER *pPlayer)
 *
 * Finds which node the player is in.  This function checks the ZoneID (0,1,-1)
 ********************************************************************************/
AINODE* AIN_FindZoneNodePlayerIsIn(FrPlayer* playerPointer) {
    if (!AiNode || AiNodeNum <= 0)
        return NULL;
    AIZONE* pZone;
    AINODE* nodePointer;
    int i, j;
    int cZone, iZone;
    static int zoneOffset[] = {0, 1, -1};

    if (playerPointer->driverState.ZoneID >= 0) {
        for (cZone = 0; cZone < 3; cZone++) {
            iZone = playerPointer->driverState.ZoneID + zoneOffset[cZone];
            Wrap(iZone, 0, AiZoneNumID);

            pZone = AiZoneHeaders[iZone].Zones;
            for (j = 0; j < AiZoneHeaders[iZone].Count; j++, pZone++) {
                nodePointer = pZone->FirstNode;
                for (i = 0; i < pZone->Count; i++, nodePointer = nodePointer->ZoneNext) {
                    if (AIN_IsPointInNodeBounds(&playerPointer->car.Body->Centre.Pos, nodePointer, -1))
                        return nodePointer;
                }
            }
        }
    }

    return NULL;
}

/********************************************************************************
 * int AIN_IsPointInNodeBounds(VEC *pPos, AINODE *pNode)
 *
 * Return Value:
 *   0 = Not in node bounds.
 *   1 = In Left link bounds
 *   2 = In Right link bounds
 *   3 = In Left AND Right link bounds
 ********************************************************************************/
int AIN_IsPointInNodeBounds(FrVector3* pPos, AINODE* nodePointer, int iRoute) {
    AINODE* pNodeN;
    FrVector3* pV[4];
    //  int     cLink,
    int cV, cVP, cHits;
    int x, y, z;
    REAL midX;
    REAL dist[4];
    int side[4];

    pV[2] = &nodePointer->Node[1].Pos;
    pV[3] = &nodePointer->Node[0].Pos;
    // for (cLink = 0; cLink < MAX_AINODE_LINKS; cLink++)
    {
        //      if ((pNodeN = pNode->Next[cLink]) && ((iRoute == cLink) || (iRoute == -1)))
        if (pNodeN = nodePointer->Next[0]) {
            // Is the point outside the nodes bounds ?
            if ((pPos->v[X] >= nodePointer->link.boundsMin[X]) &&
                (pPos->v[X] <= nodePointer->link.boundsMax[X]) &&
                (pPos->v[Z] >= nodePointer->link.boundsMin[Y]) &&
                (pPos->v[Z] <= nodePointer->link.boundsMax[Y])) {
                // Check if point is inside polygon
                pV[0] = &pNodeN->Node[0].Pos;
                pV[1] = &pNodeN->Node[1].Pos;
                x = X;
                y = Z;
                z = Y;

                for (cV = 0; cV < 4; cV++) {
                    dist[cV] = pV[cV]->v[y] - pPos->v[y];
                    if (dist[cV] < 0)
                        side[cV] = -1;
                    else
                        side[cV] = 1;
                }

                cHits = 0;
                for (cVP = 3, cV = 0; cV < 4; cVP = cV, cV++) {
                    // Is point within y limit of line ?
                    if (side[cV] != side[cVP]) {
                        // Is point to the left of both line points ?
                        if ((pPos->v[x] < pV[cV]->v[x]) && (pPos->v[x] < pV[cVP]->v[x])) {
                            cHits++;
                        } else if ((pPos->v[x] < pV[cV]->v[x]) || (pPos->v[x] < pV[cVP]->v[x])) {
                            //                      midX = pV[cV]->v[x] + ( ((pPos->v[y] - pV[cV]->v[y]) *
                            //                      (pV[cVP]->v[x] - pV[cV]->v[x])) /
                            //                                                                             (pV[cVP]->v[y]
                            //                                                                             -
                            //                                                                             pV[cV]->v[y])
                            //                                                                             );
                            midX = pV[cV]->v[x] + DivScalar(MulScalar(pPos->v[y] - pV[cV]->v[y],
                                                                      pV[cVP]->v[x] - pV[cV]->v[x]),
                                                            pV[cVP]->v[y] - pV[cV]->v[y]);
                            if (pPos->v[x] < midX)
                                cHits++;
                        }
                    }
                }

                // Odd number of hits means point is inside the quad
                if (cHits & 1) {
                    return 1; //(cLink+1);
                }
            }
        }
    }

    return 0;
}
