#include "system/fr_system_engine.h"
#include "sound/fr_sound_effect_engine.h"
#include "race/fr_race_progression.h"
#include "race/fr_race_split_screen.h"
#include <ctype.h>
// cheat flags
long AllCars = FALSE;
long AllTracks = FALSE;
long AllWeapons = FALSE;
long AllowEditors = FALSE;
long AllowAllCameras = FALSE;
long SnailMode = FALSE;
long ChangeCars = FALSE;
long AllowUFO = FALSE;
long AllowCredits = FALSE;

#define NAME_CHEAT_LEN 12
#define NAME_CHEAT_XOR (char)0xff
#define NC(c) (c ^ NAME_CHEAT_XOR)

struct NAME_CHEAT_DATA {
    long* Flag;
    char Cheat[NAME_CHEAT_LEN];
};

NAME_CHEAT_DATA NameCheats[] = {
    {
        &AllCars,
        {NC('C'), NC('A'), NC('R'), NC('N'), NC('I'), NC('V'), NC('A'), NC('L'), 0},
    },
    {
        &AllTracks,
        {NC('T'), NC('R'), NC('A'), NC('C'), NC('K'), NC('E'), NC('R'), 0},
    },
    {
        &AllWeapons,
        {NC('S'), NC('A'), NC('D'), NC('I'), NC('S'), NC('T'), 0},
    },
    {
        &AllowEditors,
        {NC('M'), NC('A'), NC('K'), NC('E'), NC('I'), NC('T'), NC('G'), NC('O'), NC('O'), NC('D'), 0},
    },
    {
        &AllowAllCameras,
        {NC('T'), NC('V'), NC('T'), NC('I'), NC('M'), NC('E'), 0},
    },
    {
        &SnailMode,
        {NC('D'), NC('R'), NC('I'), NC('N'), NC('K'), NC('M'), NC('E'), 0},
    },
    {
        &ChangeCars,
        {NC('C'), NC('H'), NC('A'), NC('N'), NC('G'), NC('E'), NC('L'), NC('I'), NC('N'), NC('G'), 0},
    },
    {
        &AllowUFO,
        {NC('U'), NC('R'), NC('C'), NC('O'), 0},
    },
    {NULL}};

long CheckNameCheats(char* name) {
    // Local multiplayer names are always literal, including legacy cheat names.
    if (FrSplitInput.active) return FALSE;
    // loop thru all cheats
    for (long i = 0; NameCheats[i].Flag; i++) {
        for (long j = 0; j < NAME_CHEAT_LEN; j++) {
            // check for end of cheat string
            if (!NameCheats[i].Cheat[j] && !name[j]) {
                *NameCheats[i].Flag = TRUE;
                FrRefreshUnlocks();
#ifdef OLD_AUDIO
                PlaySfx(SFX_HONK, SFX_MAX_VOL, SFX_CENTRE_PAN, SFX_SAMPLE_RATE, 0x7fffffff);
#else
                g_SoundEngine.Play2DSound(EFFECT_HonkGood, FALSE);
#endif
                return TRUE;
            }

            // check this char
            if (!name[j] || (toupper((unsigned char)name[j]) ^ NAME_CHEAT_XOR) != NameCheats[i].Cheat[j])
                break;
        }
    }

    // none found
    return FALSE;
}
