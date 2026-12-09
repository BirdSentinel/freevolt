#include "vehicle/fr_vehicle_options.h"
#include <map>
#include <vector>
#include <cstdlib>
#include "system/fr_system_content.h"
#include "system/fr_system_engine_headers.h"
#include "ui/fr_ui_menu_text.h"
#include "race/fr_race_boat.h"
FrCarOptions& FrCarOptionsFor(long car) {
    static std::map<long, FrCarOptions> options;
    return options[car];
}

long FrResolveBotRating(long rating, long playerCar) {
    return rating == FR_BOT_RATING_PLAYER && playerCar >= 0 && playerCar < NCarTypes
        ? CarInfo[playerCar].Rating : rating;
}
const wchar_t* FrBotRatingLabel(long rating) {
    if (rating == FR_BOT_RATING_PLAYER) return L"Same as player";
    return rating < 0 ? L"Any" : TEXT_TABLE(TEXT_CAR_RATING_ROOKIE + rating);
}
long FrCycleBotRating(long rating, long direction) {
    for (int n = 0; n < CAR_NRATINGS + 2; ++n) {
        rating = (rating + 2 + (direction < 0 ? CAR_NRATINGS + 1 : 1)) % (CAR_NRATINGS + 2) - 2;
        if (rating < 0) return rating;
        for (long car = 0; car < NCarTypes; ++car)
            if (CarInfo[car].Rating == rating && FrCarOptionsFor(car).cpuSelectable) return rating;
    }
    return FR_BOT_RATING_PLAYER;
}

long FrRaceBotEligible(long car) {
    if (car < 0 || car >= NCarTypes || !FrCarInstalled(car) || !FrCarOptionsFor(car).cpuSelectable)
        return FALSE;
    // Boat Racing fields boats only; boats never join other races.
    if (!FrCarMatchesRaceKind(car))
        return FALSE;
    switch (car) {
        case CARID_TROLLEY: case CARID_KEY1: case CARID_KEY2: case CARID_KEY3:
        case CARID_KEY4: case CARID_ROTOR: case CARID_PANGA: case CARID_UFO: case CARID_MYSTERY:
            return FALSE;
        default: return TRUE;
    }
}
long FrPickRaceBot(long rating, long playerCar, const long* used, long count) {
    rating = FrResolveBotRating(rating, playerCar);
    std::vector<long> candidates;
    long fewest = count + 1;
    for (long car = 0; car < NCarTypes; ++car) {
        if (!FrRaceBotEligible(car) || (rating >= 0 && CarInfo[car].Rating != rating)) continue;
        long occurrences = 0;
        for (long i = 0; i < count; ++i) occurrences += used[i] == car;
        if (occurrences < fewest) { candidates.clear(); fewest = occurrences; }
        if (occurrences == fewest) candidates.push_back(car);
    }
    // Scarce installations can still fill a grid with their player's car.
    return candidates.empty() ? playerCar : candidates[rand() % candidates.size()];
}
