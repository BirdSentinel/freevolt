#pragma once
int FrGetBattleBotRoute(int slot, float* points, int capacity);
struct PlayerStruct;
struct FrBattleBotStats {
    unsigned nodes = 0, edges = 0, plans = 0, chase = 0, flee = 0, transfers = 0, humanSteals = 0,
             recoveries = 0;
    unsigned retainedRoutes = 0, escapeLoops = 0, orbitRecoveries = 0;
    unsigned pickupPlans = 0, pickups = 0, weaponUses = 0, finishedCarrierSteals = 0;
    float maxPlanMs = 0, maxFramePlanMs = 0;
    unsigned maxFramePlans = 0, deferredPlans = 0;
    unsigned fleeRoutes = 0;
    float fleeRouteLength = 0;
    float driftSeconds = 0;
    float cornerAssistSeconds = 0, wallBrakeSeconds = 0, chaseBoostSeconds = 0;
    float chaseTravel = 0, fleeTravel = 0;
    float driveSeconds = 0, brakeSeconds = 0, slowSeconds = 0, reverseSeconds = 0, assistSeconds = 0;
};
void FrPrepareBattleBots();
bool FrControlBattleBot(PlayerStruct* player);
bool FrIsBattleBot(PlayerStruct* player);
FrBattleBotStats FrGetBattleBotStats();
void FrPlaceBattleBotTest(PlayerStruct* player);

struct object_def;
object_def* FrGetActiveBattleStar();

void FrSetBattleBotDebug(int mode, int slot = -1);
void FrDrawBattleBotDebug();
