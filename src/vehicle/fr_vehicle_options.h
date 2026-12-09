#pragma once
// Optional car-format features; independent of the legacy engine ABI.
struct FrCarOptions {
    long cpuSelectable = 1, statistics = 0;
    char engine[256]{}, servo[256]{}, honk[256]{};
    long camera = 0, useDefault = 1, fixedOffset = 1, fixedLook = 1;
    float hood[3]{}, rear[3]{}, hoodLook = .05f, rearLook = .05f;
    // "BOAT 1" in parameters.txt: boat physics, only selectable in Boat Racing.
    long boat = 0;
};
FrCarOptions& FrCarOptionsFor(long car);

constexpr long FR_BOT_RATING_PLAYER = -2;
long FrResolveBotRating(long rating, long playerCar);
const wchar_t* FrBotRatingLabel(long rating);
long FrCycleBotRating(long rating, long direction);

long FrRaceBotEligible(long car);
long FrPickRaceBot(long rating, long playerCar, const long* used, long count);
