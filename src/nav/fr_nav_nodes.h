//-----------------------------------------------------------------------------
// File: fr_nav_nodes.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_NAV_NODES_H
#define FR_NAV_NODES_H

//
// Defines and macros
//

#define MAX_AINODES 1024
#define MAX_AINODE_LINKS 2
#define MAX_AINODE_SPEED 100
#define MAX_AINODE_PRIORITY 1

//
// AI Node Types
//
enum {
    AIN_TYPE_RACINGLINE = 0,
    AIN_TYPE_PICKUP,
    AIN_TYPE_STAIRS,
    AIN_TYPE_BUMPY,
    AIN_TYPE_SLOWDOWN_25,
    AIN_TYPE_SOFTSUSPENSION,
    AIN_TYPE_JUMPWALL,
    AIN_TYPE_TITLESCR_SLOWDOWN,
    AIN_TYPE_TURBOLINE,
    AIN_TYPE_LONGPICKUP,
    AIN_TYPE_SHORTCUT,
    AIN_TYPE_LONGCUT,
    AIN_TYPE_BARRELBLOCK,
    AIN_TYPE_OFFTHROTTLE,
    AIN_TYPE_OFFTHROTTLEPETROL,
    AIN_TYPE_WILDERNESS,
    AIN_TYPE_SLOWDOWN_15,
    AIN_TYPE_SLOWDOWN_20,
    AIN_TYPE_SLOWDOWN_30,

    AIN_TYPE_NUM,
};

// AI node Link Flags
enum {
    AIN_LF_WALL_LEFT = 0x01,
    AIN_LF_WALL_RIGHT = 0x02,
};

//
// Typedefs and structures
//

// Used for left & right points of node
typedef struct {
    FrVector3 Pos; // Position on node edge
    long Speed;

} ONE_AINODE;

//
typedef struct _AINODE_LINKINFO {
    FrVector3 forwardVec; // Forward vector
    FrVector3 rightVec;   // Right vector
    REAL dist;
    REAL invDist; // Dist to the link node
    REAL speed;   // Speed rating of this racing line's node turning onto linked nodes
    char dir;     // Direction angle of racing line along x/z plane (0-255 degrees)
    char incline; // Incline angle of slope (0-255)
    char flags;   // Flags
    char pad3;
    REAL boundsMin[2];  // Bounds min
    REAL boundsMax[2];  // Bounds max
    PLANE planeEdge[4]; // THIS IS TEMPORARY !!!!!!!!! USED FOR EDITOR

} AINODE_LINKINFO;

// AI Node
typedef struct _AINODE {
    char Priority, StartNode;
    char CheckNext[MAX_AINODE_LINKS]; // !MT! Caution: If MAX_AINODE_LINKS becomes > 2 then these need to be
                                      // relocated to account for long word alignment
    REAL RacingLine, OvertakingLine;
    REAL FinishDist;
    long RacingLineSpeed, CentreSpeed;
    struct _AINODE* Prev[MAX_AINODE_LINKS];
    struct _AINODE* Next[MAX_AINODE_LINKS];
    ONE_AINODE Node[2];

    long ZoneID, ZoneBBox; // Zone ID, and BBOX of that zone
    FrVector3 Centre;
    REAL trackWidth;      // Width of track at node on left & right sides
    REAL trackWidthL;     // Width of track on left of racing line
    REAL trackWidthR;     // Width of track on right of racing line
    REAL trackHotDist[2]; // 'hot zone' left and right distances to racing line

    struct _AINODE* ZonePrev;
    struct _AINODE* ZoneNext;

    //  AINODE_LINKINFO linkInfo[MAX_AINODE_LINKS];     // Link info
    AINODE_LINKINFO link; // Link info to next node

} AINODE;

typedef struct _AINODE_ZONE {
    long Count;
    AINODE* FirstNode;
} AINODE_ZONE;

//
// External variables
//

extern AINODE* AiNode;
extern AINODE_ZONE* AiNodeZone;
extern short AiNodeNum;
extern short AiLinkNodeNum;
extern long AiStartNode;
extern REAL AiNodeTotalDist;

//
// External function prototypes
//

extern void LoadAiNodes(char* file);
extern void FreeAiNodes(void);
extern void ZoneAiNodes(void);

struct PlayerStruct;

extern AINODE* AIN_NearestNode(struct PlayerStruct* Player, REAL* Dist);
extern AINODE* AIN_GetForwardNode(struct PlayerStruct* Player, REAL MinDist, REAL* Dist);
extern AINODE* AIN_GetForwardNodeInRange(struct PlayerStruct* Player, REAL MaxDist, REAL* Dist);
extern AINODE* AIN_IsPlayerInNodeRecurseN(struct PlayerStruct* playerPointer, AINODE* nodePointer,
                                          long iRoute, REAL* pDist);
extern AINODE* AIN_IsPlayerInNodeRecurseP(struct PlayerStruct* playerPointer, AINODE* nodePointer,
                                          long iRoute, REAL* pDist);

extern REAL CAI_GetAngleToRacingLine(struct PlayerStruct* playerPointer, FrVector3* pFVec, FrVector3* pRVec,
                                     REAL* pSide);
extern AINODE* AIN_FindNodePlayerIsIn(struct PlayerStruct* playerPointer);
extern AINODE* AIN_FindZoneNodePlayerIsIn(struct PlayerStruct* playerPointer);
extern AINODE* AIN_FindNodeAhead(struct PlayerStruct* playerPointer, REAL dist, FrVector3* pPos);
extern AINODE* AIN_FindNodeAheadNoWall(struct PlayerStruct* playerPointer, REAL dist, FrVector3* pPos);

extern int AIN_IsPointInNodeBounds(FrVector3* pPos, AINODE* nodePointer, int iRoute);
extern AINODE* AIN_FindFirstValidNodeIDN(AINODE* nodePointer);
extern AINODE* AIN_FindFirstValidNodeIDP(AINODE* nodePointer);

#endif // FR_NAV_NODES_H
