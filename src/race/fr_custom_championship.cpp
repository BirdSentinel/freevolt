#include <filesystem>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <stdexcept>
#include "system/fr_system_engine_headers.h"
#include "race/fr_custom_championship.h"
#include "editor/fr_editor_track_ui.h"
#include "race/fr_replay_archive.h"
#include "ui/fr_ui_top_level_menu.h"
#include "ui/fr_ui_help.h"
#include "ui/fr_ui_progress_table.h"
#include "system/fr_system_content.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_show_message.h"
#include "ui/fr_ui_enter_name.h"
#include "ui/fr_ui_select_track.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_text.h"
#include "vehicle/fr_vehicle_options.h"

#undef bool
long FrCustomSelectingTrack = FALSE;
static_assert(CUSTOM_CUP == RACE_CLASS_NTYPES);
namespace {
struct Round { std::string track; int laps = 3, rating = FR_BOT_RATING_PLAYER, mirror = 0, reverse = 0; };
struct Cup { std::string name; std::vector<Round> rounds; std::filesystem::path file; };
std::vector<Cup> saved;
Cup draft, selected;
size_t choice = 0;
int editRound = 0;
Round pendingRound;
bool addingRound = false;


wchar_t labels[20][180]{}, selector[128]{}, cupName[32]{};
MENU extras, customs, browser, editor, roundMenu;
// Keep the editor's track browsing separate from race/profile settings.
class RoundTrackPicker : public CUIStateEngine {
    decltype(GameSettings.GameType) oldType;
    decltype(GameSettings.RandomTrack) oldRandom;
    decltype(gTitleScreenVars) oldTitle;
    char oldRegistryDir[MAX_PATH], oldStartDir[MAX_PATH];
public:
    HRESULT Process() override {
        if (m_State == STATEENGINE_STATE_BEGIN) {
            oldType = GameSettings.GameType; oldRandom = GameSettings.RandomTrack;
            oldTitle = gTitleScreenVars;
            memcpy(oldRegistryDir, RegistrySettings.LevelDir, MAX_PATH);
            memcpy(oldStartDir, StartData.LevelDir, MAX_PATH);
            GameSettings.GameType = GAMETYPE_SINGLE; GameSettings.RandomTrack = FALSE;
            gTitleScreenVars.mirror = pendingRound.mirror;
            gTitleScreenVars.reverse = pendingRound.reverse;
            const int level = GetLevelNum(const_cast<char*>(pendingRound.track.c_str()));
            if (level >= 0) strncpy(RegistrySettings.LevelDir, GetLevelInfo(level)->szDir, MAX_PATH);
            FrCustomSelectingTrack = TRUE;
            m_State = 1; Call(&g_SelectTrackStateEngine);
        } else if (m_State == 1) {
            const bool accepted = g_SelectTrackStateEngine.GetStatus() == STATEENGINE_COMPLETED;
            if (accepted) {
                pendingRound.track = GetLevelInfo(gTitleScreenVars.iLevelNum)->szName;
                pendingRound.mirror = gTitleScreenVars.mirror != 0;
                pendingRound.reverse = gTitleScreenVars.reverse != 0;
            }
            roundMenu.CurrentItemIndex = 0;
            g_pMenuHeader->SetNextMenu(accepted ? &roundMenu : &editor);
            m_State = 2;
        }
        if (m_State == 2) {
            // The outgoing selector still needs its track list and selected variant
            // while its picture panel slides off the screen.
            g_pMenuHeader->HandleMenus();
            if (g_pMenuHeader->activeMenu == &Menu_TrackSelect) return S_FALSE;
            FrCustomSelectingTrack = FALSE;
            GameSettings.GameType = oldType; GameSettings.RandomTrack = oldRandom;
            gTitleScreenVars = oldTitle;
            memcpy(RegistrySettings.LevelDir, oldRegistryDir, MAX_PATH);
            memcpy(StartData.LevelDir, oldStartDir, MAX_PATH);
            // The child already restored the camera and the next menu is entering.
            // Returning through CUIStateEngine would restart that menu transition.
            CStateEngineWithStatus::Return();
        }
        return S_FALSE;
    }
} roundTrackPicker;
std::filesystem::path directory() {
    const char* test = std::getenv("FREEVOLT_CUSTOM_CUPS_DIR");
    return test ? test : "cups";
}
bool validTrack(int n) {
    if (n < 0 || n >= GameSettings.LevelNum || !DoesLevelExist(n)) return false;
    const auto type = GetLevelInfo(n)->TrackType;
    return type == TRACK_TYPE_RACE || type == TRACK_TYPE_USER;
}
std::vector<int> tracks() {
    std::vector<int> out;
    for (int i = 0; i < GameSettings.LevelNum; ++i) if (validTrack(i)) out.push_back(i);
    return out;
}
void validate(const Cup& c) {
    if (c.name.empty() || c.name.size() > 24 || c.name.find_first_not_of(' ') == std::string::npos ||
        c.rounds.empty() || c.rounds.size() > 10) throw std::runtime_error("Use a name (1-24 characters) and 1-10 tracks.");
    for (unsigned char ch : c.name) if (ch < 32 || ch > 126) throw std::runtime_error("Invalid championship name.");
    for (const auto& r : c.rounds) {
        if (!validTrack(GetLevelNum(const_cast<char*>(r.track.c_str()))))
            throw std::runtime_error("Missing race track: " + r.track);
        if (r.laps < 1 || r.laps > MAX_RACE_LAPS || r.rating < FR_BOT_RATING_PLAYER || r.rating >= CAR_NRATINGS)
            throw std::runtime_error("Invalid laps or bot category.");
        if ((r.mirror != 0 && r.mirror != 1) || (r.reverse != 0 && r.reverse != 1))
            throw std::runtime_error("Invalid track variant.");
        bool available = r.rating < 0;
        for (int i = 0; i < NCarTypes; ++i)
            if (FrRaceBotEligible(i) && CarInfo[i].Rating == r.rating) available = true;
        if (!available) throw std::runtime_error("No AI cars installed for a selected category.");
    }
}
std::string encode(const Cup& c) {
    std::ostringstream s;
    s << "FVCUP 2 " << std::quoted(c.name) << ' ' << c.rounds.size();
    for (const auto& r : c.rounds) s << ' ' << std::quoted(r.track) << ' ' << r.laps << ' ' << r.rating << ' ' << r.mirror << ' ' << r.reverse;
    return s.str();
}
Cup decode(const std::string& data) {
    if (data.size() > 4096) throw std::runtime_error("Championship file too large.");
    std::istringstream s(data); std::string magic; int version = 0, count = 0;
    Cup c;
    if (!(s >> magic >> version >> std::quoted(c.name) >> count) || magic != "FVCUP" || (version != 1 && version != 2) || count < 1 || count > 10)
        throw std::runtime_error("Invalid championship file.");
    for (int i = 0; i < count; ++i) {
        Round r;
        if (!(s >> std::quoted(r.track) >> r.laps >> r.rating)) throw std::runtime_error("Incomplete championship file.");
        if (version >= 2 && !(s >> r.mirror >> r.reverse)) throw std::runtime_error("Incomplete track variant.");
        c.rounds.push_back(r);
    }
    s >> std::ws;
    if (!s.eof()) throw std::runtime_error("Unexpected championship data.");
    validate(c);
    return c;
}
void load() {
    saved.clear();
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(directory(), ec)) {
        if (entry.path().extension() != ".fvcup" || entry.file_size(ec) > 4096) continue;
        try {
            std::ifstream f(entry.path());
            std::string data((std::istreambuf_iterator<char>(f)), {});
            auto c = decode(data); c.file = entry.path(); saved.push_back(c);
        } catch (const std::exception& e) { fprintf(stderr, "Custom championship: %s\n", e.what()); }
    }
    std::sort(saved.begin(), saved.end(), [](const Cup& a, const Cup& b) { return a.name < b.name; });
    if (choice >= saved.size()) choice = 0;
}
void apply(const Cup& c) {
    validate(c);
    CUP_INFO data{};
    data.NRaces = int(c.rounds.size());
    for (int i = 0; i < data.NRaces; ++i) data.Level[i] = {GetLevelNum(const_cast<char*>(c.rounds[i].track.c_str())), c.rounds[i].laps, c.rounds[i].mirror, c.rounds[i].reverse};
    selected = c;
    CupData[CUSTOM_CUP] = data;
    swprintf(cupName, L"%S", c.name.c_str());
}
void message(const char* s, const wchar_t* title = L"Custom championships") {
    static wchar_t body[512]; swprintf(body, L"%.480S", s);
    g_ShowSimpleMessage.Begin(title, body, nullptr, TEXT_TABLE(TEXT_BUTTON_B_BACK));
}
bool navigation(FrMenuHeader* h, DWORD key, MENU* back) {
    if (key == MENU_INPUT_UP) { SelectPreviousMenuItem(h, h->activeMenu, nullptr); return true; }
    if (key == MENU_INPUT_DOWN) { SelectNextMenuItem(h, h->activeMenu, nullptr); return true; }
    if (key == MENU_INPUT_BACK) { h->SetNextMenu(back); return true; }
    return false;
}
class CreditsMessage : public CShowSimpleMessage {
public:
    const WCHAR* MenuTitle() const override { return L"Credits"; }
    HRESULT Process() override {
        const HRESULT result = CShowSimpleMessage::Process();
        // The dialog may slide out, but this is still a menu-to-menu transition.
        FrRequestMenuTitle(g_pActiveStateEngine == this ? L"Credits" : L"Extras");
        return result;
    }
};
CreditsMessage creditsMessage;

