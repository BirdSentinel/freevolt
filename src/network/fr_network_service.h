//-----------------------------------------------------------------------------
// File: fr_network_service.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_NETWORK_SERVICE_H
#define FR_NETWORK_SERVICE_H

#include "platform/fr_platform_online_compat.h"

// The task handle for XOnline API
extern XONLINETASK_HANDLE g_hSignInTask;

// Available XOnline services
extern DWORD g_pXOnlineServices[];
extern const DWORD NUM_XONLINE_SERVICES;

//-----------------------------------------------------------------------------
// Function prototypes
//-----------------------------------------------------------------------------

extern HRESULT FrOnlineService_Startup(); // Wrapper for XOnlineStartup
extern HRESULT FrOnlineService_Cleanup(); // Wrapper for XOnlineCleanup
extern HRESULT FrOnlineService_GetUserList(XONLINE_USER** ppUserList, DWORD* pdwNumUsers);
extern BOOL FrOnlineService_IsActive();
extern HRESULT FrOnlineService_BeginSignIn(XONLINE_USER* pUserList[4]);
extern HRESULT FrOnlineService_PumpSignInTask();
extern VOID FrOnlineService_SignOut();

#endif // FR_NETWORK_SERVICE_H
