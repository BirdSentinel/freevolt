//-----------------------------------------------------------------------------
// File: fr_system_timing.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_SYSTEM_TIMING_H
#define FR_SYSTEM_TIMING_H

#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h"
#include "level/fr_level_loader.h"

// timer shift

// The RDTSC value is shifted right by this many bits before
// it is returned / used.  Since the engine CPU has 733,333,333 cycles/sec,
// shifting the value by N bits means we go from a timer resolution of
// 1/733,333,333 sec to a resolution of (2^N)/733,333,333 sec.
//
// #define TIMER_SHIFT 6
#define TIMER_SHIFT                                                                                          \
    10 //$HACK: temporary solution to avoid roll-over.  Better solution is to (a) shift by more bits and end
       // game if rollover is going to occur, or (b) use a larger value that will never rollover for like 5
       // years or more.
       // do problems occur when the *race* or the *machine* has been running long enough to overflow this
       // value?  Depends on whether they account for rollover in their timing code.
//$END_MODIFICATIONS

// macros

#define FIXED_TIME_STEP FALSE

#define PHYSICSTIMESTEP (8) // milliseconds

#define MAX_LAP_TIME MAKE_TIME(30, 0, 0)

#define MAKE_TIME(_m, _s, _t) ((_m) * 60000 + (_s) * 1000 + (_t))

#define TIME2MS(_t) ((unsigned long)((__int64)(_t) * 1000 / TimerFreq))

#define MS2TIME(_t) ((unsigned long)((__int64)(_t) * TimerFreq / 1000))

#define BEST_TIMES_EXT "Times"

#define COUNTDOWN_START (1000 * 5)

#define BOMBTAG_MAX_TIME (1000 * 60 * 2)

// prototypes

extern unsigned long CurrentTimer(void);
extern void InitCountDown(void);
extern void InitCountDownNone(void);
extern void InitCountDownDelta(unsigned long deltaTime);
extern void UpdateTimeStep(void);
extern void UpdateRaceTimers(void);
extern void LoadTrackTimes(long level, long mirrored, long reversed);
extern void SaveTrackTimes();
extern void CheckForBestLap(FrCar* car);
extern void CheckForBestRace(FrCar* car);
extern void InitTrackRecords();

// globals

extern unsigned long TimerLast, TimerCurrent, RealTimerDiff, TimerDiff, TimerFreq, TotalRaceTime,
    TotalRacePhysicsTime, TotalRaceStartTime, CountdownTime, CountdownEndTime, LastCountdownTime;
extern REAL TimerSlowDownPercentage;
extern unsigned long OverlapTime;

extern RECORD_ENTRY TrackRecords;

#define GetTimeStep() TimeStep

#endif // FR_SYSTEM_TIMING_H