void createExtras(FrMenuHeader* h, MENU*) {
    h->AddMenuItem(L"Replays");
    h->AddMenuItem(L"Custom championships");
    h->AddMenuItem(TEXT_REVOLT_HELP);
    if (FrStockContentComplete) h->AddMenuItem(TEXT_PROGRESSTABLE);
    h->AddMenuItem(L"Credits");
    h->AddMenuItem(L"Track editor");
}
BOOL inputExtras(FrMenuHeader* h, DWORD key) {
    if (navigation(h, key, &Menu_TopLevel)) return TRUE;
    if (key == MENU_INPUT_SELECT) {
        if (!h->activeMenu->CurrentItemIndex) FrReplayOpenBrowser();
        else if (h->activeMenu->CurrentItemIndex == 1) h->SetNextMenu(&customs);
        else if (h->activeMenu->CurrentItemIndex == 2) g_pActiveStateEngine->Call(&g_HelpWeaponsEngine);
        else if (FrStockContentComplete && h->activeMenu->CurrentItemIndex == 3)
            g_pActiveStateEngine->Call(&g_ProgressTableStateEngine);
        else if (h->activeMenu->CurrentItemIndex == (FrStockContentComplete ? 5 : 4)) FrOpenTrackEditor(h);
        else creditsMessage.Begin(nullptr,
            L"Re-Volt was originally released in 1999.\n"
            L"Developed by Acclaim Studios London.\n"
            L"Published by Acclaim Entertainment.\n\n"
            L"Free-Volt modification created by\n"
            L"Istv\u00e1n Moln\u00e1r (Zack)\n\n"
            L"This modification is free of charge\n"
            L"and always will be. Never pay for it.\n"
            L"If you paid for it, request a refund.",
            nullptr, TEXT_TABLE(TEXT_BUTTON_B_BACK));
    }
    return TRUE;
}
void createCustoms(FrMenuHeader* h, MENU*) { load(); h->AddMenuItem(L"View/edit"); h->AddMenuItem(L"Create new"); }
BOOL inputCustoms(FrMenuHeader* h, DWORD key) {
    if (navigation(h, key, &extras)) return TRUE;
    if (key == MENU_INPUT_SELECT) {
        if (!h->activeMenu->CurrentItemIndex) { h->SetNextMenu(&browser); return TRUE; }
        draft = {}; draft.name = "New championship"; editor.CurrentItemIndex = 0;
        h->SetNextMenu(&editor);
    }
    return TRUE;
}
void selectorText() { swprintf(selector, L"Custom: < %S >", saved.empty() ? "None saved" : saved[choice].name.c_str()); }
void createBrowser(FrMenuHeader* h, MENU*) {
    load(); selectorText(); h->AddMenuItem(selector, saved.empty() ? MENU_ITEM_INACTIVE : MENU_ITEM_ACTIVE | MENU_ITEM_SELECTABLE);
    h->AddMenuItem(L"Back");
    h->m_ItemTextWidth = (std::max)(h->m_ItemTextWidth, 430.f);
}
BOOL inputBrowser(FrMenuHeader* h, DWORD key) {
    if (navigation(h, key, &customs)) return TRUE;
    if (!h->activeMenu->CurrentItemIndex && (key == MENU_INPUT_LEFT || key == MENU_INPUT_RIGHT) && !saved.empty()) {
        choice = (choice + saved.size() + (key == MENU_INPUT_RIGHT ? 1 : -1)) % saved.size(); selectorText(); return TRUE;
    }
    if (key == MENU_INPUT_SELECT) {
        if (h->activeMenu->CurrentItemIndex) h->SetNextMenu(&customs);
        else if (!saved.empty()) { draft = saved[choice]; editor.CurrentItemIndex = 0; h->SetNextMenu(&editor); }
    }
    return TRUE;
}
void createEditor(FrMenuHeader* h, MENU*) {
    swprintf(labels[0], L"Name: %S", draft.name.c_str()); h->AddMenuItem(labels[0]);
    for (size_t i = 0; i < draft.rounds.size(); ++i) {
        auto& r = draft.rounds[i]; const auto* info = GetLevelInfo(GetLevelNum(const_cast<char*>(r.track.c_str())));
        swprintf(labels[i+1], L"%d. %.22s%s%s - %d laps", int(i+1), info->strName, r.mirror ? L" (M)" : L"", r.reverse ? L" (R)" : L"", r.laps); h->AddMenuItem(labels[i+1]);
    }
    h->AddMenuItem(L"Add track", draft.rounds.size() < 10 ? MENU_ITEM_ACTIVE | MENU_ITEM_SELECTABLE : MENU_ITEM_INACTIVE);
    h->AddMenuItem(TEXT_NONE, MENU_ITEM_INACTIVE);
    h->AddMenuItem(L"Save championship"); h->AddMenuItem(L"Back");
}
BOOL inputEditor(FrMenuHeader* h, DWORD key) {
    if (navigation(h, key, &customs)) return TRUE;
    if (key == MENU_INPUT_X && FrCustomCanRemoveTrack(h)) {
        draft.rounds.erase(draft.rounds.begin() + h->activeMenu->CurrentItemIndex - 1);
        h->SetNextMenu(&editor);
        return TRUE;
    }
    if (key != MENU_INPUT_SELECT) return FALSE;
    const int index = h->activeMenu->CurrentItemIndex, n = int(draft.rounds.size());
    if (!index) FrEnterText(L"Championship name", draft.name.c_str(), 24, [](const char* name) { draft.name = name; });
    else if (index <= n) { editRound = index - 1; addingRound = false; pendingRound = draft.rounds[editRound]; roundTrackPicker.MakeActive(); }
    else if (index == n + 1 && n < 10) {
        auto available = tracks();
        if (available.empty()) { message("No race tracks installed."); return TRUE; }
        pendingRound = {GetLevelInfo(available[0])->szName}; editRound = n;
        addingRound = true; roundTrackPicker.MakeActive();
    } else if (index == n + 3) {
        try {
            validate(draft); std::filesystem::create_directories(directory());
            if (draft.file.empty()) {
                for (unsigned i = 1;; ++i) {
                    auto path = directory() / ("cup-" + std::to_string(i) + ".fvcup");
                    if (!std::filesystem::exists(path)) { draft.file = path; break; }
                }
            }
            auto temp = draft.file; temp += ".tmp";
            { std::ofstream f(temp, std::ios::trunc); f << encode(draft) << '\n'; f.flush(); if (!f) throw std::runtime_error("Could not save championship."); }
            if (!MoveFileExW(temp.c_str(), draft.file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
                throw std::runtime_error("Could not replace championship file.");
            message("Championship saved successfully.", nullptr);
        } catch (const std::exception& e) { message(e.what()); }
    } else if (index == n + 4) h->SetNextMenu(&customs);
    return TRUE;
}
void drawRoundOption(FrMenuHeader* h, MENU* m, FrMenuItem*, int row) {
    if (row == 2) return;
    const bool highlighted = row == m->CurrentItemIndex;
    const float y = h->m_YPos + row * (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP);
    if (row >= 3) {
        BeginTextState();
        g_pFont->DrawText(h->m_XPos + h->m_XSize * .5f, y,
            MENU_COLOR_OPAQUE | (highlighted ? MENU_TEXT_RGB_HILITE : MENU_TEXT_RGB_NORMAL),
            row == 3 && !addingRound ? L"Remove track" : addingRound ? L"Add track" : L"Save changes",
            MENU_FONT_CENTER_X, h->m_XSize - 20);
        return;
    }
    WCHAR value[64];
    if (!row) swprintf(value, L"%d", pendingRound.laps);
    else wcscpy(value, FrBotRatingLabel(pendingRound.rating));
    DrawMenuText(h->m_XPos, y, highlighted ? MENU_TEXT_RGB_HILITE : MENU_TEXT_RGB_NORMAL,
        row ? L"Bot rating" : L"Laps", 230);
    DrawMenuTextWithArrows(highlighted, h->m_XPos + 210, y, MENU_TEXT_RGB_NORMAL, value, 210);
}
void createRound(FrMenuHeader* h, MENU* m) {
    const int count = addingRound ? 4 : 5;
    for (int i = 0; i < count; ++i) {
        h->AddMenuItem(L" "); h->menuItems[i]->DrawFunc = drawRoundOption;
        if (i == 2) h->menuItems[i]->ActiveFlags = 0;
        if (i < 2) h->menuItems[i]->ActiveFlags |= MENU_ITEM_VALUE_SELECTOR;
    }
    m->fWidth = 450; m->fHeight = count * (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP);
}
BOOL inputRound(FrMenuHeader* h, DWORD key) {
    if (key == MENU_INPUT_BACK) { roundTrackPicker.MakeActive(); return TRUE; }
    if (navigation(h, key, &editor)) return TRUE;
    const int i = h->activeMenu->CurrentItemIndex, step = key == MENU_INPUT_LEFT ? -1 : 1;
    if (key == MENU_INPUT_LEFT || key == MENU_INPUT_RIGHT || key == MENU_INPUT_SELECT) {
        if (i == 0) pendingRound.laps = std::clamp(pendingRound.laps + step, 1, MAX_RACE_LAPS);
        if (i == 1) pendingRound.rating = int(FrCycleBotRating(pendingRound.rating, step));
        if (i >= 3 && key == MENU_INPUT_SELECT) {
            if (addingRound) draft.rounds.push_back(pendingRound);
            else if (i == 3) draft.rounds.erase(draft.rounds.begin() + editRound);
            else draft.rounds[editRound] = pendingRound;
            editor.CurrentItemIndex = addingRound ? int(draft.rounds.size()) + 1 : 0;
            h->SetNextMenu(&editor);
        }
    }
    return TRUE;
}
void initMenus() {
    static bool initialized = false; if (initialized) return; initialized = true;
    auto make = [](const wchar_t* name, MENU_CREATE_FUNC c, MENU_INPUT_FUNC i) { return MENU{(intptr_t)name, MENU_DEFAULT | MENU_CENTRE_X | MENU_CENTRE_Y, c, i, nullptr, 0, 0}; };
    extras = make(L"Extras", createExtras, inputExtras);
    customs = make(L"Custom championships", createCustoms, inputCustoms);
    browser = make(L"View/edit", createBrowser, inputBrowser);
    editor = make(L"Championship editor", createEditor, inputEditor);
    roundMenu = { (intptr_t)L"Track settings", MENU_DEFAULT | MENU_CENTRE_X, createRound, inputRound, nullptr, 0, 130 };

}
}
void FrOpenExtras(FrMenuHeader* h) { initMenus(); gTitleScreenVars.bAllowDemoToRun = FALSE; h->SetNextMenu(&extras); }
long FrCustomCanRemoveTrack(FrMenuHeader* h) {
    if (!h) h = g_pMenuHeader;
    return h && h->activeMenu == &editor && editor.CurrentItemIndex >= 1 &&
        editor.CurrentItemIndex <= int(draft.rounds.size());
}
void FrCustomAddSelector(FrMenuHeader* h) {
    load(); if (saved.empty()) return; selectorText();
    if (h->menuItemCount) h->AddMenuItem(TEXT_NONE, MENU_ITEM_INACTIVE);
    h->AddMenuItem(selector, saved.empty() ? MENU_ITEM_INACTIVE : MENU_ITEM_SELECTABLE | MENU_ITEM_ACTIVE);
    h->m_ItemTextWidth = (std::max)(h->m_ItemTextWidth, 430.f);
}
long FrCustomCycle(FrMenuHeader* h, unsigned key) {
    if (!FrCustomSelectorSelected(h) || (key != MENU_INPUT_LEFT && key != MENU_INPUT_RIGHT) || saved.empty()) return false;
    choice = (choice + saved.size() + (key == MENU_INPUT_RIGHT ? 1 : -1)) % saved.size(); selectorText(); return true;
}
long FrCustomAvailable() { load(); return !saved.empty(); }
long FrCustomSelectorSelected(FrMenuHeader* h) { return h->highlightedMenuItem && h->highlightedMenuItem->Data == selector; }
long FrCustomSelect() { if (saved.empty()) return false; apply(saved[choice]); return true; }
const wchar_t* FrCustomCupName() { return cupName; }
int FrCustomBotRating(int round) { return round >= 0 && round < int(selected.rounds.size()) ? selected.rounds[round].rating : -1; }
int FrCustomResolvedBotRating(int round, int car) { return int(FrResolveBotRating(FrCustomBotRating(round),car)); }
int FrCustomPickBot(int round, int slot, int playerCar) {
    if (playerCar < 0) playerCar = gTitleScreenVars.PlayerData[0].iCarNum;
    const int rating = FrCustomResolvedBotRating(round, playerCar);
    std::vector<int> cars;
    for (int i = 0; i < NCarTypes; ++i) if (FrRaceBotEligible(i) && (rating < 0 || CarInfo[i].Rating == rating)) cars.push_back(i);
    if (cars.empty() && FrCustomBotRating(round) == FR_BOT_RATING_PLAYER) return playerCar;
    if (cars.empty()) throw std::runtime_error("No AI cars installed for custom championship category.");
    return cars[slot % cars.size()];
}
std::string FrCustomExport() { return encode(selected); }
void FrCustomImport(const std::string& data) { apply(decode(data)); }
void FrCustomTest() {
    auto available = tracks(); if (available.empty()) throw std::runtime_error("Custom test needs race tracks");
    Cup c; c.name = "123456789012345678901234";
    for (int i = 0; i < 10; ++i) c.rounds.push_back({GetLevelInfo(available[i % available.size()])->szName, i+1, i % CAR_NRATINGS, i % 2, (i / 2 + 1) % 2});
    auto copy = decode(encode(c)); apply(copy);
    if (CupData[CUSTOM_CUP].NRaces != 10 || CupData[CUSTOM_CUP].Level[9].Laps != 10) throw std::runtime_error("Custom round trip failed");
    for (int i = 0; i < 10; ++i) if (CarInfo[FrCustomPickBot(i, i)].Rating != c.rounds[i].rating) throw std::runtime_error("Custom bot category failed");
    for (int i = 0; i < 10; ++i)
        if (CupData[CUSTOM_CUP].Level[i].Mir != c.rounds[i].mirror || CupData[CUSTOM_CUP].Level[i].Rev != c.rounds[i].reverse)
            throw std::runtime_error("Custom track variants lost in round trip");
    auto matching = c; matching.rounds[0].rating = FR_BOT_RATING_PLAYER;
    apply(decode(encode(matching)));
    if (FrCustomBotRating(0) != FR_BOT_RATING_PLAYER) throw std::runtime_error("Player bot rating lost in serialization");
    for (int car = 0; car < NCarTypes; ++car)
        if (CarInfo[FrCustomPickBot(0, car, car)].Rating != CarInfo[car].Rating)
            throw std::runtime_error("Bot category did not follow selected player car");
    matching.rounds[1].rating = -1; apply(decode(encode(matching)));
    if (FrCustomBotRating(1) != -1) throw std::runtime_error("Any bot rating lost in serialization");
    std::ostringstream legacy;
    legacy << "FVCUP 1 " << std::quoted(c.name) << " 1 " << std::quoted(c.rounds[0].track) << " 3 0";
    auto old = decode(legacy.str());
    if (old.rounds[0].mirror || old.rounds[0].reverse) throw std::runtime_error("Legacy cup variants must default off");
    auto reject = [](Cup bad) { try { decode(encode(bad)); } catch (...) { return; } throw std::runtime_error("Invalid custom cup accepted"); };
    auto bad = c; bad.name += 'x'; reject(bad); bad = c; bad.rounds.push_back(bad.rounds[0]); reject(bad);
    bad = c; bad.rounds[0].laps = 0; reject(bad); bad = c; bad.rounds[0].track = "missing-test-track"; reject(bad);
    bad = c; bad.rounds[0].mirror = 2; reject(bad); bad = c; bad.rounds[0].reverse = -1; reject(bad);
    puts("PASS custom championships: variants, legacy files, ten rounds, names, stable tracks, per-round bots, malformed data rejected");
}
void FrCustomTestNetwork() {
    FrCustomTest();
    auto c = selected; c.rounds.resize(2); apply(c);
}
void FrCustomCheckRace(int round) {
    if (round < 0 || round >= int(selected.rounds.size()) ||
        GameSettings.Level != CupData[CUSTOM_CUP].Level[round].Num ||
        StartData.Laps != CupData[CUSTOM_CUP].Level[round].Laps ||
        StartData.Mirrored != selected.rounds[round].mirror || StartData.Reversed != selected.rounds[round].reverse ||
        GameSettings.Mirrored != selected.rounds[round].mirror || GameSettings.Reversed != selected.rounds[round].reverse)
        throw std::runtime_error("Custom championship loaded wrong track/laps/variant");
    const int rating = FrCustomResolvedBotRating(round, StartData.PlayerData[0].CarType);
    for (int i = 0; i < StartData.PlayerNum; ++i)
        if (StartData.PlayerData[i].PlayerType == PLAYER_CPU && rating >= 0 && CarInfo[StartData.PlayerData[i].CarType].Rating != rating)
            throw std::runtime_error("Custom championship loaded wrong bot class");
    printf("PASS custom championship round %d: track, laps and bot category\n", round + 1);
}
