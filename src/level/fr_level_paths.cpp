#include "system/fr_system_asset_scope.h"
#include "race/fr_custom_championship.h"
#include "network/fr_network_session.h"
#include "race/fr_race_boat.h"
#include <filesystem>
#include <string>
#include "level/fr_level_catalogue.h"
#include "system/fr_system_settings.h"
#include "system/fr_system_globals.h"
#include "system/fr_system_timing.h"
LEVEL_SECRETS LevelSecrets;
STAR_LIST StarList;
CURRENT_LEVELINFO CurrentLevelInfo;
LEVELINFO* UserLevelInfo = nullptr;
// Original engine track ordering and unlock flags.
LEVELINFO DefaultLevelInfo[LEVEL_NSHIPPED_LEVELS] = {
    // Level info for the levels shipped with the game
    {
        // Neighbourhood 1
        "NHood1",
        "D:\\levels\\NHood1",
        L"", // Note: Track name is filled-in from the track's .inf file
        Real(0),
        LEVEL_SELECTABLE | LEVEL_AVAILABLE,
        RACE_CLASS_BRONZE,
        TRACK_TYPE_RACE,
        MAKE_TIME(0, 54, 0),
        MAKE_TIME(0, 54, 0),
    },
    {
        // Market 2
        "Market2",
        "D:\\levels\\Market2",
        L"", // Note: Track name is filled-in from the track's .inf file
        Real(0),
        0,
        RACE_CLASS_BRONZE,
        TRACK_TYPE_RACE,
        MAKE_TIME(0, 24, 0),
        MAKE_TIME(0, 24, 0),
    },
    {
        // Museum 2
        "Muse2",
        "D:\\levels\\Muse2",
        L"", // Note: Track name is filled-in from the track's .inf file
        Real(0),
        LEVEL_SELECTABLE | LEVEL_AVAILABLE,
        RACE_CLASS_BRONZE,
        TRACK_TYPE_RACE,
        MAKE_TIME(0, 45, 0),
        MAKE_TIME(0, 45, 0),
    },
    {
        // Garden 1
        "Garden1",
        "D:\\levels\\Garden1",
        L"", // Note: Track name is filled-in from the track's .inf file
        Real(0),
        LEVEL_SELECTABLE | LEVEL_AVAILABLE,
        RACE_CLASS_BRONZE,
        TRACK_TYPE_RACE,
        MAKE_TIME(0, 29, 0),
        MAKE_TIME(0, 29, 0),
    },
    {
        // Toy World 1
        "ToyLite",
        "D:\\levels\\ToyLite",
        L"", // Note: Track name is filled-in from the track's .inf file
        Real(0),
        LEVEL_SELECTABLE | LEVEL_AVAILABLE,
        RACE_CLASS_SILVER,
        TRACK_TYPE_RACE,
        MAKE_TIME(0, 27, 0),
        MAKE_TIME(0, 34, 0),
    },
    {
        // Ghost 1
        "Wild_West1",
        "D:\\levels\\Wild_West1",
        L"", // Note: Track name is filled-in from the track's .inf file
        Real(0),
        0,
        RACE_CLASS_SILVER,
        TRACK_TYPE_RACE,
        MAKE_TIME(0, 30, 0),
        MAKE_TIME(0, 30, 0),
    },
    {
        // Toy World 2
        "Toy2",
        "D:\\levels\\Toy2",
        L"", // Note: Track name is filled-in from the track's .inf file
        Real(0),
        0,
        RACE_CLASS_SILVER,
        TRACK_TYPE_RACE,
        MAKE_TIME(0, 37, 0),
        MAKE_TIME(0, 37, 0),
    },
    {
        // Neighbourhood 2
        "NHood2",
        "D:\\levels\\NHood2",
        L"", // Note: Track name is filled-in from the track's .inf file
        Real(0),
        LEVEL_ONLINEONLY | LEVEL_AVAILABLE,
        RACE_CLASS_GOLD,
        TRACK_TYPE_RACE,
        MAKE_TIME(0, 45, 0),
        MAKE_TIME(0, 48, 0),
    },
    {
        // Cruise 1
        "Ship1",
        "D:\\levels\\Ship1",
        L"", // Note: Track name is filled-in from the track's .inf file
        Real(0),
        LEVEL_ONLINEONLY | LEVEL_AVAILABLE,
        RACE_CLASS_GOLD,
        TRACK_TYPE_RACE,
        MAKE_TIME(0, 55, 0),
        MAKE_TIME(0, 55, 0),
    },
    {
        // Museum 1
        "Muse1",
        "D:\\levels\\Muse1",
        L"", // Note: Track name is filled-in from the track's .inf file
        Real(0),
        0,
        RACE_CLASS_GOLD,
        TRACK_TYPE_RACE,
        MAKE_TIME(1, 01, 0),
        MAKE_TIME(0, 59, 0),
    },
    {
        // Market 1
        "Market1",
        "D:\\levels\\Market1",
        L"", // Note: Track name is filled-in from the track's .inf file
        Real(0),
        LEVEL_ONLINEONLY | LEVEL_AVAILABLE,
        RACE_CLASS_SPECIAL,
        TRACK_TYPE_RACE,
        MAKE_TIME(0, 39, 0),
        MAKE_TIME(0, 39, 0),
    },
    {
        // Ghost 2
        "Wild_West2",
        "D:\\levels\\Wild_West2",
        L"", // Note: Track name is filled-in from the track's .inf file
        Real(0),
        0,
        RACE_CLASS_SPECIAL,
        TRACK_TYPE_RACE,
        MAKE_TIME(0, 38, 0),
        MAKE_TIME(0, 38, 0),
    },
    {
        // Cruise 2
        "Ship2",
        "D:\\levels\\Ship2",
        L"", // Note: Track name is filled-in from the track's .inf file
        Real(0),
        LEVEL_ONLINEONLY | LEVEL_AVAILABLE,
        RACE_CLASS_SPECIAL,
        TRACK_TYPE_RACE,
        MAKE_TIME(0, 52, 0),
        MAKE_TIME(0, 52, 0),
    },

    /////////////////////////
    // misc shipped levels //
    /////////////////////////

    {
        // Frontend
        "frontend",
        "D:\\levels\\frontend",
        L"FrontEnd",
        Real(0),
        0,
        RACE_CLASS_NONE,
        TRACK_TYPE_NONE,
    },
    {
        // Intro
        "Intro",
        "D:\\levels\\Intro",
        L"Intro Sequence",
        Real(0),
        0,
        RACE_CLASS_NONE,
        TRACK_TYPE_NONE,
    },

    /////////////////
    // stunt arena //
    /////////////////

    {
        "stunts",
        "D:\\levels\\stunts",
        L"", // Note: Track name is filled-in from the track's .inf file
        Real(0),
        0,
        RACE_CLASS_NONE,
        TRACK_TYPE_TRAINING,
    },

    ///////////////////////////
    // battle shipped levels //
    ///////////////////////////

    {
        // hood battle
        "Nhood1_Battle",
        "D:\\levels\\Nhood1_Battle",
        L"", // Note: Track name is filled-in from the track's .inf file
        Real(0),
        0,
        RACE_CLASS_NONE,
        TRACK_TYPE_BATTLE,
    },
    {
        // garden battle
        "Bot_Bat",
        "D:\\levels\\Bot_Bat",
        L"", // Note: Track name is filled-in from the track's .inf file
        Real(0),
        0,
        RACE_CLASS_NONE,
        TRACK_TYPE_BATTLE,
    },
    {
        // market battle
        "MarkAr",
        "D:\\levels\\MarkAr",
        L"", // Note: Track name is filled-in from the track's .inf file
        Real(0),
        0,
        RACE_CLASS_NONE,
        TRACK_TYPE_BATTLE,
    },
    {
        // museum battle
        "Muse_Bat",
        "D:\\levels\\Muse_Bat",
        L"", // Note: Track name is filled-in from the track's .inf file
        Real(0),
        0,
        RACE_CLASS_NONE,
        TRACK_TYPE_BATTLE,
    },
    {
        "roof", "D:\\levels\\roof", L"Rooftops", Real(588),
        LEVEL_SELECTABLE, RACE_CLASS_SILVER, TRACK_TYPE_RACE,
        MAKE_TIME(0, 54, 0), MAKE_TIME(0, 54, 0),
    },
};

