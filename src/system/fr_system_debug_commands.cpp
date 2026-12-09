#include "system/fr_system_debug_window.h"
#include "system/fr_system_debug_completion.h"
#include "nav/fr_nav_battle_bots.h"
#include "system/fr_system_race_debug.h"
#include "network/fr_network_session.h"
#include "vehicle/fr_vehicle_skins.h"
#include <filesystem>
#include <sstream>
#include <cstdio>
#include <cctype>
#include "system/fr_system_engine_headers.h"
#include "ui/fr_ui_title_screen.h"
#undef bool
extern const char* FrCarParameters(long);
void FrDebugCommand(const std::string& command, bool racing) {
    if (FrRaceDebugCommand(command, racing))
        return;
    std::istringstream stream(command);
    std::string verb, folder, extra;
    stream >> verb >> folder;
    // The old car names stay as aliases of the vehicle commands.
    if (verb == "/cars")
        verb = "/vehicles";
    if (verb == "/switchcar")
        verb = "/switchvehicle";
    if (verb == "/finishrace") {
        if (!folder.empty()) {
            puts("Usage: /finishrace");
            return;
        }
        if (!racing || !PLR_LocalPlayer || ReplayMode || fr_online::active() ||
            (GameSettings.GameType != GAMETYPE_SINGLE && GameSettings.GameType != GAMETYPE_CHAMPIONSHIP)) {
            puts("[WARNING] /finishrace requires an offline Single Race or Championship race.");
            return;
        }
        std::vector<FrPlayer*> unfinished;
        unsigned long finishTime = Max(1UL, TotalRaceTime);
        for (auto* player = PLR_PlayerHead; player; player = player->next) {
            if (player->type != PLAYER_CPU && player->type != PLAYER_LOCAL)
                continue;
            if (player->RaceFinishTime)
                finishTime = Max(finishTime, player->RaceFinishTime);
            else
                unfinished.push_back(player);
        }
        // Preserve already finished results; simulate the rest in their current
        // race order, with distinct times even before the starting countdown.
        std::stable_sort(unfinished.begin(), unfinished.end(), [](const FrPlayer* a, const FrPlayer* b) {
            return a->RacePosition < b->RacePosition;
        });
        for (auto* player : unfinished) {
            finishTime += 1000;
            player->car.Laps = GameSettings.NumberOfLaps;
            SetPlayerFinished(player, finishTime);
        }
        printf("Race finished: simulated %zu drivers using current standings.\n", unfinished.size());
        return;
    }
    if (verb == "/pickup" || verb == "/pickups" || verb == "/botpickup") {
        int bot = -1;
        if (verb == "/botpickup") {
            try {
                size_t used;
                bot = std::stoi(folder, &used);
                if (used != folder.size() || bot < 0 || bot >= MAX_NUM_PLAYERS)
                    throw 0;
            } catch (...) {
                puts("Usage: /botpickup <slot> <pickup name> <1..99>; /bots lists slots");
                return;
            }
            stream >> folder;
        }
        const auto& names = fr::debug::pickupNames;
        auto list = [&]() {
            puts("Pickups: shockwave, firework, fireworks, bomb, waterbomb, electropulse, oil, ball, turbo, "
                 "clone, global");
        };
        if (verb == "/pickups") {
            list();
            return;
        }
        for (char& c : folder)
            c = char(std::tolower(static_cast<unsigned char>(c)));
        if (folder == "fireworkpack" || folder == "rockets")
            folder = "fireworks";
        if (folder == "rocket")
            folder = "firework";
        if (folder == "puttybomb")
            folder = "bomb";
        if (folder == "oilslick")
            folder = "oil";
        if (folder == "chromeball")
            folder = "ball";
        if (folder == "battery")
            folder = "turbo";
        int type = -1;
        for (int i = 0; i < PICKUP_NTYPES; ++i)
            if (folder == names[i])
                type = i;
        std::string amount;
        int count = 0;
        if (stream >> amount) {
            try {
                size_t used = 0;
                count = std::stoi(amount, &used);
                if (used != amount.size())
                    count = 0;
            } catch (...) {
                count = 0;
            }
        }
        if (type < 0 || count < 1 || count > 99 || (stream >> extra)) {
            puts("Usage: /pickup <name> <1..99> (replaces your current pickup supply)");
            list();
            return;
        }
        if (!racing || !PLR_LocalPlayer || ReplayMode || PLR_LocalPlayer->RaceFinishTime) {
            puts("[WARNING] /pickup requires an active race and a local player.");
            return;
        }
        if (bot >= 0) {
            if (!FrDebugIsBot(bot)) {
                puts("[WARNING] No active bot in that slot.");
                return;
            }
            if (fr_online::active()) {
                if (!fr_online::debugBotPickup(bot, type, count)) {
                    puts("[WARNING] Only the debug host can give bots pickups.");
                    return;
                }
            } else
                GivePickupToPlayer(&Players[bot], type, count);
            printf("Bot %d: %s x%d\n", bot, names[type], count);
            return;
        }
        if (fr_online::active()) {
            if (!fr_online::requestPickup(type, count)) {
                puts("[WARNING] Online race is not ready for pickups.");
                return;
            }
        } else
            GivePickupToPlayer(PLR_LocalPlayer, type, count);
        printf("Pickup %s: %d%s\n", names[type], count,
               fr_online::active() && !fr_online::host() ? " (requested from host)" : "");
        return;
    }
    if (verb == "/help") {
        puts("/finishrace - finish offline Single Race or Championship using current standings");
        puts("/switchvehicle <vehicle folder> - switch offline vehicle or lobby selection\n/vehicles - list "
             "installed vehicle folders\n/pickup <name> <1..99> - set your pickup supply offline or online\n/pickups - list "
             "pickup names\n/botdebug on|off|nav|paths [slot] - show Battle Tag navigation and bot decisions "
             "(host)\n/noclip [on|off] - fly your vehicle through collisions\n/freecam [on|off] - detach camera "
             "(WASD, E/Q, arrows, Shift)\n/bots - list bot slots\n/addbot [1..16] - add bots (online: host "
             "only)\n/removebot <slot|all> - remove bots from this race (host)\n/botpickup <slot> <name> "
             "<1..99> - give a bot pickups (host)\n/botpaths [on|off] - show chosen targets and traveled "
             "paths\n/botpickups [on|off] - show pickup icons and counts above bots\n/clear - clear visible "
             "log\n/help - show commands");
        return;
    }
    if (verb == "/botdebug") {
        int mode = folder.empty() || folder == "on" ? 3
                   : folder == "off"                ? 0
                   : folder == "nav"                ? 1
                   : folder == "paths"              ? 2
                                                    : -1;
        int slot = -1;
        if (stream >> extra) {
            try {
                size_t used = 0;
                slot = std::stoi(extra, &used);
                if (used != extra.size() || slot < 0 || slot >= MAX_NUM_PLAYERS)
                    mode = -1;
            } catch (...) {
                mode = -1;
            }
            if (stream >> extra)
                mode = -1;
        }
        if (mode < 0) {
            puts("Usage: /botdebug on|off|nav|paths [slot 0..15]");
            return;
        }
        FrSetBattleBotDebug(mode, slot);
        return;
    }
    if (verb == "/vehicles") {
        for (int i = 0; i < NCarTypes; ++i)
            printf("%s\n",
                   std::filesystem::path(FrCarParameters(i)).parent_path().filename().string().c_str());
        return;
    }
    if (verb != "/switchvehicle" || folder.empty() || (stream >> extra)) {
        puts("[WARNING] Unknown command or arguments. Use /help.");
        return;
    }
    int selected = -1;
    for (int i = 0; i < NCarTypes; ++i)
        if (!_stricmp(folder.c_str(),
                      std::filesystem::path(FrCarParameters(i)).parent_path().filename().string().c_str())) {
            selected = i;
            break;
        }
    if (selected < 0) {
        printf("[ERROR] Vehicle folder not found: %s. Use /vehicles.\n", folder.c_str());
        return;
    }
    if (fr_online::racing() || fr_online::waitingForRace()) {
        puts("[WARNING] Switch vehicles in the online lobby after the current race ends.");
        return;
    }
    if (racing) {
        if (!PLR_LocalPlayer || PLR_LocalPlayer->car.IsBomb || PLR_LocalPlayer->car.IsFox) {
            puts("[WARNING] Vehicle switch unavailable while carrying a bomb or the Battle Tag star.");
            return;
        }
        auto* player = PLR_LocalPlayer;
        auto pos = player->car.Body->Centre.Pos;
        auto mat = player->car.Body->Centre.WMatrix;
        SetupCar(player, selected);
        SetCarPos(&player->car, &pos, &mat);
        FrApplyCarSkin(player, FrSelectedCarSkin(selected));
        BuildCarMatricesNew(&player->car);
        StartData.PlayerData[StartData.LocalPlayerNum].CarType = selected;
    }
    gTitleScreenVars.PlayerData[0].iCarNum = selected;
    if (fr_online::active())
        fr_online::updateCar();
    printf("Vehicle switched: %s%s\n", folder.c_str(), racing ? "" : " (selected for the next race)");
}
