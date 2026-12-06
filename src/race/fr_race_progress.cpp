#include "system/fr_system_content.h"
#include "system/fr_system_asset_scope.h"
#include "vehicle/fr_vehicle_catalogue.h"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <string>
#include <stdexcept>
#include "system/fr_system_engine_headers.h"
#include "race/fr_race_progression.h"
extern std::string FrSaveRoot;
static long activeArena = -1;
static STAR_LIST baseArenaStars{};
static bool ValidStars(const STAR_LIST& stars) {
    if (stars.NumFound < 0 || stars.NumFound > MAX_STAR_LIST || stars.NumTotal < stars.NumFound ||
        stars.NumTotal > MAX_STAR_LIST)
        return false;
    for (int i = 0; i < stars.NumFound; ++i) {
        if (stars.ID[i] < 0 || stars.ID[i] >= stars.NumTotal)
            return false;
        for (int j = 0; j < i; ++j)
            if (stars.ID[j] == stars.ID[i])
                return false;
    }
    return true;
}
static std::filesystem::path ArenaPath(long level) {
    return std::filesystem::path(FrSaveRoot) / "stunts" / (std::string(GetLevelInfo(level)->szName) + ".dat");
}
int FrTrainingCompleted() {
    // Custom arenas have independent progress; only the original arena unlocks
    // Clockwork Carnage. An uninitialized/empty star list is not completion.
    const auto& stars = activeArena >= 0 ? baseArenaStars : StarList;
    return stars.NumTotal > 0 && stars.NumFound == stars.NumTotal && ValidStars(stars);
}
void FrLeaveStuntArena() {
    if (activeArena >= 0) {
        StarList = baseArenaStars;
        activeArena = -1;
    }
}
void FrEnterStuntArena(long level) {
    FrLeaveStuntArena();
    if (level == LEVEL_STUNT_ARENA)
        return;
    baseArenaStars = StarList;
    activeArena = level;
    StarList = {};
    std::ifstream f(ArenaPath(level), std::ios::binary);
    STAR_LIST stars{};
    if (f.read(reinterpret_cast<char*>(&stars), sizeof(stars)) && ValidStars(stars) &&
        stars.Checksum == GetMemChecksum(&stars.NumFound, sizeof(stars) - sizeof(long)))
        StarList = stars;
    const long count = CountFileStars(level);
    if (count != StarList.NumTotal)
        StarList = {};
    StarList.NumTotal = count;
}
long FrStuntPreviewFound = 0, FrStuntPreviewTotal = 0;
void FrPreviewStuntArena(long level) {
    STAR_LIST stars{};
    if (level == LEVEL_STUNT_ARENA)
        stars = activeArena >= 0 ? baseArenaStars : StarList;
    else {
        std::ifstream f(ArenaPath(level), std::ios::binary);
        if (!f.read(reinterpret_cast<char*>(&stars), sizeof(stars)) || !ValidStars(stars) ||
            stars.Checksum != GetMemChecksum(&stars.NumFound, sizeof(stars) - sizeof(long)))
            stars = {};
    }
    FrStuntPreviewTotal = CountFileStars(level);
    FrStuntPreviewFound = stars.NumTotal == FrStuntPreviewTotal ? stars.NumFound : 0;
}
// Desktop persistence for the original PC settings.cpp LevelSecrets/StarList.
void FrSaveProgress() {
    if (!FrStockContentComplete) return;
    FrRefreshUnlocks();
    std::filesystem::create_directories(FrSaveRoot);
    auto target = std::filesystem::path(FrSaveRoot) / "progress.dat", temporary = target;
    temporary += ".tmp";
    LevelSecrets.Checksum = GetMemChecksum(LevelSecrets.LevelFlag, sizeof(LevelSecrets.LevelFlag));
    StarList.Checksum = GetMemChecksum(&StarList.NumFound, sizeof(StarList) - sizeof(long));
    std::ofstream f(temporary, std::ios::binary | std::ios::trunc);
    const unsigned magic = 0x31505646;
    auto extraTarget = std::filesystem::path(FrSaveRoot) / "custom-progress.txt", extraTemp = extraTarget;
    extraTemp += ".tmp";
    {
        std::ofstream extra(extraTemp);
        for (int i = LEVEL_ROOFTOPS; i < GameSettings.LevelNum; ++i)
            extra << std::quoted(FrPortableAssetPath(GetLevelInfo(i)->szDir)) << ' ' << FrLevelSecretFlags(i) << '\n';
        extra.close();
        if (!extra || !MoveFileExW(extraTemp.c_str(), extraTarget.c_str(),
                                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Cannot save custom track progress");
    }
    STAR_LIST storedStars = StarList;
    if (activeArena >= 0) {
        auto arena = ArenaPath(activeArena), temp = arena;
        temp += ".tmp";
        std::filesystem::create_directories(arena.parent_path());
        std::ofstream output(temp, std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char*>(&StarList), sizeof(StarList));
        output.close();
        if (!output ||
            !MoveFileExW(temp.c_str(), arena.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Cannot save stunt arena progress");
        storedStars = baseArenaStars;
        storedStars.Checksum = GetMemChecksum(&storedStars.NumFound, sizeof(storedStars) - sizeof(long));
    }
    f.write((const char*)&magic, sizeof(magic));
    f.write((const char*)&LevelSecrets, sizeof(LevelSecrets));
    f.write((const char*)&storedStars, sizeof(storedStars));
    f.close();
    if (!f ||
        !MoveFileExW(temporary.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Cannot save game progress");
}
void FrLoadProgress() {
    if (!FrStockContentComplete) { FrRefreshUnlocks(); return; }
    std::ifstream f(std::filesystem::path(FrSaveRoot) / "progress.dat", std::ios::binary);
    unsigned magic = 0;
    LEVEL_SECRETS secrets{};
    STAR_LIST stars{};
    if (!f.read((char*)&magic, sizeof(magic)) || magic != 0x31505646 ||
        !f.read((char*)&secrets, sizeof(secrets)) || !f.read((char*)&stars, sizeof(stars)))
        return;
    if (secrets.Checksum != GetMemChecksum(secrets.LevelFlag, sizeof(secrets.LevelFlag)) ||
        stars.Checksum != GetMemChecksum(&stars.NumFound, sizeof(stars) - sizeof(long)))
        return;
    if (stars.NumFound < 0 || stars.NumFound > MAX_STAR_LIST || stars.NumTotal < stars.NumFound ||
        stars.NumTotal > MAX_STAR_LIST)
        return;
    for (int i = 0; i < stars.NumFound; ++i) {
        if (stars.ID[i] < 0 || stars.ID[i] >= stars.NumTotal)
            return;
        for (int j = 0; j < i; ++j)
            if (stars.ID[j] == stars.ID[i])
                return;
    }
    LevelSecrets = secrets;
    StarList = stars;
    {
        std::ifstream extra(std::filesystem::path(FrSaveRoot) / "custom-progress.txt");
        std::string path;
        long flags;
        while (extra >> std::quoted(path) >> flags) {
            long level = GetLevelNum(path.data());
            if (level >= LEVEL_ROOFTOPS)
                FrLevelSecretFlags(level) = flags & 127;
        }
    }
    // Older PC saves predate the stock Rooftops slot. Preserve an earned Silver cup
    // when enabling DC rules, without granting its race, trial or star objectives.
    bool silverCompleted = true;
    for (long level = 0; level < LEVEL_NCUP_LEVELS; ++level)
        if (GetLevelInfo(level)->LevelClass == RACE_CLASS_SILVER && !IsSecretCupCompleted(level))
            silverCompleted = false;
    if (silverCompleted) SetSecretCupCompleted(LEVEL_ROOFTOPS);
    FrRefreshUnlocks();
}
void FrTestProgress() {
    const auto savedRoot = FrSaveRoot;
    FrSaveRoot = "build/progress-test";
    const auto originalSecrets = LevelSecrets;
    const auto originalStars = StarList;
    SetSecretFoundPractiseStars(0);
    SetCupCompleted(RACE_CLASS_BRONZE);
    StarList.NumTotal = 20;
    StarList.NumFound = 2;
    StarList.ID[0] = 3;
    StarList.ID[1] = 7;
    long extra = GameSettings.LevelNum > LEVEL_NSHIPPED_LEVELS ? LEVEL_NSHIPPED_LEVELS : -1;
    long oldExtra = extra >= 0 ? FrLevelSecretFlags(extra) : 0;
    if (extra >= 0) {
        SetSecretWonSingleRace(extra);
        SetSecretFoundPractiseStars(extra);
    }
    FrSaveProgress();
    memset(&LevelSecrets, 0, sizeof(LevelSecrets));
    memset(&StarList, 0, sizeof(StarList));
    if (extra >= 0)
        FrLevelSecretFlags(extra) = 0;
    FrLoadProgress();
    if (extra >= 0) {
        if (!IsSecretWonSingleRace(extra) || !IsSecretFoundPractiseStars(extra))
            throw std::runtime_error("Custom progress roundtrip failed");
        FrLevelSecretFlags(extra) = oldExtra;
    }
    if (!IsSecretFoundPractiseStars(0) || !IsCupCompleted(RACE_CLASS_BRONZE) || StarList.NumFound != 2 ||
        StarList.ID[1] != 7)
        throw std::runtime_error("Progress roundtrip failed");
    LevelSecrets = originalSecrets;
    StarList = originalStars;
    FrSaveRoot = savedRoot;
    FrRefreshUnlocks();
    puts("PASS original practice/cup/star progress persistence");
}

void FrTestUnlocks() {
    const auto oldMode = GameSettings.GameType;
    GameSettings.GameType = GAMETYPE_SINGLE;
    const auto oldRoot = FrSaveRoot;
    const auto oldSecrets = LevelSecrets;
    const auto oldStars = StarList;
    FrSaveRoot = "build/unlocks-test";
    AllCars = AllTracks = AllowUFO = FALSE;
    memset(&LevelSecrets, 0, sizeof(LevelSecrets));
    memset(&StarList, 0, sizeof(StarList));
    FrRefreshUnlocks();
    if (FrTrainingCompleted()) throw std::runtime_error("Empty arena unlocked Clockwork");
    StarList.NumTotal = 20;
    StarList.NumFound = 19;
    for (int i = 0; i < 20; ++i) StarList.ID[i] = char(i);
    if (FrTrainingCompleted()) throw std::runtime_error("Incomplete arena unlocked Clockwork");
    StarList.NumFound = 20;
    if (!FrTrainingCompleted()) throw std::runtime_error("Completed arena did not unlock Clockwork");
    FrSaveProgress();
    StarList = {};
    FrLoadProgress();
    if (!FrTrainingCompleted()) throw std::runtime_error("Clockwork unlock did not survive reload");
    StarList = {};
    long cars = 0, tracks = 0;
    // The eight-car starting roster applies to shipped cars; installed add-ons are independently selectable.
    for (int i = 0; i < CARID_BIGVOLT; ++i)
        if (CarInfo[i].Selectable)
            ++cars;
    for (int i = CARID_NTYPES; i < NCarTypes; ++i)
        if (!CarInfo[i].Selectable)
            throw std::runtime_error("Installed add-on car unexpectedly locked");
    for (int i = 0; i < LEVEL_NCUP_LEVELS; ++i) {
        if (!IsLevelSelectable(i))
            throw std::runtime_error("Stock race track missing from selection");
        if (IsLevelAvailable(i))
            ++tracks;
    }
    if (cars != 8 || tracks != 4 || !IsLevelAvailable(LEVEL_SUPERMARKET2) ||
        IsLevelAvailable(LEVEL_TOYWORLD1))
        throw std::runtime_error("Incorrect PC starting roster");
    if (CarInfo[CARID_CANDY].Selectable)
        throw std::runtime_error("Cup reward unlocked at startup");
    SetCupCompleted(RACE_CLASS_BRONZE);
    FrRefreshUnlocks();
    if (!CarInfo[CARID_CANDY].Selectable || !IsLevelAvailable(LEVEL_TOYWORLD1) ||
        IsLevelAvailable(LEVEL_NEIGHBOURHOOD2))
        throw std::runtime_error("Bronze reward did not unlock exactly silver content");
    for (int i = 0; i < LEVEL_NCUP_LEVELS; ++i)
        if (GetLevelInfo(i)->LevelClass == RACE_CLASS_BRONZE) {
            SetSecretWonSingleRace(i);
            SetSecretFoundPractiseStars(i);
            SetSecretBeatTimeTrial(i);
        }
    FrRefreshUnlocks();
    if (!CarInfo[CARID_MOUSE].Selectable || !CarInfo[CARID_GENGHIS].Selectable ||
        !IsLevelReverseAvailable(LEVEL_NEIGHBOURHOOD1) || IsLevelMirrorAvailable(LEVEL_NEIGHBOURHOOD1))
        throw std::runtime_error("Single/practice/trial rewards missing");
    for (int i = 0; i < LEVEL_NCUP_LEVELS; ++i)
        if (GetLevelInfo(i)->LevelClass == RACE_CLASS_BRONZE)
            SetSecretBeatTimeTrialReverse(i);
    FrRefreshUnlocks();
    if (!IsLevelMirrorAvailable(0) || IsLevelMirrorReverseAvailable(0))
        throw std::runtime_error("Reverse trial reward incorrect");
    for (int i = 0; i < LEVEL_NCUP_LEVELS; ++i)
        if (GetLevelInfo(i)->LevelClass == RACE_CLASS_BRONZE)
            SetSecretBeatTimeTrialMirror(i);
    FrSaveProgress();
    memset(&LevelSecrets, 0, sizeof(LevelSecrets));
    FrRefreshUnlocks();
    FrLoadProgress();
    if (!CarInfo[CARID_CANDY].Selectable || !IsLevelMirrorReverseAvailable(0) ||
        !IsLevelAvailable(LEVEL_TOYWORLD1))
        throw std::runtime_error("Saved unlocks not restored");
    char bad[] = "TRACKERx", track[] = "tracker", car[] = "CaRnIvAl";
    if (CheckNameCheats(bad) || !CheckNameCheats(track) || !CheckNameCheats(car))
        throw std::runtime_error("Name cheat matching failed");
    for (int i = 0; i < LEVEL_NCUP_LEVELS; ++i)
        if (!IsLevelTypeAvailable(i, TRUE, TRUE))
            throw std::runtime_error("TRACKER did not unlock track variants");
    for (int i = 0; i < NCarTypes; ++i)
        if (!CarInfo[i].Selectable)
            throw std::runtime_error("CARNIVAL did not unlock car");
    // Cheat unlocks are session-only and must not forge earned progress.
    FrSaveProgress();
    AllCars = AllTracks = AllowUFO = FALSE;
    memset(&LevelSecrets, 0, sizeof(LevelSecrets));
    FrLoadProgress();
    FrRefreshUnlocks();
    if (CarInfo[CARID_COUGAR].Selectable || IsLevelAvailable(LEVEL_NEIGHBOURHOOD2))
        throw std::runtime_error("Cheats contaminated permanent progress");
    LevelSecrets = oldSecrets;
    StarList = oldStars;
    FrSaveRoot = oldRoot;
    GameSettings.GameType = oldMode;
    FrRefreshUnlocks();
    puts("PASS PC defaults, cup/single/practice/trial unlocks, variants, save/reload, exact name cheats and "
         "session-only override");
}

void FrTestDreamcastCup() {
    auto require = [](bool condition, const char* message) {
        if (!condition) throw std::runtime_error(message);
    };
    require(FrStockContentComplete && DoesLevelExist(LEVEL_ROOFTOPS), "Dreamcast test content missing");
    const auto oldSecrets = LevelSecrets;
    const auto oldRoot = FrSaveRoot;
    const long oldRoof = FrLevelSecretFlags(LEVEL_ROOFTOPS);
    const std::string roofDirectory = GetLevelInfo(LEVEL_ROOFTOPS)->szDir;
    auto installedRoof = [&](bool installed) {
        strcpy_s(GetLevelInfo(LEVEL_ROOFTOPS)->szDir,
                 installed ? roofDirectory.c_str() : "D:\\build\\missing-rooftops-auto-test");
    };
    FrSaveRoot = "build/dreamcast-progress-test";
    LevelSecrets = {};
    FrLevelSecretFlags(LEVEL_ROOFTOPS) = 0;
    AllCars = AllTracks = FALSE;
    installedRoof(false);
    FrApplyDreamcastCup();
    require(GetLevelNum(const_cast<char*>("roof")) == LEVEL_ROOFTOPS &&
        GetLevelInfo(LEVEL_ROOFTOPS)->TrackType == TRACK_TYPE_RACE, "Rooftops must have a stable stock ID");
    require(!IsLevelSelectable(LEVEL_ROOFTOPS), "PC mode exposes Rooftops");
    require(CupData[RACE_CLASS_SILVER].Level[0].Num == LEVEL_TOYWORLD1 &&
        CupData[RACE_CLASS_GOLD].Level[1].Num == LEVEL_TOYWORLD1, "PC cup routes changed");
    for (long car = CARID_BIGVOLT; car < CARID_NTYPES; ++car)
        require(FrCarInstalled(car) && FrCarParameters(car) == std::string(CarDirs[car]) + "\\parameters.txt",
                "Dreamcast car classified as custom or missing");
    require(CarInfo[CARID_BOSSVOLT].ObtainMethod == CAR_OBTAIN_CHAMPIONSHIP &&
            !CarInfo[CARID_BOSSVOLT].Selectable && !CarInfo[CARID_SHOCKER].Selectable,
            "Dreamcast reward cars must start locked");
    SetCupCompleted(RACE_CLASS_BRONZE);
    installedRoof(true);
    FrApplyDreamcastCup();
    require(!CarInfo[CARID_BOSSVOLT].Selectable && IsLevelAvailable(LEVEL_ROOFTOPS),
            "Bronze cup must unlock Rooftops but not the Silver car reward");
    require(CupData[RACE_CLASS_SILVER].Level[0].Num == LEVEL_ROOFTOPS &&
        CupData[RACE_CLASS_SILVER].Level[0].Laps == 4 &&
        CupData[RACE_CLASS_GOLD].Level[1].Num == LEVEL_ROOFTOPS &&
        CupData[RACE_CLASS_GOLD].Level[1].Laps == 5 && CupData[RACE_CLASS_GOLD].Level[1].Mir &&
        CupData[RACE_CLASS_SPECIAL].Level[2].Laps == 8, "Dreamcast cup routes mismatch expected layout");
    for (long level = 0; level < LEVEL_NCUP_LEVELS; ++level)
        if (GetLevelInfo(level)->LevelClass == RACE_CLASS_SILVER)
            SetSecretBeatTimeTrial(level);
    require(!IsCupBeatTimeTrials(RACE_CLASS_SILVER), "DC time trials ignored Rooftops");
    installedRoof(false);
    FrApplyDreamcastCup();
    require(IsCupBeatTimeTrials(RACE_CLASS_SILVER), "PC time trials incorrectly require Rooftops");
    installedRoof(true);
    SetSecretBeatTimeTrial(LEVEL_ROOFTOPS);
    SetSecretFoundPractiseStars(LEVEL_ROOFTOPS);
    SetSecretWonSingleRace(LEVEL_ROOFTOPS);
    FrApplyDreamcastCup();
    require(IsCupBeatTimeTrials(RACE_CLASS_SILVER) && IsLevelReverseAvailable(LEVEL_ROOFTOPS),
            "Rooftops trial completion failed to unlock reverse tracks");
    require(CarInfo[CARID_SHOCKER].Selectable, "Silver time trials did not unlock the Dreamcast car");
    SetCupCompleted(RACE_CLASS_SILVER);
    FrRefreshUnlocks();
    require(CarInfo[CARID_BOSSVOLT].Selectable, "Silver championship did not unlock Boss Volt");
    // Simulate an existing PC save without the newly introduced Rooftops cup bit.
    FrLevelSecretFlags(LEVEL_ROOFTOPS) &= ~LEVEL_SECRET_CUP_COMPLETED;
    FrSaveProgress();
    FrLevelSecretFlags(LEVEL_ROOFTOPS) = 0;
    LevelSecrets = {};
    FrLoadProgress();
    require(IsSecretBeatTimeTrial(LEVEL_ROOFTOPS) && IsSecretFoundPractiseStars(LEVEL_ROOFTOPS) &&
        IsSecretWonSingleRace(LEVEL_ROOFTOPS) && IsCupCompleted(RACE_CLASS_BRONZE) &&
        IsCupCompleted(RACE_CLASS_SILVER) && CarInfo[CARID_BOSSVOLT].Selectable,
        "Dreamcast and existing PC progress failed to persist together");
    installedRoof(false);
    FrApplyDreamcastCup();
    require(CupData[RACE_CLASS_SPECIAL].Level[2].Laps == 10 && !IsLevelSelectable(LEVEL_ROOFTOPS),
            "Missing Rooftops failed to restore PC rules");
    installedRoof(true);
    LevelSecrets = oldSecrets;
    FrLevelSecretFlags(LEVEL_ROOFTOPS) = oldRoof;
    FrSaveRoot = oldRoot;
    FrApplyDreamcastCup();
    puts("PASS Dreamcast stock IDs, cup routes, unlocks, Rooftops objectives, progress persistence and PC restoration");
}
