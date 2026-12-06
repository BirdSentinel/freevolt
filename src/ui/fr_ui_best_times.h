//-----------------------------------------------------------------------------
// File: fr_ui_best_times.h
//
// Desc: Public UI Data Declarations
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_BEST_TIMES_H
#define FR_UI_BEST_TIMES_H

//-----------------------------------------------------------------------------
// The BestTimes state engine
//-----------------------------------------------------------------------------
class CBestTimesStateEngine : public CUIStateEngine {
  public:
    virtual HRESULT Process();
    virtual WCHAR* DebugGetName() {
        return L"BestTimes";
    }
};

extern CBestTimesStateEngine g_BestTimesStateEngine;

#endif //  FR_UI_BEST_TIMES_H
