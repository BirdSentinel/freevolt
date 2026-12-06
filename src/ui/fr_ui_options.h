//-----------------------------------------------------------------------------
// File: fr_ui_options.h
//
// Desc: Public UI Data Declarations
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_OPTIONS_H
#define FR_UI_OPTIONS_H

#ifndef FREEVOLT_OFFLINE
#include <xvoice.h>
#endif

extern MENU Menu_Options;
extern MENU Menu_GameSettings;
extern MENU Menu_VideoSettings;
extern MENU Menu_RenderSettings;
extern MENU Menu_AudioSettings;
extern MENU Menu_ControllerSettings;

extern void SetRaceCredits();

// g_VoiceMaskPresets is an array of structs, each containing a preset
// XVOICE_MASK and a WCHAR string labelling it.  For localization,
// strLabel will need to point to a string table, rather than a hardcoded
// string
#ifndef FREEVOLT_OFFLINE
struct VOICE_MASK_PRESET {
    INT LabelTextID;
    XVOICE_MASK mask;
};

extern VOICE_MASK_PRESET g_VoiceMaskPresets[];
extern const DWORD g_dwNumVoiceMaskPresets;
#endif

//-----------------------------------------------------------------------------
// The Options state engine
//-----------------------------------------------------------------------------
class COptionsStateEngine : public CUIStateEngine {
  public:
    virtual HRESULT Process();
    virtual WCHAR* DebugGetName() {
        return L"Options";
    }
};

extern COptionsStateEngine g_OptionsStateEngine;

#endif //  FR_UI_OPTIONS_H
