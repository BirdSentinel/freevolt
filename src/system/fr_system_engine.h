//-----------------------------------------------------------------------------
// File: fr_system_engine.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_SYSTEM_ENGINE_H
#define FR_SYSTEM_ENGINE_H

#ifndef WIN32_LEAN_AND_MEAN //
#define WIN32_LEAN_AND_MEAN
#endif //
#define FR_DESKTOP

// includes

//
#include "platform/fr_platform_engine_compat.h"
#include <memory.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <limits.h>
#include <assert.h> //

#include "input/fr_input_joystick_compat.h" // temporary compatibility layer
#include <dsound.h>
// do we want STL stuff??
#include <vector>
#include <map>
#include <algorithm>
#include <list>
// Desktop declarations are provided by compat/desktop.h.

#include "system/fr_system_units.h"
#include "system/fr_system_types.h"
#include "system/fr_system_utilities.h"
#include "system/fr_system_diagnostics.h"
#include "system/fr_system_file_io.h"

// macros

// Desktop capacity includes the full Clockwork Carnage field.
#define MAX_NUM_PLAYERS 30
#define MAX_RECORD_TIMES 10
#define MAX_SPLIT_TIMES 10

#define MAX_PLAYER_NAME 16 // probably should make sure this is >= XONLINE_GAMERTAG_SIZE
#define MAX_LEVEL_INF_NAME 16

#define RELEASE(x)                                                                                           \
    {                                                                                                        \
        if (x) {                                                                                             \
            x->Release();                                                                                    \
            x = NULL;                                                                                        \
        }                                                                                                    \
    }

// workarounds for typecast warnings
#define fgetc(x) ((char)fgetc(x))

// prevent debug spew in certain builds (by redefining function as 0 cast to its return type)
#ifdef SHIPPING
#define OutputDebugStringA(s) ((VOID)0)
#define OutputDebugStringW(s) ((VOID)0)
#endif // SHIPPING

#endif // FR_SYSTEM_ENGINE_H
