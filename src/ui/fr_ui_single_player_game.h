//-----------------------------------------------------------------------------
// File: fr_ui_single_player_game.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_SINGLE_PLAYER_GAME_H
#define FR_UI_SINGLE_PLAYER_GAME_H

//-----------------------------------------------------------------------------
// The SinglePlayerGame state engine
//-----------------------------------------------------------------------------
class CSinglePlayerGameStateEngine : public CUIStateEngine {
  public:
    virtual HRESULT Process();
    virtual WCHAR* DebugGetName() {
        return L"SinglePlayerGame";
    }
};

extern CSinglePlayerGameStateEngine g_SinglePlayerGameStateEngine;

#endif // FR_UI_SINGLE_PLAYER_GAME_H