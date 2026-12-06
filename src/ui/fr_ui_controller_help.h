//-----------------------------------------------------------------------------
// File: fr_ui_controller_help.h
//
// Desc: Support class for rendering a help image, which is an image of an engine
//       game pad, with labelled call outs to each of the game pad's controls.
//
// Hist: 11.01.00 - New for November XDK release
//       12.15.00 - Changes for December XDK release
//       03.06.01 - Changes for April XDK release
//       04.15.01 - Using packed resources for May XDK
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_CONTROLLER_HELP_H
#define FR_UI_CONTROLLER_HELP_H
#include "ui/fr_ui_font.h"

//-----------------------------------------------------------------------------
// Name: struct ControllerHelpCallout
// Desc: Structure for call out information, used to label controls when
//       rendering an image of an engine game pad. An app will define an array of
//       of these, one for each game pad control used.
//-----------------------------------------------------------------------------
struct CONTROLLER_HELP_CALLOUT {
    WORD wControl;   // An index to identify a control, as enum'ed below
    WORD wPlacement; // An offset to pick from one of the possible placements
    WCHAR* strText;  // Text to draw when rendering this call out
};

//-----------------------------------------------------------------------------
// Name: class CXBHelp
// Desc: Class for rendering a help image of a game pad with labelled call outs.
//-----------------------------------------------------------------------------
class ControllerHelp {

    LPDIRECT3DTEXTURE8 m_pGamepadTexture;

  public:
    // Constructor/destructor
    ControllerHelp();
    ~ControllerHelp();

    // Functions to create and destroy the internal objects
    HRESULT Create(CHAR* pResource);
    HRESULT Destroy();

    // Renders the help screen
    HRESULT Render(FrMenuFont* pFont, CONTROLLER_HELP_CALLOUT* tags, DWORD dwNumCallouts, FLOAT fOffsetX,
                   FLOAT fOffsetY);
};

//-----------------------------------------------------------------------------
// A bunch of constants used to identify call out positions
//-----------------------------------------------------------------------------
enum {
    CONTROLLER_HELP_LEFTSTICK,
    CONTROLLER_HELP_LEFTSTICK_LINEEND_1,
    CONTROLLER_HELP_LEFTSTICK_TEXTPOS_1,
    CONTROLLER_HELP_LEFTSTICK_LINEEND_2,
    CONTROLLER_HELP_LEFTSTICK_TEXTPOS_2,

    CONTROLLER_HELP_RIGHTSTICK,
    CONTROLLER_HELP_RIGHTSTICK_LINEEND_1,
    CONTROLLER_HELP_RIGHTSTICK_TEXTPOS_1,
    CONTROLLER_HELP_RIGHTSTICK_LINEEND_2,
    CONTROLLER_HELP_RIGHTSTICK_TEXTPOS_2,

    CONTROLLER_HELP_DPAD,
    CONTROLLER_HELP_DPAD_LINEEND_1,
    CONTROLLER_HELP_DPAD_TEXTPOS_1,
    CONTROLLER_HELP_DPAD_LINEEND_2,
    CONTROLLER_HELP_DPAD_TEXTPOS_2,

    CONTROLLER_HELP_BACK_BUTTON,
    CONTROLLER_HELP_BACK_BUTTON_LINEEND_1,
    CONTROLLER_HELP_BACK_BUTTON_TEXTPOS_1,
    CONTROLLER_HELP_BACK_BUTTON_LINEEND_2,
    CONTROLLER_HELP_BACK_BUTTON_TEXTPOS_2,

    CONTROLLER_HELP_START_BUTTON,
    CONTROLLER_HELP_START_BUTTON_LINEEND_1,
    CONTROLLER_HELP_START_BUTTON_TEXTPOS_1,
    CONTROLLER_HELP_START_BUTTON_LINEEND_2,
    CONTROLLER_HELP_START_BUTTON_TEXTPOS_2,

