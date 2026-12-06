//-----------------------------------------------------------------------------
// File: fr_ui_select_track.h
//
// Desc: UI implementation
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_SELECT_TRACK_H
#define FR_UI_SELECT_TRACK_H

extern MENU Menu_TrackSelect;

extern void TrackSelectMirrorTrack();
extern void TrackSelectReverseTrack();
extern void TrackSelectPrevTrack();
extern void TrackSelectNextTrack();

//-----------------------------------------------------------------------------
// The SelectTrack state engine
//-----------------------------------------------------------------------------
class CSelectTrackStateEngine : public CUIStateEngine {
  public:
    virtual HRESULT Process();
    virtual WCHAR* DebugGetName() {
        return L"SelectTrack";
    }
};

extern CSelectTrackStateEngine g_SelectTrackStateEngine;

#endif // FR_UI_SELECT_TRACK_H
