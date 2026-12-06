//-----------------------------------------------------------------------------
// File: fr_ui_enter_name.h
//
// Desc: UI implementation
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_ENTER_NAME_H
#define FR_UI_ENTER_NAME_H

extern MENU Menu_EnterName;

//-----------------------------------------------------------------------------
// The EnterName state engine
//-----------------------------------------------------------------------------
class CEnterNameStateEngine : public CUIStateEngine {
  public:
    virtual HRESULT Process();
    virtual WCHAR* DebugGetName() {
        return L"EnterName";
    }
};

extern CEnterNameStateEngine g_EnterNameStateEngine;
// Reuse the device-aware name UI without changing the player profile or applying cheats.
void FrEnterText(const wchar_t* title, const char* initial, int limit, void (*accept)(const char*), bool ipAddress = false);
long FrNameUsesPanel();
long FrNameEnteringAddress();

#endif // FR_UI_ENTER_NAME_H
