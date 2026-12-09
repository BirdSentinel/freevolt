//-----------------------------------------------------------------------------
// File: fr_race_boat.h
//
// Desc: Boat Racing game mode. A vehicle is a boat when its parameters file
//       contains "BOAT 1"; a track is a boat track when its .inf file contains
//       "GAMETYPE 5". Boat Racing runs on top of the ordinary race game types
//       (single race, split screen race, online race) and only changes which
//       vehicles and tracks may be picked.
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#pragma once

// Pseudo game mode used by the mode menus. It is never stored in GameType:
// choosing it selects GAMETYPE_SINGLE (or the online race) with FrBoatRacing set.
constexpr long FR_MENU_MODE_BOAT = 1000;

// The .inf "GAMETYPE" value that marks a boat track.
constexpr int FR_INF_GAMETYPE_BOAT = 5;

// Online room mode index used for Boat Racing rooms.
constexpr unsigned FR_ONLINE_MODE_BOAT = 4;

// Set by the mode menus (single player, split screen, online lobby) and by
// the online room settings received from the host.
extern long FrBoatRacing;

// True when the vehicle's parameters file contains "BOAT 1".
long FrIsBoatCar(long car);
// True when the track is marked as a boat track.
long FrIsBoatTrack(long level);

// Boat Racing is selected and the current game type is a race.
long FrBoatTracksActive();
// Same as above, but online rooms decide it from the room mode the host chose.
long FrBoatRacingActive();
// A vehicle may be picked (by a player or a bot) for the current game mode:
// only boats in Boat Racing, only non-boats everywhere else.
long FrCarMatchesRaceKind(long car);

// At least one boat track and one boat are installed.
long FrBoatModeInstalled();
// First installed boat track, or -1.
long FrFirstBoatTrack();

// Grip and friction multiplier for boat wheels and hulls, so a stranded boat
// slides instead of driving.
#define FR_BOAT_LAND_GRIP Real(0.1)

struct PlayerStruct;
// Use the boat move handler for boats and the car move handler for anything
// else; leaves special handlers (drop, ghost, reposition...) alone.
void FrApplyBoatMoveHandler(PlayerStruct* player);