    CONTROLLER_HELP_X_BUTTON,
    CONTROLLER_HELP_X_BUTTON_LINEEND_1,
    CONTROLLER_HELP_X_BUTTON_TEXTPOS_1,
    CONTROLLER_HELP_X_BUTTON_LINEEND_2,
    CONTROLLER_HELP_X_BUTTON_TEXTPOS_2,

    CONTROLLER_HELP_Y_BUTTON,
    CONTROLLER_HELP_Y_BUTTON_LINEEND_1,
    CONTROLLER_HELP_Y_BUTTON_TEXTPOS_1,
    CONTROLLER_HELP_Y_BUTTON_LINEEND_2,
    CONTROLLER_HELP_Y_BUTTON_TEXTPOS_2,

    CONTROLLER_HELP_A_BUTTON,
    CONTROLLER_HELP_A_BUTTON_LINEEND_1,
    CONTROLLER_HELP_A_BUTTON_TEXTPOS_1,
    CONTROLLER_HELP_A_BUTTON_LINEEND_2,
    CONTROLLER_HELP_A_BUTTON_TEXTPOS_2,

    CONTROLLER_HELP_B_BUTTON,
    CONTROLLER_HELP_B_BUTTON_LINEEND_1,
    CONTROLLER_HELP_B_BUTTON_TEXTPOS_1,
    CONTROLLER_HELP_B_BUTTON_LINEEND_2,
    CONTROLLER_HELP_B_BUTTON_TEXTPOS_2,

    CONTROLLER_HELP_WHITE_BUTTON,
    CONTROLLER_HELP_WHITE_BUTTON_LINEEND_1,
    CONTROLLER_HELP_WHITE_BUTTON_TEXTPOS_1,
    CONTROLLER_HELP_WHITE_BUTTON_LINEEND_2,
    CONTROLLER_HELP_WHITE_BUTTON_TEXTPOS_2,

    CONTROLLER_HELP_BLACK_BUTTON,
    CONTROLLER_HELP_BLACK_BUTTON_LINEEND_1,
    CONTROLLER_HELP_BLACK_BUTTON_TEXTPOS_1,
    CONTROLLER_HELP_BLACK_BUTTON_LINEEND_2,
    CONTROLLER_HELP_BLACK_BUTTON_TEXTPOS_2,

    CONTROLLER_HELP_LEFT_BUTTON,
    CONTROLLER_HELP_LEFT_BUTTON_LINEEND_1,
    CONTROLLER_HELP_LEFT_BUTTON_TEXTPOS_1,
    CONTROLLER_HELP_LEFT_BUTTON_LINEEND_2,
    CONTROLLER_HELP_LEFT_BUTTON_TEXTPOS_2,

    CONTROLLER_HELP_RIGHT_BUTTON,
    CONTROLLER_HELP_RIGHT_BUTTON_LINEEND_1,
    CONTROLLER_HELP_RIGHT_BUTTON_TEXTPOS_1,
    CONTROLLER_HELP_RIGHT_BUTTON_LINEEND_2,
    CONTROLLER_HELP_RIGHT_BUTTON_TEXTPOS_2,

    CONTROLLER_HELP_MISC_CALLOUT,
    CONTROLLER_HELP_MISC_CALLOUT_LINEEND_1,
    CONTROLLER_HELP_MISC_CALLOUT_TEXTPOS_1,
    CONTROLLER_HELP_MISC_CALLOUT_LINEEND_2,
    CONTROLLER_HELP_MISC_CALLOUT_TEXTPOS_2,
};

//-----------------------------------------------------------------------------
// Placement options for each call out, used as an offset into the enumerated
// list above.
//-----------------------------------------------------------------------------
#define CONTROLLER_HELP_PLACEMENT_CUSTOM 0 // For future implementation
#define CONTROLLER_HELP_PLACEMENT_1 1      // Call out has one line of text
#define CONTROLLER_HELP_PLACEMENT_2 2      // Call out has two lines of text

#endif
