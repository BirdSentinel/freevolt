//-----------------------------------------------------------------------------
// File: fr_ui_system_link.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_SYSTEM_LINK_H
#define FR_UI_SYSTEM_LINK_H

//-----------------------------------------------------------------------------
// The System Link state engine
//-----------------------------------------------------------------------------
class CSystemLinkStateEngine : public CUIStateEngine {
  protected:
    virtual VOID HandleEnterFromParent();
    virtual VOID HandleExitToParent();
    virtual VOID HandleEnterFromChild();
    virtual VOID HandleExitToChild();

  public:
    virtual HRESULT Process();
    virtual WCHAR* DebugGetName() {
        return L"SystemLink";
    }
};

extern CSystemLinkStateEngine g_SystemLinkStateEngine;

#endif // FR_UI_SYSTEM_LINK_H