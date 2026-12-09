#pragma once
#pragma push_macro("bool")
#undef bool
#include <string>
#include <vector>
struct PlayerStruct;
struct object_def;
namespace fr_online {
struct Member {
    unsigned id = 0;
    std::string name, car;
    int skin = 0;
    bool ready = false, loaded = false, bot = false;
};
const std::vector<Member>& members();
const std::string& status();
bool connected();
bool active();
bool host();
bool racing();
bool simulate();
bool loading();
bool requestPickup(unsigned type, unsigned count);
void setDebugMode(bool enabled);
void debugBots(bool add, int countOrSlot);
bool debugBotPickup(int slot, unsigned type, unsigned count);
unsigned localId();
int ping();
void setRoomOptions(const std::string&, unsigned, bool);
const std::string& roomName();
unsigned roomLimit();
bool battleRoom();
unsigned gameMode();
bool stuntRoom();
bool championshipRoom();
bool boatRoom();
bool championshipInProgress();
void prepareRaceTransition();
void selectMode(unsigned mode, unsigned cup = 1);
std::string modeName();
unsigned championshipPoints(unsigned id);
bool stuntActive();
long stuntScore(const PlayerStruct*);
long stuntRank(const PlayerStruct*);
long stuntSeconds();
long stuntMilliseconds();
bool stuntHasStar(const PlayerStruct*, long);
void collectStuntStar(PlayerStruct*, long);
void editRoom();
void updateRoomSettings();
void updateCar();
std::string roomSettings();
void hostRoom();
bool validAddress(const std::string& address);
void join(const std::string& address);
void leave();
void pump();
void ready(bool);
bool canStart();
bool start();
void prepareRace();
void raceLoaded();
void raceFrame();
void afterRaceFrame();
bool remoteObject(object_def*);
void syncRemote(object_def*);
void afterPhysicsStep();
void readLocal(PlayerStruct*);
void readRemote(PlayerStruct*);
void returnLobby();
void returnFrontend();
void returnWaitingRoom();
bool openFinishedReplayMenu();
bool waitingForRace();
void setStatus(const std::string&);
// Called by the original UI adapters.
void showLobby();
void openMenu();
void showWaitingRoom();
bool textActive();
void textChar(unsigned);
void configureUi(bool persistent);
void resetBattleNotice();
void drawBattleNotice();
bool hostClosing();
int roomTrack();
unsigned roomLaps();
std::string displayTrack();
std::string displayCar(const std::string& car);
unsigned roomHumanCount();
bool roomBots();
void setRoomBots(bool enabled);
unsigned roomBattleSeconds();
int roomRating();
bool contentUnlocked();
void setMenuContentAccess(bool enabled);
bool carSelectable(int car);
bool carAllowed(int car);
bool memberCarAllowed(const Member& member);
void changeRoomRules(unsigned limit, unsigned laps, unsigned seconds, int rating);
bool multiplayerOptionsVisible();
bool lanBrowserVisible();
void configure(int argc, char** argv);
void testAction(const char*);
bool testing();
bool testComplete();
void finishTest();
} // namespace fr_online
#pragma pop_macro("bool")