////////////////////////////////////////////////////////////////
//
// GetLevelInfo: return pointer to level information for the
// passed level number
//
////////////////////////////////////////////////////////////////

LEVELINFO* GetLevelInfo(int levelNum) {
    if (levelNum < 0)
        return NULL;
    // Default Level?
    if (levelNum < LEVEL_NSHIPPED_LEVELS) {
        return &DefaultLevelInfo[levelNum];
    }

    // User Level?
    if (levelNum < GameSettings.LevelNum) {
        return &UserLevelInfo[levelNum - LEVEL_NSHIPPED_LEVELS];
    }

    // Out of bounds
    return NULL;
}
long GetLevelNum(char* dir) {
    long i;
    LEVELINFO* levelInfo;

    // look for level

    for (i = 0; i < GameSettings.LevelNum; i++) {
        levelInfo = GetLevelInfo(i);
        if (!_stricmp(FrPortableAssetPath(levelInfo->szDir).c_str(), FrPortableAssetPath(dir).c_str()) ||
            !_stricmp(levelInfo->szName, dir)) // changed stricmp to _stricmp
        {
            return i;
        }
    }

    // not found!

    return -1;
}
extern long FrSelectingFrontend;
bool IsLevelSelectable(int iLevel) {
    LEVELINFO* pLevelInfo = GetLevelInfo(iLevel);
    if (NULL == pLevelInfo)
        return FALSE;

    if (FrSelectingFrontend)
        return pLevelInfo->TrackType == TRACK_TYPE_FRONTEND && DoesLevelExist(iLevel);
    if (FrCustomSelectingTrack)
        return DoesLevelExist(iLevel) &&
            (pLevelInfo->TrackType == TRACK_TYPE_RACE || pLevelInfo->TrackType == TRACK_TYPE_USER);
    // Is the track selectable?
    if ((pLevelInfo->ObtainFlags & LEVEL_SELECTABLE) ||
        (fr_online::contentUnlocked() && DoesLevelExist(iLevel))) {
#ifdef SHIPPING
        // Don't allow users to select arbitrary tracks in shipping versions.
#else
        // Allow all tracks for all game types if dev version
        if (Version == VERSION_DEV)
            return TRUE;
#endif

        // Boat Racing lists boat tracks only.
        if (FrBoatTracksActive())
            return pLevelInfo->TrackType == TRACK_TYPE_BOAT;

        // Is the track type OK for this game mode?
        switch (GameSettings.GameType) {
            case GAMETYPE_TRAINING:
                return pLevelInfo->TrackType == TRACK_TYPE_TRAINING;
            case GAMETYPE_TRIAL:
            case GAMETYPE_PRACTICE:
            case GAMETYPE_NETWORK_RACE:
                if (pLevelInfo->TrackType == TRACK_TYPE_RACE || pLevelInfo->TrackType == TRACK_TYPE_USER)
                    return TRUE;
                break;

            case GAMETYPE_SINGLE:
            case GAMETYPE_CLOCKWORK:
                if (pLevelInfo->TrackType == TRACK_TYPE_RACE || pLevelInfo->TrackType == TRACK_TYPE_USER)
                    return TRUE;
                break;

            case GAMETYPE_NETWORK_BATTLETAG:
                if (pLevelInfo->TrackType == TRACK_TYPE_BATTLE)
                    return TRUE;
                break;
        }
    }

    // Track is not selectable
    return FALSE;
}

