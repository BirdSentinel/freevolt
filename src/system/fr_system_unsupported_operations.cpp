// Explicit boundaries for dormant engine PC-era options.
// None is reachable from the original engine offline frontend menu graph.
#include <stdexcept>
#include "system/fr_system_engine.h"
#include "race/fr_race_players.h"
#include "input/fr_input_device.h"
void SetGamma(long, long) {
    throw std::runtime_error("Unreachable legacy video menu");
}
long SearchForKeyPress(KEY*) {
    throw std::runtime_error("Unreachable legacy control binding menu");
}
void InitCreditStateActive() {
    throw std::runtime_error("Unreachable legacy credits menu");
}
#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_in_game_menu.h"
