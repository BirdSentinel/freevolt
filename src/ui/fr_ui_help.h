//-----------------------------------------------------------------------------
// File: fr_ui_help.h
//
// Desc: Public UI Data Declarations
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_HELP_H
#define FR_UI_HELP_H

//-----------------------------------------------------------------------------
// Instructions menu states
//-----------------------------------------------------------------------------
enum {
    HELP_STATE_BEGIN = STATEENGINE_STATE_BEGIN,
    HELP_STATE_LOOP

};

//-----------------------------------------------------------------------------
// Weapon descriptions shown by the Instructions menu.
//-----------------------------------------------------------------------------
class CHelpWeaponsEngine : public CUIStateEngine {
  public:
    virtual WCHAR* DebugGetName() {
        return L"HelpWeapons";
    }
    virtual HRESULT Process();
};

//-----------------------------------------------------------------------------
// Name: g_HelpEngine
// Desc: global instance of help engine
//-----------------------------------------------------------------------------
extern CHelpWeaponsEngine g_HelpWeaponsEngine;
void FrFreeInstructions();

#endif //  FR_UI_HELP_H
