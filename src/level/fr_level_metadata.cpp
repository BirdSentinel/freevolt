#include <filesystem>
#include <stdexcept>
#include "system/fr_system_asset_scope.h"
#include "system/fr_system_engine_headers.h"
#include "system/fr_system_configuration_reader.h"
#include "ui/fr_ui_title_screen.h"
extern long ShadowRgb;
// Track strings use either quote style. Never scan into the following property
// looking for an apostrophe (a double-quoted NAME otherwise eats the whole INF).
template <class Char> static void ReadLevelString(FILE* file, Char* dest, size_t capacity) {
    int c;
    do {
        c = fgetc(file);
    } while (c == ' ' || c == '\t' || c == '\r');
    size_t length = 0;
    if (c == '\'' || c == '"') {
        const int quote = c;
        while ((c = fgetc(file)) != EOF && c != '\n' && c != quote)
            if (length + 1 < capacity)
                dest[length++] = Char(c);
    } else {
        while (c != EOF && c != '\n' && c != '\r' && c != ' ' && c != '\t') {
            if (length + 1 < capacity)
                dest[length++] = Char(c);
            c = fgetc(file);
        }
    }
    dest[length] = 0;
}
void LoadCurrentLevelInfo(char* szName, char* szDir, long reversed) {
    long r, g, b;
    FILE* fp;
    char buf[256];
    char string[256];

    // Set defaults
    strncpy(CurrentLevelInfo.szName, szName, MAX_LEVEL_INF_NAME);
    strncpy(CurrentLevelInfo.szDir, szDir, MAX_PATH);
    sprintf(CurrentLevelInfo.EnvStill, "D:\\gfx\\envstill.bmp"); // added "D:\\" at start
    sprintf(CurrentLevelInfo.EnvRoll, "D:\\gfx\\envroll.bmp");   // added "D:\\" at start
    sprintf(CurrentLevelInfo.Mp3, "");
    SetVector(&CurrentLevelInfo.NormalStartPos, 0, 0, 0);
    SetVector(&CurrentLevelInfo.ReverseStartPos, 0, 0, 0);
    CurrentLevelInfo.NormalStartRot = 0;
    CurrentLevelInfo.ReverseStartRot = 0;
    CurrentLevelInfo.NormalStartGrid = 0;
    CurrentLevelInfo.ReverseStartGrid = 0;
    CurrentLevelInfo.FarClip = 6144;
    CurrentLevelInfo.FogStart = 5120;
    CurrentLevelInfo.FogColor = 0x000000;
    CurrentLevelInfo.VertFogStart = 0;
    CurrentLevelInfo.VertFogEnd = 0;
    CurrentLevelInfo.WorldRGBper = 100;
    CurrentLevelInfo.ModelRGBper = 100;
    CurrentLevelInfo.InstanceRGBper = 100;
    CurrentLevelInfo.MirrorType = 0;
    CurrentLevelInfo.MirrorMix = 0.75f;
    CurrentLevelInfo.MirrorIntensity = 1;
    CurrentLevelInfo.MirrorDist = 256;
    CurrentLevelInfo.RedbookStartTrack = -1;
    CurrentLevelInfo.RedbookEndTrack = -1;
    CurrentLevelInfo.RockX = 0.0f;
    CurrentLevelInfo.RockZ = 0.0f;
    CurrentLevelInfo.RockTimeX = 0.0f;
    CurrentLevelInfo.RockTimeZ = 0.0f;
    ShadowRgb = -96;

    // open the file
    //
    //    sprintf(buf, "levels\\%s\\%s.inf", dirName, dirName);
    sprintf(buf, "%s\\%s.inf", szDir, szName);
    // A standalone reversed INF uses STARTPOS/STARTROT/STARTGRID rather than
    // the legacy *REV keywords in the normal INF.
    const auto reverseInfo = std::filesystem::path(FrPortableAssetPath(szDir)) /
                             "reversed" / (std::string(szName) + ".inf");
    const bool separateReverseInfo = reversed &&
        std::filesystem::is_regular_file(FrResolveAsset(reverseInfo.string().c_str()));
    if (separateReverseInfo)
        strcpy_s(buf, reverseInfo.string().c_str());
    //$END_MODIFICATIONS
    fp = fopen(buf, "r");
    if (fp == NULL) {
        DumpMessage(NULL, "Could not find level information file");
        QuitGame();
        return;
    }

    // load the info

    // Support extended token rules, including escaped comments and commas.
    while (ReadWord(string, fp)) {
        if (!_stricmp(string, "NAME")) {
            ReadLevelString(fp, CurrentLevelInfo.strName, MAX_LEVEL_NAME);
            continue;
        }

        // env still?
        if (!_stricmp(string, "ENVSTILL")) {
            ReadLevelString(fp, CurrentLevelInfo.EnvStill, MAX_ENV_NAME);
            continue;
        }

        // env roll?
        if (!_stricmp(string, "ENVROLL")) {
            ReadLevelString(fp, CurrentLevelInfo.EnvRoll, MAX_ENV_NAME);
            continue;
        }

        // mp3?
        if (!_stricmp(string, "MP3") || !_stricmp(string, "MUSIC")) {
            ReadLevelString(fp, CurrentLevelInfo.Mp3, MAX_MP3_NAME);
            continue;
        }

        // start pos
        if (!_stricmp(string, "STARTPOS")) {
            ReadVec(&CurrentLevelInfo.NormalStartPos, fp);
            continue;
        }

        // reverse start pos
        if (!_stricmp(string, "STARTPOSREV")) {
            ReadVec(&CurrentLevelInfo.ReverseStartPos, fp);
            continue;
        }

        // start rot
        if (!_stricmp(string, "STARTROT")) {
            ReadReal(&CurrentLevelInfo.NormalStartRot, fp);
            continue;
        }

        // reverse start rot
        if (!_stricmp(string, "STARTROTREV")) {
            ReadReal(&CurrentLevelInfo.ReverseStartRot, fp);
            continue;
        }

        // start grid
        if (!_stricmp(string, "STARTGRID")) {
            fscanf(fp, "%d", &CurrentLevelInfo.NormalStartGrid);
            continue;
        }

        // reverse start grid
        if (!_stricmp(string, "STARTGRIDREV")) {
            fscanf(fp, "%d", &CurrentLevelInfo.ReverseStartGrid);
            continue;
        }

        // far clip
        if (!_stricmp(string, "FARCLIP")) {
            ReadReal(&CurrentLevelInfo.FarClip, fp);
            continue;
        }

        // fog start
        if (!_stricmp(string, "FOGSTART")) {
            ReadReal(&CurrentLevelInfo.FogStart, fp);
            continue;
        }

        // fog color
        if (!_stricmp(string, "FOGCOLOR")) {
            fscanf(fp, "%ld %ld %ld", &r, &g, &b);
            CurrentLevelInfo.FogColor = (r << 16) | (g << 8) | b;
            continue;
        }

        // vert fog start
        if (!_stricmp(string, "VERTFOGSTART")) {
            ReadReal(&CurrentLevelInfo.VertFogStart, fp);
            continue;
        }

        // vert fog end
        if (!_stricmp(string, "VERTFOGEND")) {
            ReadReal(&CurrentLevelInfo.VertFogEnd, fp);
            continue;
        }

        // world rgb percent
        if (!_stricmp(string, "WORLDRGBPER")) {
            fscanf(fp, "%ld", &CurrentLevelInfo.WorldRGBper);
            continue;
        }

        // model rgb percent
        if (!_stricmp(string, "MODELRGBPER")) {
            fscanf(fp, "%ld", &CurrentLevelInfo.ModelRGBper);
            continue;
        }

        // instance rgb percent
        if (!_stricmp(string, "INSTANCERGBPER")) {
            fscanf(fp, "%ld", &CurrentLevelInfo.InstanceRGBper);
            continue;
        }

        // mirror info
        if (!_stricmp(string, "MIRRORS")) {
            fscanf(fp, "%ld", &CurrentLevelInfo.MirrorType);
            ReadReal(&CurrentLevelInfo.MirrorMix, fp);
            ReadReal(&CurrentLevelInfo.MirrorIntensity, fp);
            ReadReal(&CurrentLevelInfo.MirrorDist, fp);
            continue;
        }

        // redbook track
        if (!_stricmp(string, "REDBOOK")) {
            fscanf(fp, "%ld %ld", &CurrentLevelInfo.RedbookStartTrack, &CurrentLevelInfo.RedbookEndTrack);
            continue;
        }

        // rocky ship shit
        if (!_stricmp(string, "ROCK")) {
            ReadReal(&CurrentLevelInfo.RockX, fp);
            ReadReal(&CurrentLevelInfo.RockZ, fp);
            ReadReal(&CurrentLevelInfo.RockTimeX, fp);
            ReadReal(&CurrentLevelInfo.RockTimeZ, fp);
            continue;
        }

        // shadow box subtraction
        if (!_stricmp(string, "SHADOWBOX")) {
            fscanf(fp, "%ld", &ShadowRgb);
            continue;
        }
    }

    fclose(fp);
    if (separateReverseInfo) {
        CurrentLevelInfo.ReverseStartPos = CurrentLevelInfo.NormalStartPos;
        CurrentLevelInfo.ReverseStartRot = CurrentLevelInfo.NormalStartRot;
        CurrentLevelInfo.ReverseStartGrid = CurrentLevelInfo.NormalStartGrid;
    }
}
static char LevelFilenameBuffer[MAX_PATH];
void FrTestLevelMetadata() {
    const auto saved = CurrentLevelInfo;
    const long savedShadow = ShadowRgb;
    auto directory = (std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() /
                      "tests/fixtures/level-reader").string();
    char name[] = "compat";
    LoadCurrentLevelInfo(name, directory.data());
    const bool valid = CurrentLevelInfo.NormalStartPos.v[0] == 42.5f &&
        CurrentLevelInfo.NormalStartPos.v[1] == -10 && CurrentLevelInfo.NormalStartPos.v[2] == 20 &&
        CurrentLevelInfo.ReverseStartPos.v[0] == -1 && CurrentLevelInfo.ReverseStartPos.v[2] == 3 &&
        CurrentLevelInfo.NormalStartRot == .5f && CurrentLevelInfo.ReverseStartRot == -.5f &&
        CurrentLevelInfo.FarClip == 12000 && CurrentLevelInfo.FogStart == 9000 &&
        CurrentLevelInfo.VertFogStart == -100 && CurrentLevelInfo.VertFogEnd == 200 &&
        CurrentLevelInfo.MirrorMix == .25f && CurrentLevelInfo.MirrorDist == 300 &&
        CurrentLevelInfo.RockX == 1 && CurrentLevelInfo.RockTimeZ == 4 &&
        !strcmp(CurrentLevelInfo.EnvStill, "gfx/envstill.bmp");
    CurrentLevelInfo = saved;
    ShadowRgb = savedShadow;
    if (!valid) throw std::runtime_error("Level metadata compatibility failed");
    puts("PASS Level metadata: case, escaped comments, comma-separated vectors and numeric prefixes");

    // A reverse folder may contain only some overrides, without a PAN file.
    const auto savedLevel = *GetLevelInfo(0);
    auto& level = *GetLevelInfo(0);
    strcpy_s(level.szDir, directory.c_str());
    strcpy_s(level.szName, "compat");
    level.TrackType = TRACK_TYPE_USER;
    level.ObtainFlags = LEVEL_AVAILABLE | LEVEL_REVERSE_AVAILABLE |
        LEVEL_MIRROR_AVAILABLE | LEVEL_MIRROR_REVERSE_AVAILABLE;
    bool reverseValid = DoesLevelReverseExist(0) && IsLevelTypeAvailable(0, false, true) &&
        IsLevelTypeAvailable(0, true, true);
    const auto savedTitle = gTitleScreenVars;
    const auto savedGameType = GameSettings.GameType;
    void TrackSelectReverseTrack();
    GameSettings.GameType = GAMETYPE_SINGLE;
    gTitleScreenVars.iLevelNum = 0;
    gTitleScreenVars.reverse = FALSE;
    TrackSelectReverseTrack();
    reverseValid &= gTitleScreenVars.reverse != FALSE;
    TrackSelectReverseTrack();
    reverseValid &= gTitleScreenVars.reverse == FALSE;
    const auto resolved = [&](const char* file, long flags) {
        return std::filesystem::path(FrPortableAssetPath(
            GetAnyLevelFilename(0, TRUE, const_cast<char*>(file), flags))).lexically_normal();
    };
    reverseValid &= resolved("inf", FILENAME_MAKE_BODY) == std::filesystem::path(directory) / "compat.inf";
    reverseValid &= resolved("override.inf", 0) == std::filesystem::path(directory) / "reversed/override.inf";
    LoadCurrentLevelInfo(name, directory.data(), TRUE);
    reverseValid &= CurrentLevelInfo.ReverseStartPos.v[0] == -1 && CurrentLevelInfo.ReverseStartRot == -.5f;
    char overrideName[] = "override";
    LoadCurrentLevelInfo(overrideName, directory.data(), TRUE);
    reverseValid &= CurrentLevelInfo.ReverseStartPos.v[0] == 123 &&
        CurrentLevelInfo.ReverseStartPos.v[2] == 789 && CurrentLevelInfo.ReverseStartRot == .25f &&
        CurrentLevelInfo.ReverseStartGrid == 2;
    // Flags alone must not enable an unsupported reverse layout.
    strcpy_s(level.szDir, (std::filesystem::path(directory) / "reversed").string().c_str());
    reverseValid &= !DoesLevelReverseExist(0) && !IsLevelReverseAvailable(0) &&
        !IsLevelMirrorReverseAvailable(0) && !IsLevelTypeAvailable(0, false, true);
    TrackSelectReverseTrack();
    reverseValid &= gTitleScreenVars.reverse == FALSE;
    gTitleScreenVars = savedTitle;
    GameSettings.GameType = savedGameType;
    level = savedLevel;
    CurrentLevelInfo = saved;
    ShadowRgb = savedShadow;
    if (!reverseValid) throw std::runtime_error("Reverse track compatibility failed");
    puts("PASS reverse tracks: folder detection, availability, partial overrides and reverse start metadata");
}
char* GetLevelFilename(char* filename, long flag) {
    return GetAnyLevelFilename(GameSettings.Level, (flag & FILENAME_GAME_SETTINGS) && GameSettings.Reversed,
                               filename, flag);
}
