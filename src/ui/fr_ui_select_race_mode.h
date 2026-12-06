//-----------------------------------------------------------------------------
// File: fr_ui_select_race_mode.h
//
// Desc: UI implementation
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_SELECT_RACE_MODE_H
#define FR_UI_SELECT_RACE_MODE_H

extern MENU Menu_StartRace;
extern MENU Menu_MultiType;

//-----------------------------------------------------------------------------
// The SelectRaceMode state engine
//-----------------------------------------------------------------------------
class CSelectRaceModeStateEngine : public CUIStateEngine {
  public:
    virtual HRESULT Process();
    virtual WCHAR* DebugGetName() {
        return L"SelectRaceMode";
    }
};

extern CSelectRaceModeStateEngine g_SelectRaceModeStateEngine;

#endif // FR_UI_SELECT_RACE_MODE_H