bool IsLevelAvailable(int iLevel) {
    if (GetLevelInfo(iLevel) && (FrCustomSelectingTrack || fr_online::contentUnlocked()) && DoesLevelExist(iLevel))
        return TRUE;
    LEVELINFO* pLevelInfo = GetLevelInfo(iLevel);
    if (NULL == pLevelInfo)
        return FALSE;

    return (pLevelInfo->ObtainFlags & LEVEL_AVAILABLE) ? TRUE : FALSE;
}

bool IsLevelReverseAvailable(int iLevel) {
    if (!DoesLevelReverseExist(iLevel)) return FALSE;
    if (GetLevelInfo(iLevel) && (FrCustomSelectingTrack || fr_online::contentUnlocked()) && DoesLevelExist(iLevel))
        return TRUE;
    LEVELINFO* levelInfo = GetLevelInfo(iLevel);

    if (levelInfo != NULL) {
        return ((levelInfo->ObtainFlags & LEVEL_AVAILABLE) &&
                (levelInfo->ObtainFlags & LEVEL_REVERSE_AVAILABLE));
    }

    return FALSE;
}

bool IsLevelMirrorAvailable(int iLevel) {
    if (GetLevelInfo(iLevel) && (FrCustomSelectingTrack || fr_online::contentUnlocked()) && DoesLevelExist(iLevel))
        return TRUE;
    LEVELINFO* levelInfo = GetLevelInfo(iLevel);

    if (levelInfo != NULL) {
        return ((levelInfo->ObtainFlags & LEVEL_AVAILABLE) &&
                (levelInfo->ObtainFlags & LEVEL_MIRROR_AVAILABLE));
    }

    return FALSE;
}

