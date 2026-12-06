//-----------------------------------------------------------------------------
// File: fr_system_profiler.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_SYSTEM_PROFILER_H
#define FR_SYSTEM_PROFILER_H

// globals

extern unsigned long GAME_GAUGE;
extern unsigned long START_TIME;
extern unsigned long FRAMES_ONE_SECOND;
extern unsigned long FRAMES_TOTAL;
extern unsigned long MIN_ONE_SECOND;
extern unsigned long MAX_ONE_SECOND;
extern unsigned long CUR_ONE_SECOND;

// prototypes

extern void SetupGameGaugeDemo(void);
extern void SetupGameGaugeVars(void);
extern void UpdateGameGaugeVars(void);
extern void DrawGameGaugeInfo(void);
extern void OutputGameGaugeData(void);

#endif // FR_SYSTEM_PROFILER_H
