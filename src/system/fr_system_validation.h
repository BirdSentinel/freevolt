//-----------------------------------------------------------------------------
// File: fr_system_validation.h
//
// Desc: content signature verification functions
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_SYSTEM_VALIDATION_H
#define FR_SYSTEM_VALIDATION_H

#include "system/fr_system_engine.h"

#define MAX_VERIFY_LENGTH 1024

//-----------------------------------------------------------------------------
// Name: HasContent
// Desc: do we own a piece of contest
//-----------------------------------------------------------------------------
extern bool g_bSigFailure;

//-----------------------------------------------------------------------------
// Name: HasContent
// Desc: do we own a piece of contest
//-----------------------------------------------------------------------------
bool VerifySignature(const char* szFileName);

//-----------------------------------------------------------------------------
// Name: HasContent
// Desc: do we own a piece of contest
//-----------------------------------------------------------------------------
bool SaveSignature(const char* szFileName);

//-----------------------------------------------------------------------------
// Name: HasContent
// Desc: do we own a piece of contest
//-----------------------------------------------------------------------------
bool GetSignature(const char* szFileName, XCALCSIG_SIGNATURE* pSig);

#endif // FR_SYSTEM_VALIDATION_H
