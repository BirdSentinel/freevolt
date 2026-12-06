//-----------------------------------------------------------------------------
// File: fr_ui_select_language.h
//
// Desc: Public UI Data Declarations
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_SELECT_LANGUAGE_H
#define FR_UI_SELECT_LANGUAGE_H

extern MENU Menu_Language;

//-----------------------------------------------------------------------------
// The SelectLanguage state engine
//-----------------------------------------------------------------------------
class CSelectLanguageStateEngine : public CUIStateEngine {
  public:
    virtual HRESULT Process();
    virtual WCHAR* DebugGetName() {
        return L"SelectLanguage";
    }
};

extern CSelectLanguageStateEngine g_SelectLanguageStateEngine;

#endif //  FR_UI_SELECT_LANGUAGE_H
