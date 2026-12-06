//-----------------------------------------------------------------------------
// File: fr_ui_select_connection.h
//
// Desc: UI implementation
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_SELECT_CONNECTION_H
#define FR_UI_SELECT_CONNECTION_H

extern MENU Menu_Connection;
extern MENU Menu_MultiGameSelect;

//-----------------------------------------------------------------------------
// The SelectConnection state engine
//-----------------------------------------------------------------------------
class CSelectConnectionStateEngine : public CUIStateEngine {
  public:
    virtual HRESULT Process();
    virtual WCHAR* DebugGetName() {
        return L"SelectConnection";
    }
};

extern CSelectConnectionStateEngine g_SelectConnectionStateEngine;

#endif // FR_UI_SELECT_CONNECTION_H
