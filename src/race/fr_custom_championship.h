#pragma once
#include <string>

class FrMenuHeader;
struct MENU;
constexpr int CUSTOM_CUP = 5;
void FrOpenExtras(FrMenuHeader* h);
long FrCustomCanRemoveTrack(FrMenuHeader* h = nullptr);
void FrCustomAddSelector(FrMenuHeader* h);
long FrCustomCycle(FrMenuHeader* h, unsigned input);
long FrCustomSelect();
const wchar_t* FrCustomCupName();
int FrCustomBotRating(int round);
int FrCustomResolvedBotRating(int round, int car);
int FrCustomPickBot(int round, int slot, int playerCar = -1);
std::string FrCustomExport();
void FrCustomImport(const std::string& data);


void FrCustomTest();
void FrCustomTestNetwork();
void FrCustomCheckRace(int round);

// True only while the championship editor owns the normal track selector.
extern long FrCustomSelectingTrack;

long FrCustomAvailable();
long FrCustomSelectorSelected(FrMenuHeader* h);
