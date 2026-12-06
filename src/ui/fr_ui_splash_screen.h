//-----------------------------------------------------------------------------
// File: fr_ui_splash_screen.h
//
// Desc: UI implementation
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_SPLASH_SCREEN_H
#define FR_UI_SPLASH_SCREEN_H

#include "ui/fr_ui_state_engine.h"

extern MENU Menu_SplashScreen;

//-----------------------------------------------------------------------------
// SplashScreen Menu state engine
//-----------------------------------------------------------------------------
class CSplashScreenStateEngine : public CStateEngine {
  public:
    virtual HRESULT Process();
    virtual WCHAR* DebugGetName() {
        return L"SplashScreen";
    }
};

extern CSplashScreenStateEngine g_SplashScreenStateEngine;

#endif // FR_UI_SPLASH_SCREEN_H
