//-----------------------------------------------------------------------------
// File: fr_ui_race_overview.h
//
// Desc: Public UI Data Declarations
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_RACE_OVERVIEW_H
#define FR_UI_RACE_OVERVIEW_H

extern MENU Menu_Overview;

//-----------------------------------------------------------------------------
// The RaceOverview state engine
//-----------------------------------------------------------------------------
class CRaceOverviewStateEngine : public CUIStateEngine {
  public:
    virtual HRESULT Process();
    virtual WCHAR* DebugGetName() {
        return L"Overview";
    }
};

extern CRaceOverviewStateEngine g_RaceOverviewStateEngine;

#endif //  FR_UI_RACE_OVERVIEW_H