bool IsLevelMirrorReverseAvailable(int iLevel) {
    if (!DoesLevelReverseExist(iLevel)) return FALSE;
    if (GetLevelInfo(iLevel) && (FrCustomSelectingTrack || fr_online::contentUnlocked()) && DoesLevelExist(iLevel))
        return TRUE;
    LEVELINFO* levelInfo = GetLevelInfo(iLevel);

    if (levelInfo != NULL) {
        return ((levelInfo->ObtainFlags & LEVEL_AVAILABLE) &&
                (levelInfo->ObtainFlags & LEVEL_MIRROR_AVAILABLE) &&
                (levelInfo->ObtainFlags & LEVEL_MIRROR_REVERSE_AVAILABLE));
    }

    return FALSE;
}

bool IsLevelTypeAvailable(int iLevel, bool mirror, bool reverse) {
    if (reverse && !DoesLevelReverseExist(iLevel)) return FALSE;
    if (GetLevelInfo(iLevel) && (FrCustomSelectingTrack || fr_online::contentUnlocked()) && DoesLevelExist(iLevel))
        return TRUE;
    long flag;
    LEVELINFO* levelInfo = GetLevelInfo(iLevel);

    flag = LEVEL_AVAILABLE;
    if (mirror && reverse)
        flag |= LEVEL_MIRROR_REVERSE_AVAILABLE;
    else if (mirror)
        flag |= LEVEL_MIRROR_AVAILABLE;
    else if (reverse)
        flag |= LEVEL_REVERSE_AVAILABLE;

    if (levelInfo != NULL) {
        return ((levelInfo->ObtainFlags & flag) == flag);
    }

    return FALSE;
}

void SetLevelSelectable(int iLevel) {
    LEVELINFO* levelInfo = GetLevelInfo(iLevel);

    if (levelInfo != NULL) {
        levelInfo->ObtainFlags |= LEVEL_SELECTABLE;
    }
}

void SetLevelUnselectable(int iLevel) {
    LEVELINFO* levelInfo = GetLevelInfo(iLevel);

    if (levelInfo != NULL) {
        levelInfo->ObtainFlags &= ~LEVEL_SELECTABLE;
    }
}

void SetLevelAvailable(int iLevel) {
    LEVELINFO* levelInfo = GetLevelInfo(iLevel);

    if (levelInfo != NULL) {
        levelInfo->ObtainFlags |= LEVEL_AVAILABLE;
    }
}

void SetLevelReverseAvailable(int iLevel) {
    LEVELINFO* levelInfo = GetLevelInfo(iLevel);

    if (levelInfo != NULL) {
        levelInfo->ObtainFlags |= LEVEL_REVERSE_AVAILABLE;
    }
}

