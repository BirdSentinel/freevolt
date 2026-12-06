//-----------------------------------------------------------------------------
// File: fr_ui_progress_table.h
//
// Desc: Public UI Data Declarations
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_PROGRESS_TABLE_H
#define FR_UI_PROGRESS_TABLE_H

extern MENU Menu_ProgressTable;

//-----------------------------------------------------------------------------
// The ProgressTable state engine
//-----------------------------------------------------------------------------
class CProgressTableStateEngine : public CUIStateEngine {
  public:
    virtual HRESULT Process();
    virtual WCHAR* DebugGetName() {
        return L"ProgressTable";
    }
};

extern CProgressTableStateEngine g_ProgressTableStateEngine;

#endif //  FR_UI_PROGRESS_TABLE_H
