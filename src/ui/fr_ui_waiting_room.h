//-----------------------------------------------------------------------------
// File: fr_ui_waiting_room.h
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_WAITING_ROOM_H
#define FR_UI_WAITING_ROOM_H

extern MENU Menu_WaitingRoom;

extern long HostnameEntry;

//-----------------------------------------------------------------------------
// The WaitingRoom state engine
//-----------------------------------------------------------------------------
class CWaitingRoomStateEngine : public CUIStateEngine {
  public:
    virtual HRESULT Process();
    virtual WCHAR* DebugGetName() {
        return L"WaitingRoom";
    }
};

extern CWaitingRoomStateEngine g_WaitingRoomStateEngine;

#endif //  FR_UI_WAITING_ROOM_H
