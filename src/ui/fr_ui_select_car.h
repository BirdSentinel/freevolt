//-----------------------------------------------------------------------------
// File: fr_ui_select_car.h
//
// Desc: Public UI Data Declarations
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_SELECT_CAR_H
#define FR_UI_SELECT_CAR_H

extern MENU Menu_CarSelect;
void FrDrawLocalCarSelector(FrMenuHeader* header, int player, int skin, long skinMode);

//-----------------------------------------------------------------------------
// The SelectCar state engine
//-----------------------------------------------------------------------------
class CSelectCarStateEngine : public CUIStateEngine {
  public:
    virtual HRESULT Process();
    virtual WCHAR* DebugGetName() {
        return L"SelectCar";
    }
};

extern CSelectCarStateEngine g_SelectCarStateEngine;

#endif //  FR_UI_SELECT_CAR_H