void SetLevelMirrorAvailable(int iLevel) {
    LEVELINFO* levelInfo = GetLevelInfo(iLevel);

    if (levelInfo != NULL) {
        levelInfo->ObtainFlags |= LEVEL_MIRROR_AVAILABLE;
    }
}

void SetLevelMirrorReverseAvailable(int iLevel) {
    LEVELINFO* levelInfo = GetLevelInfo(iLevel);

    if (levelInfo != NULL) {
        levelInfo->ObtainFlags |= LEVEL_MIRROR_REVERSE_AVAILABLE;
    }
}

void SetLevelUnavailable(int iLevel) {
    LEVELINFO* levelInfo = GetLevelInfo(iLevel);

    if (levelInfo != NULL) {
        levelInfo->ObtainFlags &= ~(LEVEL_AVAILABLE | LEVEL_REVERSE_AVAILABLE | LEVEL_MIRROR_AVAILABLE |
                                    LEVEL_MIRROR_REVERSE_AVAILABLE);
    }
}

static char LevelFilenameBuffer[MAX_PATH];
char* GetAnyLevelFilename(long iLevel, long reversed, char* filename, long flag) {
    LEVELINFO* levelInfo = GetLevelInfo(iLevel);

    // make body

    if (flag & FILENAME_MAKE_BODY) {
        if (reversed)
            sprintf(LevelFilenameBuffer, "%s\\reversed\\%s.%s", levelInfo->szDir, levelInfo->szName,
                    filename); // added "D:\\" at start
        else
            sprintf(LevelFilenameBuffer, "%s\\%s.%s", levelInfo->szDir, levelInfo->szName,
                    filename); // added "D:\\" at start
    }

    // don't make body

    else {
        if (reversed)
            sprintf(LevelFilenameBuffer, "%s\\reversed\\%s", levelInfo->szDir,
                    filename); // added "D:\\" at start
        else
            sprintf(LevelFilenameBuffer, "%s\\%s", levelInfo->szDir, filename); // added "D:\\" at start
    }

    // Reverse directories contain only overrides; shared files stay in
    // the normal directory (including optional cameras and triggers).
    if (reversed && !std::filesystem::is_regular_file(FrResolveAsset(LevelFilenameBuffer)))
        return GetAnyLevelFilename(iLevel, FALSE, filename, flag);

    // return filename

    return LevelFilenameBuffer;
}
bool DoesLevelReverseExist(long levelNum) {
    const auto* info = GetLevelInfo(levelNum);
    return info && std::filesystem::is_directory(
        std::filesystem::path(FrPortableAssetPath(info->szDir)) / "reversed");
}
bool DoesLevelExist(long levelNum) {
    FILE* fp;

    if (!GetLevelInfo(levelNum)) return FALSE;
    for (const char* ext : {"inf", "w", "ncp"}) {
        fp = fopen(GetAnyLevelFilename(levelNum, FALSE, const_cast<char*>(ext), FILENAME_MAKE_BODY), "rb");
        if (!fp) return FALSE;
        fclose(fp);
    }
    return TRUE;
}

static char* GhostFilenameDir[] = {"Normal", "Reverse", "Mirror", "ReverseMirror"};
std::string FrSaveRoot = "saves";
char* GetGhostFilename(long level, long reversed, long mirrored, char* ext) {
    auto* info = GetLevelInfo(level);
    if (!info)
        return nullptr;
    std::string dir = FrSaveRoot + "/times/" + GhostFilenameDir[(reversed ? 1 : 0) | (mirrored ? 2 : 0)];
    std::filesystem::create_directories(dir);
    snprintf(LevelFilenameBuffer, sizeof(LevelFilenameBuffer), "%s/%s.%s", dir.c_str(), info->szName, ext);
    return LevelFilenameBuffer;
}

// Extra tracks must not index the fixed-size championship progress array.
long& FrLevelSecretFlags(long level) {
    static long custom[MAX_LEVELS]{}, invalid = 0;
    if (level >= 0 && level < LEVEL_NCUP_LEVELS)
        return LevelSecrets.LevelFlag[level];
    if (level >= LEVEL_ROOFTOPS && level < MAX_LEVELS)
        return custom[level];
    invalid = 0;
    return invalid;
}
