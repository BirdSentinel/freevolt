//-----------------------------------------------------------------------------
// File: fr_nav_progress_nodes.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_NAV_PROGRESS_NODES_H
#define FR_NAV_PROGRESS_NODES_H

#include "race/fr_race_players.h"

// macros / structures

#define POSNODE_MAX 1024
#define POSNODE_MAX_LINKS 4

typedef struct {
    FrVector3 Pos;
    REAL Dist;
    long Prev[POSNODE_MAX_LINKS];
    long Next[POSNODE_MAX_LINKS];
} FILE_POSNODE;

typedef struct _POSNODE {
    FrVector3 Pos;
    REAL Dist;
    struct _POSNODE* Prev[POSNODE_MAX_LINKS];
    struct _POSNODE* Next[POSNODE_MAX_LINKS];
} POSNODE;

// prototypes

extern void LoadPosNodes(char* file);
extern void FreePosNodes(void);
extern long UpdateCarFinishDist(FrPlayer* player, unsigned long* timedelta);

// globals

extern long PosNodeNum, PosStartNode;
extern POSNODE* PosNode;
extern REAL PosTotalDist;

#endif // FR_NAV_PROGRESS_NODES_H
