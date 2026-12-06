//-----------------------------------------------------------------------------
// File: fr_ui_title_screen_camera.h
//
// Desc: UI implementation
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_TITLE_SCREEN_CAMERA_H
#define FR_UI_TITLE_SCREEN_CAMERA_H

#include "camera/fr_camera_camera.h"

// Camera positions
enum TITLESCREEN_CAMERA_POSITION {
    TITLESCREEN_CAMPOS_DONT_CHANGE = -1,
    TITLESCREEN_CAMPOS_INIT = 0,
    TITLESCREEN_CAMPOS_START,
    TITLESCREEN_CAMPOS_CAR_SELECT,
    TITLESCREEN_CAMPOS_CAR_SELECTED,
    TITLESCREEN_CAMPOS_TRACK_SELECT,
    TITLESCREEN_CAMPOS_MULTI,
    TITLESCREEN_CAMPOS_TROPHY1,
    TITLESCREEN_CAMPOS_TROPHY2,
    TITLESCREEN_CAMPOS_TROPHY3,
    TITLESCREEN_CAMPOS_TROPHY4,
    TITLESCREEN_CAMPOS_TROPHYALL,
    TITLESCREEN_CAMPOS_OVERVIEW,
    TITLESCREEN_CAMPOS_NAME_SELECT,
    TITLESCREEN_CAMPOS_DINKYDERBY,
    TITLESCREEN_CAMPOS_RACE,
    TITLESCREEN_CAMPOS_BESTTIMES,
    TITLESCREEN_CAMPOS_INTO_TRACKSCREEN,
    TITLESCREEN_CAMPOS_SUMMARY,
    TITLESCREEN_CAMPOS_PODIUMSTART,
    TITLESCREEN_CAMPOS_PODIUM,
    TITLESCREEN_CAMPOS_PODIUMVIEW1,
    TITLESCREEN_CAMPOS_PODIUMVIEW2,
    TITLESCREEN_CAMPOS_PODIUMVIEW3,
    TITLESCREEN_CAMPOS_PODIUMLOSE,

    NUM_TITLESCREEN_CAMERA_POSITIONS
};

// Camera position
struct CAMERA_POS {
    FrVector3 vEye;
    FrVector3 vFocusPt;
    QUATERNION Quat;
};

// Camera for the frontend
struct CTitleScreenCamera {
    // Data
    CAMERA* m_pCamera;

    FLOAT m_fTimer;
    FLOAT m_fMoveTime;

    FrVector3 m_vStartPos;
    QUATERNION m_qStartQuat;

    LONG m_CamPosIndex;
    CAMERA_POS* m_pCamPos;
    CAMERA_POS* m_pOldCamPos;

    // Member functions
    CTitleScreenCamera();

    VOID SetMoveTime(FLOAT fTime) {
        m_fMoveTime = fTime;
    }

    VOID SetInitalPos(LONG CamPosIndex);
    LONG SetNewPos(LONG CamPosIndex);
    LONG GetPosIndex() {
        return m_CamPosIndex;
    }
    VOID Update();
};

#endif // FR_UI_TITLE_SCREEN_CAMERA_H
