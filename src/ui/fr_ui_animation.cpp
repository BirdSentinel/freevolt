//-----------------------------------------------------------------------------
// File: fr_ui_animation.cpp
//
// Desc:
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "ui/fr_ui_text.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_title_screen.h" // for TimeStep
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_animation.h"

CUIAnimationQueue g_AnimationQueue;

const float CUIRCSlidingAnimation::c_fXScreenWidth = 640.0;
const float CUIRCSlidingAnimation::c_fYScreenHeight = 480.0;
