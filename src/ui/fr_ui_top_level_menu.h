//-----------------------------------------------------------------------------
// File: fr_ui_top_level_menu.h
//
// Desc: UI implementation
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_TOP_LEVEL_MENU_H
#define FR_UI_TOP_LEVEL_MENU_H

#include "ui/fr_ui_state_engine.h"

extern MENU Menu_TopLevel;

//-----------------------------------------------------------------------------
// TopLevel Menu state engine
//-----------------------------------------------------------------------------
class CTopLevelMenuStateEngine : public CUIStateEngine {
  public:
    virtual HRESULT Process();
    virtual WCHAR* DebugGetName() {
        return L"TopLevelMenu";
    }
};

extern CTopLevelMenuStateEngine g_TopLevelMenuStateEngine;

#endif // FR_UI_TOP_LEVEL_MENU_H
