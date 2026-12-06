//-----------------------------------------------------------------------------
// File: fr_ui_race_difficulty.h
//
// Desc: UI implementation
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_RACE_DIFFICULTY_H
#define FR_UI_RACE_DIFFICULTY_H

extern MENU Menu_GameDifficulty;

//-----------------------------------------------------------------------------
// The SelectDifficulty state engine
//-----------------------------------------------------------------------------
class CSelectDifficultyStateEngine : public CUIStateEngine {
  public:
    virtual HRESULT Process();
    virtual WCHAR* DebugGetName() {
        return L"SelectDifficulty";
    }
};

extern CSelectDifficultyStateEngine g_SelectDifficultyStateEngine;

#endif // FR_UI_RACE_DIFFICULTY_H
