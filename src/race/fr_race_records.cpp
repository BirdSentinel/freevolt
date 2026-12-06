#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h"
#include "system/fr_system_timing.h"
#include "level/fr_level_catalogue.h"
RECORD_ENTRY TrackRecords{};
long RecordLapFlag[MAX_RECORD_TIMES]{}, RecordRaceFlag[MAX_RECORD_TIMES]{};
void LoadTrackTimes(long level, long mirrored, long reversed) {
    long i;
    FILE* fp;
    RECORD_ENTRY* trackRecords;

    trackRecords = &TrackRecords;

    // set time defaults

    for (i = 0; i < MAX_SPLIT_TIMES; i++) {
        trackRecords->SplitTime[i] = MAX_LAP_TIME;
    }

    for (i = 0; i < MAX_RECORD_TIMES; i++) {
        trackRecords->RecordLap[i].Time = MAX_LAP_TIME;
        sprintf(trackRecords->RecordLap[i].Player, "----------------");
        sprintf(trackRecords->RecordLap[i].Car, "----------------");

        //      trackRecords->RecordRace[i].Time = MAKE_TIME(60, 0, 0);
        //      sprintf(trackRecords->RecordRace[i].Player, "----------------");
        //      sprintf(trackRecords->RecordRace[i].Car, "----------------");

        RecordLapFlag[i] = FALSE;
        RecordRaceFlag[i] = FALSE;
    }

    // read in record file

    //  if (mirrored)
    //      fp = fopen(GetAnyLevelFilename(gTitleScreenVars.iLevelNum, reversed, RECORDS_FILENAME_MIRRORED,
    //      FILENAME_GAME_SETTINGS), "rb");
    //  else
    //      fp = fopen(GetAnyLevelFilename(gTitleScreenVars.iLevelNum, reversed, RECORDS_FILENAME,
    //      FILENAME_GAME_SETTINGS), "rb");
    fp = fopen(GetGhostFilename(level, reversed, mirrored, "times"), "rb");
    if (!fp)
        return;

    fread(&TrackRecords, sizeof(TrackRecords), 1, fp);
    fclose(fp);
}
