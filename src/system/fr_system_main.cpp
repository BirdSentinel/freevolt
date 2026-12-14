#include "system/fr_system_content_errors.h"
#include "race/fr_race_benchmark.h"
#include "race/fr_race_boat.h"
#include "system/fr_system_content.h"
#include "editor/fr_editor_track_ui.h"
#include "system/fr_system_startup_settings.h"
#include "vehicle/fr_vehicle_options.h"
#include "camera/fr_camera_photo.h"
#include "race/fr_replay_archive.h"
#include "race/fr_race_split_screen.h"
#include "render/fr_render_cpu_profile.h"
#include "system/fr_system_debug_window.h"
#include "system/fr_system_race_debug.h"
#include "network/fr_network_session.h"
#include "vehicle/fr_vehicle_skins.h"
#include "level/fr_level_multiplayer_catalogue.h"
#include "race/fr_race_backdrop.h"
#include "system/fr_system_asset_scope.h"
extern void DrawAllCarShadows();
extern void FrFlushSceneTransparency();
void FrBeginMenuTitleFrame();
void FrDrawAnimatedMenuTitle();
void FrResetMenuTitle();
#include "render/fr_render_frontend_scene.h"

void FrBeginIntro(FrontendScene&);
long FrUpdateIntro();
void FrDrawIntro(FrontendScene&);
void FrEndIntro();
void FrDrawStartupSlide(int);
#include "render/fr_render_frontend_scene.h"
#include "ui/fr_ui_scene_objects.h"
void FrCheckFrontendCars();
void FrInitializeContentCatalogue();
void FrLoadFrontendDataTextures();
void FrInstallCrashDiagnostics();
#include "input/fr_input_yaw_settings.h"
void FrLoadFrontendSettings(const char* path = "saves/freevolt.cfg");
void FrSaveFrontendSettings(const char* path = "saves/freevolt.cfg");
void FrTestFrontendSettings();
#include "sound/fr_sound_audio.h"
#include "input/fr_input_desktop.h"
#include "platform/fr_platform_sdl_platform.h"
#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"
#include "render/fr_render_canvas.h"
#include "render/fr_render_frame_worker.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>
#include <algorithm>
#include <set>
#include <stdexcept>
#include <cstdio>
#include <chrono>
#include <cstdlib>
#include "system/fr_system_engine.h"
#include "ui/fr_ui_show_message.h"
#include "ui/fr_ui_splash_screen.h"
#include "sound/fr_sound_effect_engine.h"
#include "system/fr_system_globals.h"
#include "render/fr_render_hud.h"
#include "render/fr_render_hud_settings.h"
#include "system/fr_system_timing.h"
#include "ui/fr_ui_text.h"
#include "math/fr_math_geometry.h"
#include "camera/fr_camera_camera.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_race_difficulty.h"
#include "ui/fr_ui_top_level_menu.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_help.h"
#include "ui/fr_ui_control_hints.h"
#include "input/fr_input_gamepad.h"
#include "system/fr_system_settings.h"
#include "race/fr_race_loop.h"
#include "race/fr_race_start_grid.h"
#include "level/fr_level_catalogue.h"
#include "render/fr_render_pipeline.h"
#include "render/fr_render_sparks.h"
#include "render/fr_render_lighting.h"
#include "race/fr_race_championship.h"
#include "ui/fr_ui_podium.h"
#undef bool
extern D3DTexture *g_pBoxTexture, *g_pTitleBoxTexture, *g_pTitleSocketTexture;
void FrNameChar(unsigned);
void FrPrepareRaceTransition(long);
void FrUnloadRace(FrontendScene&);
void FrLoadRace(FrontendScene&);
void FrUpdateRace();
void FrDrawRace();
void FrDrawRaceBackdrop();
void FrRaceTestAction(const char*);
void FrRaceCheck(const char*);
void SetRaceData();
void FrLoadRaceLoadingTextures();
void FrDrawRaceLoadingScreen(long frontendLoading = false);
static const char* screenshotPath = "build/frontend-vulkan.bmp";
static void screenshot(fr::VulkanRenderer& r, bool checkCoverage = true) {
    auto pixels = r.readback();
    size_t visible = 0;
    for (size_t i = 0; i < pixels.size(); i += 4)
        if (pixels[i] || pixels[i + 1] || pixels[i + 2])
            ++visible;
    for (size_t i = 0; i < pixels.size(); i += 4)
        std::swap(pixels[i], pixels[i + 2]);
    BITMAPFILEHEADER file{};
    file.bfType = 0x4d42;
    file.bfOffBits = sizeof(file) + sizeof(BITMAPINFOHEADER);
    file.bfSize = file.bfOffBits + DWORD(pixels.size());
    BITMAPINFOHEADER info{};
    info.biSize = sizeof(info);
    info.biWidth = r.width();
    info.biHeight = -long(r.height());
    info.biPlanes = 1;
    info.biBitCount = 32;
    std::ofstream out(screenshotPath, std::ios::binary);
    out.write(reinterpret_cast<char*>(&file), sizeof(file));
    out.write(reinterpret_cast<char*>(&info), sizeof(info));
    out.write(reinterpret_cast<char*>(pixels.data()), pixels.size());
    out.close();
    if (checkCoverage && visible < size_t(r.width()) * r.height() * 2 / 3 &&
        (GetFadeEffect() == FADE_NONE || GetFadeEffect() == FADE_UP_DONE))
        throw std::runtime_error("Frontend world did not cover the expected viewport");
}
int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "--debug-console")
        return FrDebugConsoleMain(argc, argv);
    bool crashMonitored = false;
    FrInstallCrashDiagnostics();
    try {
        int rendererOverride = -1;
        for (int i = 1; i < argc;) {
            const std::string option(argv[i]);
            if (option != "-render" && option != "--renderer") { ++i; continue; }
            if (i + 1 >= argc) throw std::runtime_error("-render requires auto, vulkan or opengl");
            const std::string choice(argv[i + 1]);
            rendererOverride = choice == "auto" ? 0 : choice == "vulkan" ? 1 : choice == "opengl" ? 2 : -1;
            if (rendererOverride < 0) throw std::runtime_error("Renderer must be auto, vulkan or opengl");
            for (int j = i; j + 2 <= argc; ++j) argv[j] = argv[j + 2];
            argc -= 2;
        }
        int launchWidth = 0, launchHeight = 0;
        for (int i = 1; i < argc;) {
            if (std::string(argv[i]) != "-window") {
                ++i;
                continue;
            }
            if (i + 2 >= argc)
                throw std::runtime_error("Usage: -window width height (320..16384 x 240..16384)");
            auto dimension = [](const char* text, int minimum) {
                std::string value(text);
                if (value.empty() || value.find_first_not_of("0123456789") != std::string::npos)
                    throw std::runtime_error("-window requires integer width and height");
                const auto number = std::stoul(value);
                if (number < unsigned(minimum) || number > 16384)
                    throw std::runtime_error("-window dimensions must be 320..16384 x 240..16384");
                return int(number);
            };
            launchWidth = dimension(argv[i + 1], 320);
            launchHeight = dimension(argv[i + 2], 240);
            for (int j = i; j + 3 <= argc; ++j)
                argv[j] = argv[j + 3];
            argc -= 3;
        }
        bool debug = false;
        for (int i = 1; i < argc;)
            if (std::string(argv[i]) == "-debug") {
                debug = true;
                for (int j = i; j < argc; ++j)
                    argv[j] = argv[j + 1];
                --argc;
            } else
                ++i;
        fr_online::setDebugMode(debug);
        struct DebugLifetime {
            ~DebugLifetime() {
                FrDebugStop();
            }
        } debugLifetime;
        // Resolve assets relative to the executable, also supporting the developer build tree.
        wchar_t executable[32768]{};
        GetModuleFileNameW(nullptr, executable, 32768);
        auto root = std::filesystem::path(executable).parent_path();
        // Installed games keep data beside the executable; developer builds use game/.
        const auto isGameRoot = [](const std::filesystem::path& dir) {
            return std::filesystem::is_directory(dir / "levels") &&
                   std::filesystem::is_directory(dir / "cars");
        };
        // The optional x64 executable and its SDL DLL share the installed game data.
        if (root.filename() == "x64" && isGameRoot(root.parent_path()))
            root = root.parent_path();
        // Only CMake build outputs search parent directories. An incomplete installed
        // game must not silently borrow another installation's cars or tracks.
        if (std::filesystem::is_regular_file(root / "CMakeCache.txt") ||
            std::filesystem::is_regular_file(root.parent_path() / "CMakeCache.txt")) {
            while (!isGameRoot(root) && !isGameRoot(root / "game") && root != root.parent_path())
                root = root.parent_path();
        }
        if (isGameRoot(root / "game")) root /= "game";
        // Test scripts are supplied relative to the caller's working directory.
        std::string scriptPath;
        if (argc > 2 && std::string(argv[1]) == "--test-menu") {
            scriptPath = std::filesystem::absolute(argv[2]).string();
            argv[2] = scriptPath.data();
        }
        std::filesystem::current_path(root);
        if (argc > 1 && std::string(argv[1]).rfind("--test-", 0) == 0)
            std::filesystem::create_directories("build");
        const bool crashTest = argc > 1 && std::string(argv[1]).rfind("--test-debug-", 0) == 0;
        if (debug || argc == 1 || (argc > 1 && std::string(argv[1]) == "--interactive") || crashTest) {
            FrDebugStart(debug);
            crashMonitored = true;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-debug-crash") {
            fputs("[ERROR] Intentional crash for console survival test.\n", stderr);
            RaiseException(EXCEPTION_ACCESS_VIOLATION, EXCEPTION_NONCONTINUABLE, 0, nullptr);
        }
        if (argc > 1 && std::string(argv[1]) == "--test-debug-exception")
            throw std::runtime_error("Intentional exception for console survival test");
        if (argc > 1 && std::string(argv[1]) == "--test-debug-clean-exit")
            return 0;
        if (argc > 1 && std::string(argv[1]) == "--test-music-directory") {
            void FrTestMusicDirectory();
            FrTestMusicDirectory();
            return 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-audio-mixer") {
            DesktopAudio::testMixer();
            return 0;
        }
        // Validate the complete catalogue before creating a window or loading UI assets.
        FrInitializeContentCatalogue();
        if (argc > 1 && std::string(argv[1]) == "--test-content-check") {
            puts("PASS startup content: installed car and playable track found before graphics initialization");
            return 0;
        }
        bool scripted = argc > 2 && std::string(argv[1]) == "--test-menu";
        bool interactive = argc == 1 || (argc > 1 && std::string(argv[1]) == "--interactive");
        extern const char* FrOptionsSavePath;
        FrOptionsSavePath = interactive ? "saves/freevolt.cfg" : "build/options-settings-test.cfg";
        if (scripted && std::filesystem::path(argv[2]).filename() == "options-persistence.txt")
            std::filesystem::remove(FrOptionsSavePath);
        const bool profileEnabled = std::getenv("FREEVOLT_PROFILE") != nullptr;
        bool stableTestEffects = false;
        if (!interactive)
            for (int i = 3; i < argc; ++i)
                if (std::string(argv[i]) == "--test-stable-effects")
                    stableTestEffects = true;
        extern std::string FrSaveRoot;
        if (!interactive)
            FrSaveRoot = "build/test-profile";
        if (argc > 2 && std::string(argv[1]) == "--test-online")
            FrSaveRoot = "build/online-profile-" + std::to_string(GetCurrentProcessId());
        if (interactive)
            srand(
                static_cast<unsigned>(std::chrono::high_resolution_clock::now().time_since_epoch().count()));
        struct Step {
            int start, end;
            std::string button, capture, expected;
        };
        std::vector<Step> steps;
        int testFrames = 1050;
        int completedSteps = 0;
        if (scripted) {
            std::ifstream script(argv[2]);
            if (!script)
                throw std::runtime_error("Cannot open menu test");
            std::string line;
            int tick = 0;
            while (std::getline(script, line)) {
                if (line.empty() || line[0] == '#')
                    continue;
                std::istringstream row(line);
                std::string duration;
                Step step{};
                std::getline(row, duration, '|');
                std::getline(row, step.button, '|');
                std::getline(row, step.capture, '|');
                std::getline(row, step.expected, '|');
                step.start = tick;
                tick += std::stoi(duration);
                step.end = tick - 1;
                steps.push_back(step);
            }
            testFrames = tick;
        }
        HWND window = static_cast<HWND>(FrCreateDesktopWindow(interactive, launchWidth, launchHeight));
        struct WindowLifetime {
            ~WindowLifetime() {
                FrDestroyDesktopWindow();
            }
        } windowLifetime;
        if (debug)
            SetWindowTextW(window, L"Free-Volt [DEBUG MODE]");
        if (!interactive)
            for (int i = 3; i < argc; ++i) {
                if (std::string(argv[i]) == "--test-size" && i + 2 < argc) {
                    const int w = atoi(argv[i + 1]), h = atoi(argv[i + 2]);
                    if (w < 320 || h < 240 || w > 8192 || h > 8192)
                        throw std::runtime_error("Invalid test size");
                    RECT bounds{0, 0, w, h};
                    AdjustWindowRectEx(&bounds, GetWindowLongW(window, GWL_STYLE), FALSE,
                                       GetWindowLongW(window, GWL_EXSTYLE));
                    SetWindowPos(window, nullptr, 0, 0, bounds.right - bounds.left,
                                 bounds.bottom - bounds.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
                }
            }
        fr::VulkanRenderer renderer;
        auto graphicsBackend = fr::RendererBackend(FrDesktopRenderer());
        if (rendererOverride >= 0) graphicsBackend = fr::RendererBackend(rendererOverride);
        renderer.initialize(640, 480, window, graphicsBackend);
        FrSetActiveRenderer(long(renderer.backend()));
        renderer.setLogicalSize(640, 480);
        FrSetGraphicsLimits(renderer.maxMultisampling(), renderer.maxAnisotropy(), renderer.fxaaSupported());
        FrBeginGraphics(renderer);
        FrontendScene scene;
        g_pBoxTexture = FrLoadBitmapTexture("gfx/Box.bmp", "gfx/Box_a.bmp", true);
        g_pTitleBoxTexture =
            FrLoadBitmapTexture("gfx/HeadingCornerJoinedHD.png", nullptr, false);

        g_pTitleSocketTexture = FrLoadBitmapTexture("gfx/HeadingSocketHD.png", nullptr, false);
        FrLoadMenuHints();
        if (FAILED(LoadFonts()))
            throw std::runtime_error("Font initialization failed");
        LANG_LoadStrings(LANGUAGE_ENGLISH);
        RenderSettings.NearClip = 4;
        RenderSettings.FarClip = 10000;
        RenderSettings.ZedDrawDist = RenderSettings.FarClip - RenderSettings.NearClip;
        RenderSettings.ZedFarDivDist = RenderSettings.FarClip / RenderSettings.ZedDrawDist;
        RenderSettings.ZedFarMulNear = RenderSettings.FarClip * RenderSettings.NearClip;
        InitCameras();
        CTitleScreenCamera camera;
        g_pTitleScreenCamera = &camera;
        CAM_MainCamera = camera.m_pCamera;
        camera.SetMoveTime(TS_CAMERA_MOVE_TIME);
        camera.SetInitalPos(TITLESCREEN_CAMPOS_START);
        camera.SetNewPos(TITLESCREEN_CAMPOS_RACE);
        InitFadeShit();
        SetFadeEffect(FADE_UP_DONE);
        FrLoadFrontendDataTextures();
        if (argc>2 && std::string(argv[1])=="--test-optional-content") {
            void FrTestOptionalContent(const char*);
            FrTestOptionalContent(argv[2]); return 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-track-limits") {
            void FrTestTrackLimits();
            FrTestTrackLimits();
            return 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-car-reader") {
            void FrTestCarParameterReader();
            FrTestCarParameterReader();
            void FrTestLevelMetadata();
            FrTestLevelMetadata();
            return 0;
        }
        std::set<int> expectedCars;
        if (scripted && std::filesystem::path(argv[2]).filename() == "all-cars.txt") {
            // Match NextValidCarType for the single-player car selection test.
            steps.resize(5);
            int tick = steps.back().end + 1;
            auto append = [&](int frames, const char* action, const char* menu) {
                steps.push_back({tick, tick + frames - 1, action, "", menu});
                tick += frames;
            };
            for (int car = 0; car < NCarTypes; ++car)
                if (CarInfo[car].Selectable && !CarInfo[car].Moved && !FrIsBoatCar(car)) {
                    expectedCars.insert(car);
                    append(240, "A", "Select Vehicle");
                    append(120, "A", "Select Track");
                    append(120, "B", "Select Vehicle");
                    append(30, "RIGHT", "Select Vehicle");
                }
            testFrames = tick;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-settings") {
            void FrTestCatalogueOrder();
            FrTestCatalogueOrder();
            FrTestFrontendSettings();
            return 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-finish-digits") {
            void FrTestFinishDigits();
            FrTestFinishDigits();
            return 0;
        }
        if (interactive) {
            void FrLoadProgress();
            FrLoadProgress();
            FrLoadFrontendSettings();
        }
        if (!interactive)
            for (int i = 3; i < argc; ++i)
                if (scripted && std::string(argv[i]) == "--test-completed-stunt") {
                    extern long CountFileStars(long);
                    StarList = {};
                    StarList.NumTotal = StarList.NumFound = CountFileStars(LEVEL_STUNT_ARENA);
                    for (int star = 0; star < StarList.NumFound; ++star) StarList.ID[star] = char(star);
                }
        if (!interactive)
            for (int i = 3; i + 1 < argc; ++i)
                if (std::string(argv[i]) == "--frontend")
                    FrChooseFrontend(argv[i + 1]);
                else if (std::string(argv[i]) == "--background-race") {
                    FrBackdropMode = FR_BACKDROP_TRACK;
                    FrBackdropTrack = argv[i + 1];
                }
        if (scripted && std::filesystem::path(argv[2]).filename() == "remembered-car-preview.txt") {
            // Round-trip a non-default selection without touching the user's save.
            gTitleScreenVars.PlayerData[0].iCarNum = CARID_DUSTMITE;
            FrSaveFrontendSettings("build/remembered-car-preview.cfg");
            gTitleScreenVars.PlayerData[0].iCarNum = 0;
            FrLoadFrontendSettings("build/remembered-car-preview.cfg");
        }
        // "Random frontend" picks a new scene at every start.
        FrResolveBackdropFrontend(true);
        FrBackdropLoadedKey = FrBackdropWantsRace() ? std::string() : FrBackdropKey();
        FrSetAssetScope(FrFrontendDirectory().c_str(), FALSE);
        FrRefreshAssetTextures();
        FrLoadFrontendCameras();
        scene.load(FrFrontendDirectory().c_str());
        camera.SetInitalPos(TITLESCREEN_CAMPOS_START);
        camera.m_pOldCamPos = nullptr;
        camera.SetNewPos(TITLESCREEN_CAMPOS_RACE);
        FrLoadFrontendObjects(scene);
        g_pMenuHeader->ClearMenuHeader();
        g_TopLevelMenuStateEngine.MakeActive(nullptr);
        if (argc > 1 && std::string(argv[1]) == "--test-multi-levels") {
            FrTestMultiLevels();
            return 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-ai-skins") {
            FrTestRaceCarSkins();
            return 0;
        }
        DesktopAudio audio;
        audio.setOutputMuted(!interactive);
        audio.initialize();
        g_DesktopAudio = &audio;
        FrPlayFrontendMusic();
        audio.setMusicVolume(gTitleScreenVars.musicVolume / 100.f);
        audio.setEffectsVolume(gTitleScreenVars.sfxVolume / 100.f);
        audio.pauseMusic(!RegistrySettings.MusicOn);
        if (scripted)
            FrEnableSoundTrace();
        TimeStep = 0;
        camera.Update();
        if (argc > 1 && std::string(argv[1]) == "--test-audio") {
            void FrTestSpatialAudio();
            FrTestSpatialAudio();
            testFrames = 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-gameplay") {
            void FrTestGameplayAudio();
            void FrTestPickupDistribution();
            FrTestGameplayAudio();
            FrTestPickupDistribution();
            testFrames = 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-shockwave") {
            void FrTestShockwaveTiming();
            FrTestShockwaveTiming();
            testFrames = 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-fades") {
            void FrTestFades(fr::VulkanRenderer&);
            FrTestFades(renderer);
            testFrames = 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-custom-assets") {
            void FrTestAssetScope(fr::VulkanRenderer&);
            FrTestAssetScope(renderer);
            testFrames = 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-sky") {
            void FrTestSky(fr::VulkanRenderer&);
            FrTestSky(renderer);
            testFrames = 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-model-lighting") {
            void FrTestModelLighting(fr::VulkanRenderer&);
            FrTestModelLighting(renderer);
            testFrames = 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-loading-screen") {
            void FrTestLoadingScreen(fr::VulkanRenderer&);
            FrTestLoadingScreen(renderer);
            screenshotPath = "build/loading-logo.bmp";
            screenshot(renderer, false);
            screenshotPath = "build/frontend-vulkan.bmp";
            testFrames = 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-pause-tracks") {
            void FrTestPauseTrackSelection();
            FrTestPauseTrackSelection();
            testFrames = 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-water-contact") {
            void FrTestWaterContact();
            FrTestWaterContact();
            void FrTestEffectClipping();
            FrTestEffectClipping();
            testFrames = 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-particles") {
            void FrTestParticleProperties();
            FrTestParticleProperties();
            testFrames = 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-custom-animations") {
            void FrTestCustomAnimationPoses();
            FrTestCustomAnimationPoses();
            testFrames = 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-start-camera") {
            void FrTestStartCamera();
            FrTestStartCamera();
            testFrames = 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-unlocks") {
            void FrTestUnlocks();
            FrTestUnlocks();
            testFrames = 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-progress") {
            void FrTestProgress();
            FrTestProgress();
            testFrames = 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-dreamcast-cup") {
            void FrTestDreamcastCup();
            FrTestDreamcastCup();
            testFrames = 0;
        }
        if (scripted && argc > 3 && std::string(argv[3]) == "--podium") {
            CupTable.LocalPlayerPos = 1;
            CupTable.CupType = 1;
            for (int i = 0; i < 4; ++i)
                CupTable.WinLoseCarType[i] = i;
            g_bShowWinLoseSequence = TRUE;
            void FrBeginPodium();
            FrBeginPodium();
        }
        for (auto& c : g_Controllers)
            c.dwLastMenuInput = MENU_INPUT_CODE_NONE;
        bool directRaceStart = scripted && argc > 4 && std::string(argv[3]) == "--race";
        int raceArgumentEnd = 5;
        while (raceArgumentEnd < argc && strncmp(argv[raceArgumentEnd], "--", 2) != 0)
            ++raceArgumentEnd;
        if (directRaceStart) {
            GameSettings.GameType = GAMETYPE_SINGLE;
            gTitleScreenVars.iLevelNum =
                (argv[4][0] >= '0' && argv[4][0] <= '9') ? atoi(argv[4]) : GetLevelNum(argv[4]);
            if (gTitleScreenVars.iLevelNum < 0)
                throw std::runtime_error("Unknown test track");
            g_bTitleScreenRunGame = TRUE;
            g_pActiveStateEngine = nullptr;
            if (raceArgumentEnd > 5)
                gTitleScreenVars.reverse = atoi(argv[5]);
            if (raceArgumentEnd > 6)
                gTitleScreenVars.mirror = atoi(argv[6]);
            if (raceArgumentEnd > 7)
                GameSettings.GameType = atoi(argv[7]);
            if (GameSettings.GameType == GAMETYPE_CHAMPIONSHIP)
                gTitleScreenVars.CupType = raceArgumentEnd > 8 ? atoi(argv[8]) : 1;
            if (GameSettings.GameType == GAMETYPE_CHAMPIONSHIP && gTitleScreenVars.CupType == 5) { void FrCustomTest(); FrCustomTest(); }
        }
        for (int i = 3; i < argc; ++i) if (std::string(argv[i]) == "--benchmark-replay") {
            if (!directRaceStart || i + 1 >= argc || steps.size() != 1 || steps[0].button != "NONE" ||
                !steps[0].capture.empty() || !steps[0].expected.empty())
                throw std::runtime_error("Benchmark replay requires --test-menu with one assertion-free NONE step and --race");
            FrBenchmarkReplayConfigure(argv[++i]);
        }
        const bool benchmarkReplay = FrBenchmarkReplayActive();
        if (benchmarkReplay) {
            // Use the isolated reference benchmark profile, without changing
            // saved user settings or disabling the engines' audio updates.
            gTitleScreenVars.musicVolume = gTitleScreenVars.sfxVolume = 0;
            RegistrySettings.MusicVol = RegistrySettings.SfxVol = 0;
            g_SoundEngine.SetVolume(0);
            audio.setMusicVolume(0); audio.setEffectsVolume(0);
        }
        auto previous = std::chrono::steady_clock::now();
        int frame = 0;
        bool done = false;
        bool racing = false;
        bool frontendFadeStarted = false;
        int loadingFrames = 0;
        bool editorLoading = false;
        // A menu background race is loading (FrBackdropRacing once it runs).
        bool backdropLoading = false;
        bool frontendSwitchFading = false, frontendSwitchLoading = false;
        auto beginBackdropLoad = [&] {
            FrPrepareBackdropRace();
            FrLoadRaceLoadingTextures();
            loadingFrames = 2;
            backdropLoading = true;
        };
        auto unloadBackdrop = [&] {
            if (!FrBackdropRacing)
                return;
            FrBackdropUseRaceSettings();
            FrBackdropKeepMenus = TRUE;
            FrUnloadRace(scene);
            FrBackdropKeepMenus = FALSE;
            FrBackdropUseMenuSettings();
        };
        // Same scene setup as the return from a race to the frontend.
        auto loadFrontendScene = [&](short initialPos, short newPos) {
            FrSetAssetScope(FrFrontendDirectory().c_str(), FALSE);
            FrRefreshAssetTextures();
            FrLoadFrontendCameras();
            scene.load(FrFrontendDirectory().c_str());
            RenderSettings.NearClip = 4;
            RenderSettings.FarClip = 10000;
            RenderSettings.ZedDrawDist = 9996;
            RenderSettings.ZedFarDivDist = 10000.f / 9996;
            RenderSettings.ZedFarMulNear = 40000;
            LoadTextureClever("gfx/envfront.bmp", TPAGE_ENVSTILL, 256, 256, 0, 1, FALSE);
            for (int i = 0; i < 3; ++i) {
                char path[128];
                sprintf(path, "cars/misc/carbox%d.bmp", i + 1);
                LoadTextureClever(path, TPAGE_FX1 + i, 256, 256, 0, 1, FALSE);
            }
            InitCameras();
            camera.m_pCamera = AddCamera(0, 0, 0, 0, CAMERA_FLAG_PRIMARY);
            camera.m_pOldCamPos = nullptr;
            CAM_MainCamera = camera.m_pCamera;
            camera.SetMoveTime(TS_CAMERA_MOVE_TIME);
            camera.SetInitalPos(initialPos);
            camera.SetNewPos(newPos);
            FrLoadFrontendObjects(scene);
            FrPlayFrontendMusic();
            FrBackdropLoadedKey = FrBackdropKey();
        };
        auto loadRaceSafely = [&]() {
            const auto* requestedLevel=GetLevelInfo(GameSettings.Level);
            const std::string context=std::string("Track/car loading: ")+(requestedLevel?requestedLevel->szName:"unknown track");
            try { FrLoadRace(scene); return true; }
            catch(const std::exception& error) {
                FrReportContentError(context.c_str(),error.what());
                FrBackdropKeepMenus=FALSE;
                FrUnloadRace(scene);
                scene.clear();
                fr_online::leave();
                racing=false; backdropLoading=false; frontendFadeStarted=false;
                g_bTitleScreenRunGame=FALSE;
                GameLoopQuit=GAMELOOP_QUIT_OFF;
                ReplayMode=FALSE;
                GameSettings.Paws=FALSE;
                GameSettings.Mirrored=GameSettings.Reversed=FALSE;
                GameSettings.Level=LEVEL_FRONTEND;
                GameSettings.GameType=GAMETYPE_FRONTEND;
                if(FrTrackEditorTestDriving()) {
                    FrTrackEditorReturnFromDrive();
                } else {
                    // Do not retry a damaged custom background during recovery.
                    FrBackdropMode=FR_BACKDROP_FRONTEND;
                    FrFrontendName="frontend";
                    FrFrontendChoice="frontend";
                    FrFrontendReload=FALSE;
                    loadFrontendScene(TITLESCREEN_CAMPOS_START,TITLESCREEN_CAMPOS_RACE);
                    g_TopLevelMenuStateEngine.MakeActive(nullptr);
                    FrSplitReturnFrontend();
                }
                SetFadeEffect(FADE_UP);
                return false;
            }
        };
        float testTimeStep = 1.f / 60;
        bool testRealtime = benchmarkReplay;
        bool testWindowFocus = false;
        double timerRemainder = 0, wallTimerRemainder = 0;
        std::set<int> testedCars;
        fr_online::configure(argc, argv);
        if (fr_online::testing())
            testFrames = 2000000;
        auto fpsSampleStart = previous;
        unsigned fpsSampleFrames = 0;
        wchar_t fpsText[32] = L"FPS: ...";
        int startup = (interactive || (scripted && argc > 3 && std::string(argv[3]) == "--startup")) ? 1 : 0;
        float startupTime = 0;
        int startupSlide = 0;
        bool slideLeaving = false, startupConfirmHeld = false;
        if (scripted)
            for(int i=3;i<argc;++i) if(std::string(argv[i])=="--no-startup-intro") FrStartupIntro=0;
        auto showStartupMenu = [&] {
            startup=0;
            g_pMenuHeader->ClearMenuHeader();
            g_SplashScreenStateEngine.MakeActive(nullptr);
            if(FrBackdropWantsRace()) beginBackdropLoad();
            else {
                camera.SetInitalPos(TITLESCREEN_CAMPOS_INIT);
                camera.SetNewPos(TITLESCREEN_CAMPOS_INIT);
                camera.Update();
                FrPlayFrontendMusic();
            }
            SetFadeEffect(FADE_UP);
            previous=std::chrono::steady_clock::now();
        };
        if (startup && !FrStartupIntro) showStartupMenu();
        if (startup) {
            audio.pauseMusic(true);
            SetFadeEffect(FADE_UP);
        }
        const auto initialCars = gTitleScreenVars.numberOfCars, initialLaps = gTitleScreenVars.numberOfLaps,
                   initialMusic = gTitleScreenVars.musicVolume, initialSfx = gTitleScreenVars.sfxVolume;
        const bool serialFrame = std::getenv("FREEVOLT_SERIAL_FRAME") != nullptr;
        fr::FrameWorker frameWorker([&] {
            static fr::CpuProfile<2> timing("audio", {"voices", "mixSubmit"});
            timing.begin();
            g_SoundEngine.UpdateAll();
            timing.mark(0);
            audio.update();
            timing.mark(1);
            timing.end();
        });
        while (!done && (interactive || frame < testFrames)) {
            if (!FrPumpDesktopEvents()) {
                done = true;
                break;
            }
            {
                unsigned w, h;
                FrDesktopPixelSize(w, h);
                if (!w || !h) {
                    Sleep(16);
                    continue;
                }
                renderer.resize(w, h);
                renderer.setVsync(FrDesktopVsync() != 0);
                renderer.setAntialiasing(uint32_t(FrDesktopMsaaSamples()), FrDesktopFxaa() != 0);
                renderer.setTextureFiltering(FrDesktopTrilinear() != 0, FrDesktopAnisotropy());
                FrSetDisplayAspect(float(w) / h);
                if (benchmarkReplay && frame == 0)
                    printf("GAUGE_VIDEO width=%u height=%u msaa=%ld fxaa=%ld trilinear=%ld anisotropy=%.1f music=0 sfx=0\n",
                           w, h, FrDesktopMsaaSamples(), FrDesktopFxaa(), FrDesktopTrilinear(), FrDesktopAnisotropy());
            }
            if (interactive) FrLimitDesktopFrame();
            auto now = std::chrono::steady_clock::now();
            const double frameIntervalMs = std::chrono::duration<double, std::milli>(now - previous).count();
            TimeStep = (interactive || fr_online::testing() || testRealtime)
                           ? (std::min)(.05f, std::chrono::duration<float>(now - previous).count())
                           : testTimeStep;
            previous = now;
            for (auto& c : g_Controllers)
                c.dwMenuInput = MENU_INPUT_CODE_NONE;
            if (interactive) {
                FrSetDrivingInput(racing && !FrReplayPlaying() && !GameSettings.Paws && !g_pActiveStateEngine &&
                                  (FrSplitInput.racing || !(PLR_LocalPlayer && PLR_LocalPlayer->RaceFinishTime)));
                FrReadDesktopControllers(window);
                FrTranslateControllerInputs();
            }
            if (!interactive) {
                auto& c = g_Controllers[0];
                c.wLastButtons = c.wButtons;
                c.wButtons = 0;
                std::fill(std::begin(c.bAnalogButtons), std::end(c.bAnalogButtons), 0);
                if (scripted) {
                    for (const auto& step : steps)
                        if (frame == step.start) {
                            if (step.button == "FOCUS_IN" || step.button == "FOCUS_OUT") {
                                // Exercise WM_SETFOCUS/WM_KILLFOCUS on the hidden test window
                                // without activating another application on the desktop.
                                testWindowFocus = true;
                                HWND target = step.button == "FOCUS_IN" ? window : nullptr;
                                SetFocus(target);
                                if (GetFocus() != target)
                                    throw std::runtime_error("Window focus transition failed");
                            }
                            if (step.button.rfind("TIMESTEP:", 0) == 0) {
                                testRealtime = false;
                                testTimeStep = std::stof(step.button.substr(9));
                                if (!(testTimeStep > 0 && testTimeStep <= .05f))
                                    throw std::runtime_error("Invalid test timestep");
                                TimeStep = testTimeStep;
                            }
                            if (step.button == "TEST_REALTIME") {
                                testRealtime = true;
                                TimeStep = (std::min)(.05f, float(frameIntervalMs * .001));
                                puts("BENCHMARK real-time simulation enabled");
                            }
                            if (step.button == "MISSING_ASSETS_TEST") {
                                extern void FrTestMissingAssets();
                                FrTestMissingAssets();
                            }
                            FrCarAssetsTestAction(step.button.c_str());
                            if (step.button.rfind("CHECK_SELECTORS:", 0) == 0) {
                                extern void FrTestMenuSelectorNavigation(long);
                                FrTestMenuSelectorNavigation(std::stol(step.button.substr(16)));
                            }
                            FrDesktopTestAction(step.button.c_str());
                            if (step.button == "CHECK_FPS_SETTINGS") {
                                extern void FrTestVideoSettings();
                                FrTestVideoSettings();
                            }
                            FrTrackEditorTestAction(step.button.c_str());
                            if (FrTrackEditorActive() && (scene.polygonCount() || scene.instanceCount() ||
                                FrBackdropRacing || CAM_MainCamera || g_pActiveStateEngine))
                                throw std::runtime_error("Editor retained frontend/race world or state engine");
                            if (step.button.rfind("HUD:", 0) == 0) {
                                long scale, center;
                                if (sscanf(step.button.c_str(), "HUD:%ld:%ld", &scale, &center) != 2 ||
                                    scale < 50 || scale > 150 || center < 0 || center > 100)
                                    throw std::runtime_error("Invalid HUD test settings");
                                FrHudScale = scale;
                                FrHudCenter = center;
                            }
                            if (racing && !loadingFrames)
                                FrRaceTestAction(step.button.c_str());
                            fr_online::testAction(step.button.c_str());
                            if (step.button.rfind("NAME:", 0) == 0) {
                                FrNameChar(1);
                                for (unsigned char ch : step.button.substr(5))
                                    FrNameChar(ch);
                            }
                            if ((step.button == "A" || step.button == "RACE" || step.button == "QUIT"))
                                c.bAnalogButtons[FV_GAMEPAD_A] = 255;
                            if (step.button == "STANDINGS")
                                c.wButtons = XINPUT_GAMEPAD_BACK;
                            if (step.button == "START")
                                c.wButtons = XINPUT_GAMEPAD_START;
                            if (step.button == "B")
                                c.bAnalogButtons[FV_GAMEPAD_B] = 255;
                            if (step.button == "X")
                                c.bAnalogButtons[FV_GAMEPAD_X] = 255;
                            if (step.button == "Y")
                                c.bAnalogButtons[FV_GAMEPAD_Y] = 255;
                            if (step.button == "UP")
                                c.wButtons = XINPUT_GAMEPAD_DPAD_UP;
                            if (step.button == "DOWN")
                                c.wButtons = XINPUT_GAMEPAD_DPAD_DOWN;
                            if (step.button == "LEFT")
                                c.wButtons = XINPUT_GAMEPAD_DPAD_LEFT;
                            if (step.button == "RIGHT")
                                c.wButtons = XINPUT_GAMEPAD_DPAD_RIGHT;
                        }
                } else if (!fr_online::testing())
                    c.bAnalogButtons[FV_GAMEPAD_A] =
                        (frame == 90 || frame == 210 || frame == 450 || frame == 700) ? 255 : 0;
                if (scripted)
                    for (const auto& step : steps)
                        if (frame >= step.start && frame <= step.end && step.button == "DRIVE")
                            c.wButtons |= XINPUT_GAMEPAD_DPAD_UP;
                if (scripted)
                    for (const auto& step : steps)
                        if (frame >= step.start && frame <= step.end && step.button == "HOLD_A")
                            c.bAnalogButtons[FV_GAMEPAD_A] = 255;
                if (scripted)
                    for (const auto& step : steps)
                        if (frame >= step.start && frame <= step.end && step.button == "HOLD_START")
                            c.wButtons |= XINPUT_GAMEPAD_START;
                if (scripted)
                    for (const auto& step : steps)
                        if (frame >= step.start && frame <= step.end && step.button == "HOLD_STANDINGS" &&
                            !GameSettings.Paws && !g_pActiveStateEngine)
                            c.wButtons |= XINPUT_GAMEPAD_BACK;
                FrTranslateControllerInputs();
            }
            if (scripted) for (const auto& step : steps) if (frame == step.start) {
                void FrSplitTestAction(const char*);
                FrSplitTestAction(step.button.c_str());
                FrReplayTestAction(step.button.c_str());
                FrPhotoTestAction(step.button.c_str());
                if (step.button == "CUSTOM_CUP_CHECK") { void FrCustomCheckRace(int); FrCustomCheckRace(CupTable.RaceNum); }
                if (step.button == "CUSTOM_CUP_TEST") { void FrCustomTest(); FrCustomTest(); }
                if (step.button == "MENU_TITLE_CHECK") { void FrCheckMenuTitleSettled(); FrCheckMenuTitleSettled(); }
            }
            // Battle clocks use elapsed wall time, independently of the physics step cap.
            extern unsigned long FrWallTimerDiff;
            wallTimerRemainder +=
                (interactive || fr_online::testing() || testRealtime) ? frameIntervalMs : double(TimeStep) * 1000;
            FrWallTimerDiff = static_cast<unsigned long>(wallTimerRemainder);
            wallTimerRemainder -= FrWallTimerDiff;
            extern unsigned long TimerDiff;
            timerRemainder += double(TimeStep) * 1000;
            TimerDiff = DWORD(timerRemainder);
            timerRemainder -= TimerDiff;
            TimerCurrent += TimerDiff;
            fr_online::pump();
            for (const auto& command : FrDebugCommands())
                FrDebugCommand(command, racing && !loadingFrames);
            // A host can disappear after Start but before the loading screen.
            // Restore a menu instead of interpreting the cleared start flag and
            // absent menu engine as the user's request to exit the application.
            if (!racing && fr_online::racing() && !fr_online::active()) {
                fr_online::returnFrontend();
                fr_online::showLobby();
                frontendFadeStarted = false;
                SetFadeEffect(FADE_UP);
            }
            if (fr_online::testing() && std::getenv("FREEVOLT_TEST_BATTLE_NOTICES") && racing &&
                !loadingFrames && AllPlayersReady) {
                static int noticeOwner = -2;
                static ULONGLONG noticeSince = 0;
                static unsigned captured = 0;
                const int owner = FoxObj && FoxObj->player ? int(FoxObj->player->Slot) : -1;
                if (owner != noticeOwner) {
                    noticeOwner = owner;
                    noticeSince = GetTickCount64();
                }
                const unsigned bit = owner < 0 ? 1 : 2;
                if (!(captured & bit) && GetTickCount64() - noticeSince > 300) {
                    const std::string path = std::string("build/battle-notice-") +
                                             (fr_online::host() ? "host-" : "client-") +
                                             (owner < 0 ? "unclaimed.bmp" : "captured.bmp");
                    screenshotPath = path.c_str();
                    screenshot(renderer, false);
                    captured |= bit;
                    screenshotPath = "build/frontend-vulkan.bmp";
                }
            }
            if (fr_online::testing() && std::getenv("FREEVOLT_TEST_BOT_DEBUG") && racing && !loadingFrames &&
                AllPlayersReady) {
                static ULONGLONG debugSince = GetTickCount64();
                static bool debugCaptured = false;
                if (!debugCaptured && GetTickCount64() - debugSince > 10000) {
                    screenshotPath =
                        fr_online::host() ? "build/bot-debug-host.bmp" : "build/bot-debug-client.bmp";
                    screenshot(renderer, false);
                    screenshotPath = "build/frontend-vulkan.bmp";
                    debugCaptured = true;
                }
            }
            if (fr_online::testing()) {
                Sleep(1);
                if (fr_online::testComplete()) {
                    screenshotPath = fr_online::host() ? "build/online-host.bmp" : "build/online-client.bmp";
                    screenshot(renderer, false);
                    done = true;
                    break;
                }
            }
            // Desktop Enter maps to engine A; accept it alongside controller Start.
            const bool startHeld = (g_Controllers[0].wButtons & XINPUT_GAMEPAD_START) != 0 ||
                                   g_Controllers[0].bAnalogButtons[FV_GAMEPAD_A] > 30;
            const bool startPressed = startHeld && !startupConfirmHeld;
            startupConfirmHeld = startHeld;
            if (startup == 1) {
                startupTime += TimeStep;
                if (!slideLeaving && (startPressed || startupTime >= 2.6666667f)) {
                    extern REAL FadeTime;
                    const float visibility = FadeTime;
                    const bool entering = GetFadeEffect() == FADE_UP;
                    slideLeaving = true;
                    SetFadeEffect(FADE_DOWN);
                    if (entering)
                        FadeTime = (std::min)(1.f, (std::max)(0.f, visibility));
                }
                if (slideLeaving && GetFadeEffect() == FADE_DOWN_DONE) {
                    ++startupSlide;
                    startupTime = 0;
                    slideLeaving = false;
                    for (auto& c : g_Controllers)
                        c.dwMenuInput = MENU_INPUT_CODE_NONE;
                    if (startupSlide == 2) {
                        if (FrIntroInstalled()) {
                            FrBeginIntro(scene);
                            startup = 2;
                            previous = std::chrono::steady_clock::now();
                        } else {
                            // The image slides do not depend on the 3D intro track.
                            showStartupMenu();
                        }
                    }
                    SetFadeEffect(FADE_UP);
                }
            }
            if (startup == 2 || startup == 3) {
                const bool skip = g_Controllers[0].dwMenuInput != MENU_INPUT_CODE_NONE;
                const bool introEnded = FrUpdateIntro() != 0;
                if (startup == 2 && (introEnded || skip)) {
                    startup = 3;
                    SetFadeEffect(FADE_DOWN);
                }
                // Keep drawing the original scene until the standard fade is black.
                if (startup == 3 && GetFadeEffect() == FADE_DOWN_DONE && FrBackdropWantsRace()) {
                    // The menus open over a background race instead of a frontend scene.
                    FrEndIntro();
                    GameSettings.Level = LEVEL_FRONTEND;
                    GameSettings.GameType = GAMETYPE_FRONTEND;
                    g_pMenuHeader->ClearMenuHeader();
                    g_SplashScreenStateEngine.MakeActive(nullptr);
                    for (auto& c : g_Controllers)
                        c.dwMenuInput = MENU_INPUT_CODE_NONE;
                    startup = 0;
                    beginBackdropLoad();
                    previous = std::chrono::steady_clock::now();
                }
                if (startup == 3 && GetFadeEffect() == FADE_DOWN_DONE) {
                    FrEndIntro();
                    GameSettings.Level = LEVEL_FRONTEND;
                    GameSettings.GameType = GAMETYPE_FRONTEND;
                    FrSetAssetScope(FrFrontendDirectory().c_str(), FALSE);
                    FrRefreshAssetTextures();
                    FrLoadFrontendCameras();
                    scene.load(FrFrontendDirectory().c_str());
                    RenderSettings.NearClip = 4;
                    RenderSettings.FarClip = 10000;
                    RenderSettings.ZedDrawDist = 9996;
                    RenderSettings.ZedFarDivDist = 10000.f / 9996;
                    RenderSettings.ZedFarMulNear = 40000;
                    for (int i = 0; i < 3; ++i) {
                        char path[128];
                        sprintf(path, "cars/misc/carbox%d.bmp", i + 1);
                        LoadTextureClever(path, TPAGE_FX1 + i, 256, 256, 0, 1, FALSE);
                    }
                    InitCameras();
                    camera.m_pCamera = AddCamera(0, 0, 0, 0, CAMERA_FLAG_PRIMARY);
                    camera.m_pOldCamPos = nullptr;
                    CAM_MainCamera = camera.m_pCamera;
                    camera.SetInitalPos(TITLESCREEN_CAMPOS_INIT);
                    camera.SetNewPos(TITLESCREEN_CAMPOS_INIT);
                    camera.SetMoveTime(TS_CAMERA_MOVE_TIME);
                    camera.Update();
                    FrLoadFrontendObjects(scene);
                    g_pMenuHeader->ClearMenuHeader();
                    g_SplashScreenStateEngine.MakeActive(nullptr);
                    for (auto& c : g_Controllers)
                        c.dwMenuInput = MENU_INPUT_CODE_NONE;
                    startup = 0;
                    FrPlayFrontendMusic();
                    SetFadeEffect(FADE_UP);
                    previous = std::chrono::steady_clock::now();
                }
            }
            if (!startup && !racing && !backdropLoading && !editorLoading && !FrTrackEditorActive() && !FrTrackEditorTransition() && !g_pActiveStateEngine && !g_bShowWinLoseSequence) {
                extern BOOL g_bTitleScreenRunGame;
                if (g_bTitleScreenRunGame) {
                    if (!directRaceStart && !frontendFadeStarted) {
                        SetFadeEffect(FADE_DOWN);
                        frontendFadeStarted = true;
                        if (!FrTrackEditorTestDriving()) {
                            camera.SetNewPos(TITLESCREEN_CAMPOS_INTO_TRACKSCREEN);
                            camera.SetMoveTime(.25f);
                        }
                    }
                    if (directRaceStart || GetFadeEffect() == FADE_DOWN_DONE) {
                        unloadBackdrop();
                        if (FrTrackEditorTestDriving()) FrReleaseTrackEditorResources();
                        SetRaceData();
                        FrLoadRaceLoadingTextures();
                        loadingFrames = 2;
                        racing = true;
                        directRaceStart = false;
                        frontendFadeStarted = false;
                    }
                } else
                    done = true;
            }
            if (racing && !loadingFrames && GameLoopQuit != GAMELOOP_QUIT_OFF &&
                GetFadeEffect() != FADE_DOWN && GetFadeEffect() != FADE_DOWN_DONE)
                SetFadeEffect(FADE_DOWN);
            if (racing && !loadingFrames && GameLoopQuit != GAMELOOP_QUIT_OFF &&
                GetFadeEffect() == FADE_DOWN_DONE) {
                auto request = GameLoopQuit;
                FrPrepareRaceTransition(request);
                FrUnloadRace(scene);
                fr_online::prepareRaceTransition();
                GameLoopQuit = GAMELOOP_QUIT_OFF;
                if (request == GAMELOOP_QUIT_CHAMP_CONTINUE) {
                    long FrAdvanceCup();
                    if (!FrAdvanceCup())
                        request = GAMELOOP_QUIT_FRONTEND;
                }
                if (g_bShowWinLoseSequence && !FrResolvePodiumFrontend()) {
                    // No podium scenery is installed: return to the normal menu background.
                    g_bShowWinLoseSequence = FALSE;
                    if (!FrBackdropWantsRace())
                        FrBackdropMode = FR_BACKDROP_RANDOM_TRACK;
                }
                if (request == GAMELOOP_QUIT_CHAMP_CONTINUE || request == GAMELOOP_QUIT_RESTART ||
                    request == GAMELOOP_QUIT_REPLAY || request == GAMELOOP_QUIT_RESTART_REPLAY) {
                    GameSettings.Level = GetLevelNum(StartData.LevelDir);
                    FrLoadRaceLoadingTextures();
                    loadingFrames = 2;
                } else if (FrTrackEditorTestDriving()) {
                    racing = false;
                    g_bTitleScreenRunGame = FALSE;
                    scene.clear();
                    FrTrackEditorReturnFromDrive();
                } else if (FrBackdropWantsRace() && !g_bShowWinLoseSequence && !fr_online::active() && !FrTrackEditorTestDriving()) {
                    // Back to the menus over a new background race (the podium keeps the frontend).
                    racing = false;
                    g_bTitleScreenRunGame = FALSE;
                    GameSettings.Level = LEVEL_FRONTEND;
                    GameSettings.GameType = GAMETYPE_FRONTEND;
                    g_TopLevelMenuStateEngine.MakeActive(nullptr);
                    FrSplitReturnFrontend();
                    beginBackdropLoad();
                } else {
                    racing = false;
                    g_bTitleScreenRunGame = FALSE;
                    GameSettings.Level = LEVEL_FRONTEND;
                    GameSettings.GameType = GAMETYPE_FRONTEND;
                    FrBackdropLoadedKey = FrBackdropWantsRace() ? std::string() : FrBackdropKey();
                    // The menu/podium world is never a mirrored or reversed race.
                    GameSettings.Mirrored = GameSettings.Reversed = FALSE;
                    FrSetAssetScope(FrFrontendDirectory().c_str(), FALSE);
                    FrRefreshAssetTextures();
                    FrLoadFrontendCameras();
                    scene.load(FrFrontendDirectory().c_str());
                    RenderSettings.NearClip = 4;
                    RenderSettings.FarClip = 10000;
                    RenderSettings.ZedDrawDist = 9996;
                    RenderSettings.ZedFarDivDist = 10000.f / 9996;
                    RenderSettings.ZedFarMulNear = 40000;
                    LoadTextureClever("gfx/envfront.bmp", TPAGE_ENVSTILL, 256, 256, 0, 1, FALSE);
                    for (int i = 0; i < 3; ++i) {
                        char path[128];
                        sprintf(path, "cars/misc/carbox%d.bmp", i + 1);
                        LoadTextureClever(path, TPAGE_FX1 + i, 256, 256, 0, 1, FALSE);
                    }
                    InitCameras();
                    camera.m_pCamera = AddCamera(0, 0, 0, 0, CAMERA_FLAG_PRIMARY);
                    camera.m_pOldCamPos = nullptr;
                    CAM_MainCamera = camera.m_pCamera;
                    camera.SetMoveTime(TS_CAMERA_MOVE_TIME);
                    camera.SetInitalPos(TITLESCREEN_CAMPOS_START);
                    camera.SetNewPos(TITLESCREEN_CAMPOS_RACE);
                    FrLoadFrontendObjects(scene);
                    g_TopLevelMenuStateEngine.MakeActive(nullptr);
                    FrSplitReturnFrontend();
                    if (fr_online::racing())
                        fr_online::returnFrontend();
                    if (g_bShowWinLoseSequence) {
                        void FrBeginPodium();
                        FrBeginPodium();
                    }
                    FrPlayFrontendMusic();
                    FrTrackEditorReturnFromDrive();
                    SetFadeEffect(FADE_UP);
                }
                previous = std::chrono::steady_clock::now();
            }
            if (FrFrontendReload && !FrTrackEditorActive() && !FrTrackEditorTransition() && !racing && !startup && !backdropLoading && !loadingFrames &&
                !frontendSwitchFading && !fr_online::active()) {
                FrFrontendReload = false;
                frontendSwitchFading = true;
                SetFadeEffect(FADE_DOWN);
            }
            if (frontendSwitchFading) {
                // Keep the live menu and its selection, but ignore navigation during the transition.
                g_Controllers[0].dwMenuInput = MENU_INPUT_CODE_NONE;
                if (GetFadeEffect() == FADE_DOWN_DONE) {
                    frontendSwitchFading = false;
                    frontendSwitchLoading = true;
                    FrLoadRaceLoadingTextures();
                    loadingFrames = 2;
                }
            }
            if (FrTrackEditorTransition() && !loadingFrames && !racing && !startup) {
                editorLoading = true;
                FrLoadRaceLoadingTextures();
                loadingFrames = 20;
                printf("Track editor: loading %s\n", FrTrackEditorTransition() > 0 ? "editor" : "frontend");
            }
            if (interactive && !racing && !startup && !FrTrackEditorTestDriving()) {
                void FrSaveChangedSelection(const char*);
                FrSaveChangedSelection("saves/freevolt.cfg");
            }
            const auto profileStart = std::chrono::steady_clock::now();
            const bool wasPodium = g_bShowWinLoseSequence != 0;
            // Geometry pixel comparisons can hold flicker constant and omit random particles. Ordinary play
            // and performance benchmarks retain the original animated lights.
            if (stableTestEffects)
                for (int i = 0; i < LIGHT_MAX; ++i)
                    Light[i].Flag &= ~LIGHT_FLICKER;
            double updateMs = 0, sceneMs = 0;
            FrBeginGraphics(renderer);
            FrSetUiRendering(0);
            FrBeginMenuTitleFrame();
            if (startup == 1) {
                FrSetUiRendering(1);
                FrDrawStartupSlide(startupSlide);
            } else if (startup == 2 || startup == 3) {
                FrDrawIntro(scene);
            } else if (loadingFrames) {
                FrSetUiRendering(1);
                FrDrawRaceLoadingScreen(editorLoading && FrTrackEditorTransition() > 0
                                            ? 2 : backdropLoading || frontendSwitchLoading || editorLoading);
            } else if (FrTrackEditorActive() || (FrTrackEditorTestDriving() && !racing)) {
                FrSetUiRendering(1);
                FrDrawTrackEditorScene();
                if (FrTrackEditorActive()) g_pMenuHeader->HandleMenus();
            } else if (racing) {
                FrUpdateRace();
                if (stableTestEffects)
                    InitSparks();
                auto t = std::chrono::steady_clock::now();
                updateMs = std::chrono::duration<double, std::milli>(t - profileStart).count();
                if (FrSplitInput.racing) FrSplitDrawViews();
                else { FrDrawRaceBackdrop(); scene.draw(); }
                auto s = std::chrono::steady_clock::now();
                sceneMs = std::chrono::duration<double, std::milli>(s - t).count();
                if (!FrSplitInput.racing) FrDrawRace();
            } else if (FrBackdropRacing) {
                // Menus over a background race: the race and the menus keep separate GameSettings.
                FrBackdropUseRaceSettings();
                FrUpdateRace();
                auto t = std::chrono::steady_clock::now();
                updateMs = std::chrono::duration<double, std::milli>(t - profileStart).count();
                FrDrawRaceBackdrop();
                scene.draw();
                auto s = std::chrono::steady_clock::now();
                sceneMs = std::chrono::duration<double, std::milli>(s - t).count();
                FrDrawBackdropRace();
                FrBackdropUseMenuSettings();
                FrDrawFrontendHudPreview();
                if (g_pActiveStateEngine) {
                    FrSetUiRendering(1);
                    g_pActiveStateEngine->Process();
                }
            } else {
                if (g_bShowWinLoseSequence) {
                    Reset3dPolyList();
                    ResetSemiList();
                    ResetMeshFxList();
                }
                FrUpdateFrontendObjects();
                if (frontendFadeStarted || g_bShowWinLoseSequence)
                    camera.Update();
                auto t = std::chrono::steady_clock::now();
                updateMs = std::chrono::duration<double, std::milli>(t - profileStart).count();
                FrDrawFrontendBackdrop();
                scene.draw();
                auto s = std::chrono::steady_clock::now();
                sceneMs = std::chrono::duration<double, std::milli>(s - t).count();
                FrDrawFrontendObjects();
                FrBeginSceneEffects();
                DrawAllCarShadows();
                if (g_bShowWinLoseSequence) {
                    Draw3dPolyList();
                    DrawSemiList();
                    ProcessWinLoseSequence();
                    DrawSparks();
                    FrFlushSceneTransparency();
                } else if (g_pActiveStateEngine) {
                    FrFlushSceneTransparency();
                    FrDrawFrontendHudPreview();
                    FrSetUiRendering(1);
                    g_pActiveStateEngine->Process();
                } else {
                    FrFlushSceneTransparency();
                }
            }
            if (wasPodium && !g_bShowWinLoseSequence)
                FrPlayFrontendMusic();
            FrSetUiRendering(1);
            if (loadingFrames) FrResetMenuTitle();
            else if (!FrPhotoActive()) FrDrawAnimatedMenuTitle();
            if (!FrPhotoActive() && !startup && !loadingFrames && (g_pActiveStateEngine || racing))
                FrDrawMenuHints(g_pMenuHeader, racing);
            if (!loadingFrames && !FrPhotoActive())
                DrawFadeShit();
            // Use real elapsed time, independent of the clamped simulation timestep.
            ++fpsSampleFrames;
            const double fpsElapsed = std::chrono::duration<double>(now - fpsSampleStart).count();
            if (fpsElapsed >= 0.5) {
                swprintf_s(fpsText, L"FPS: %.0f", fpsSampleFrames / fpsElapsed);
                fpsSampleFrames = 0;
                fpsSampleStart = now;
            }
            if (!FrPhotoActive() && !FrReplayHudHidden() && FrDesktopShowFps() && g_pFont) {
                const auto savedCanvas = fr::canvasState();
                const float scaleX = g_pFont->m_fXScaleFactor, scaleY = g_pFont->m_fYScaleFactor;
                const float slant = g_pFont->m_fSlantFactor;
                const float cursorX = g_pFont->m_fCursorX, cursorY = g_pFont->m_fCursorY;
                g_pFont->SetScaleFactors(.65f, .65f);
                g_pFont->SetSlantFactor(0);
                fr::canvasState().depthWrite = false;
                // Keep the line above the HUD "Lap" label, which starts at y=16.
                const float x = 8 - FrWideOffset(), y = 1 - FrTallOffset();
                g_pFont->Begin();
                g_pFont->DrawText(x + 1, y + 1, 0xff000000, fpsText);
                g_pFont->DrawText(x, y, 0xffffffff, fpsText);
                g_pFont->End();
                g_pFont->SetScaleFactors(scaleX, scaleY);
                g_pFont->SetSlantFactor(slant);
                g_pFont->m_fCursorX = cursorX;
                g_pFont->m_fCursorY = cursorY;
                fr::canvasState() = savedCanvas;
            }
            if (!racing && !startup && !loadingFrames && !FrPhotoActive() && !FrTrackEditorActive() && g_pFont) {
                const auto savedCanvas = fr::canvasState();
                const float sx = g_pFont->m_fXScaleFactor, sy = g_pFont->m_fYScaleFactor;
                const float slant = g_pFont->m_fSlantFactor, cx = g_pFont->m_fCursorX,
                            cy = g_pFont->m_fCursorY;
                g_pFont->SetScaleFactors(.65f, .65f);
                g_pFont->SetSlantFactor(0);
                WCHAR version[64];
                swprintf_s(version, L"Free-Volt %hs", FV_BUILD_VERSION);
                float width, height;
                g_pFont->GetTextExtent(version, &width, &height);
                fr::canvasState().depthWrite = false;
                const float x = 8 - FrWideOffset();
                const float y = 480 + FrTallOffset() - height - 8 - (debug ? height + 4 : 0);
                g_pFont->Begin();
                g_pFont->DrawText(x + 1, y + 1, 0xff000000, version);
                g_pFont->DrawText(x, y, 0xffffffff, version);
                g_pFont->End();
                g_pFont->SetScaleFactors(sx, sy);
                g_pFont->SetSlantFactor(slant);
                g_pFont->m_fCursorX = cx;
                g_pFont->m_fCursorY = cy;
                fr::canvasState() = savedCanvas;
            }
            // Draw last, above fades and every scene (including loading/intro),
            // with the game's font and yellow selection colour.
            if (!FrPhotoActive() && !FrReplayHudHidden() && debug && g_pFont) {
                const auto savedCanvas = fr::canvasState();
                const float sx = g_pFont->m_fXScaleFactor, sy = g_pFont->m_fYScaleFactor;
                const float slant = g_pFont->m_fSlantFactor, cx = g_pFont->m_fCursorX,
                            cy = g_pFont->m_fCursorY;
                g_pFont->SetScaleFactors(.65f, .65f);
                g_pFont->SetSlantFactor(0);
                float width, height;
                g_pFont->GetTextExtent(L"DEBUG MODE", &width, &height);
                fr::canvasState().depthWrite = false;
                const float x = 8 - FrWideOffset(), y = 480 + FrTallOffset() - height - 8;
                g_pFont->Begin();
                g_pFont->DrawText(x + 1, y + 1, 0xff000000, L"DEBUG MODE");
                g_pFont->DrawText(x, y, MENU_COLOR_OPAQUE | MENU_COLOR_YELLOW, L"DEBUG MODE");
                g_pFont->End();
                g_pFont->SetScaleFactors(sx, sy);
                g_pFont->SetSlantFactor(slant);
                g_pFont->m_fCursorX = cx;
                g_pFont->m_fCursorY = cy;
                fr::canvasState() = savedCanvas;
            }
            const auto profileSubmit = std::chrono::steady_clock::now();
            // Rendering reads frozen graphics buffers; audio reads game/voice state.
            if (scripted && racing && !loadingFrames)
                for (const auto& step : steps)
                    if (frame >= step.start && frame <= step.end &&
                        (step.button == "FINISH_DIGITS" || step.button == "FINISH_PLACES")) {
                        void FrDrawFinishDigitTest(long places);
                        FrDrawFinishDigitTest(step.button == "FINISH_PLACES");
                    }
            // Keep Vulkan/Win32 queue work on the window thread and overlap the
            // independent audio preparation. Join before mutating the next frame.
            static fr::CpuProfile<3> submitTiming("submit", {"render", "present", "audioJoin"});
            submitTiming.begin();
            if (!serialFrame)
                frameWorker.start();
            try {
                FrFlushGraphics();
                submitTiming.mark(0);
                // Frontend transitions can replace preview assets immediately after presentation.
                // Keep Win32 presentation on the window thread outside active races.
                const bool focused = interactive ? GetForegroundWindow() == window && GetFocus() == window
                                                 : !testWindowFocus || GetFocus() == window;
                renderer.present(focused && racing && !loadingFrames && !startup && !FrTrackEditorActive());
                submitTiming.mark(1);
            } catch (...) {
                if (!serialFrame)
                    frameWorker.finish();
                throw;
            }
            if (serialFrame) {
                g_SoundEngine.UpdateAll();
                audio.update();
            } else
                frameWorker.finish();
            FrPhotoSave(renderer);
            submitTiming.mark(2);
            submitTiming.end();
            if (profileEnabled && !loadingFrames && !startup) {
                static double update = 0, sceneTime = 0, objects = 0, submit = 0, frameTime = 0;
                static unsigned samples = 0;
                static std::vector<double> intervals;
                intervals.push_back(frameIntervalMs);
                frameTime += frameIntervalMs;
                update += updateMs;
                sceneTime += sceneMs;
                objects += std::chrono::duration<double, std::milli>(profileSubmit - profileStart).count() -
                           updateMs - sceneMs;
                submit += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() -
                                                                    profileSubmit)
                              .count();
                if (++samples == 600) {
                    printf("PROFILE update=%.3f scene=%.3f objects=%.3f submit=%.3f ms/frame fps=%.1f\n",
                           update / samples, sceneTime / samples, objects / samples, submit / samples,
                           1000 * samples / frameTime);
                    std::sort(intervals.begin(), intervals.end());
                    printf("FRAME_TIMES p50=%.3f p95=%.3f p99=%.3f max=%.3f over16=%zu over33=%zu\n",
                           intervals[299], intervals[569], intervals[593], intervals.back(),
                           size_t(intervals.end() -
                                  std::upper_bound(intervals.begin(), intervals.end(), 16.667)),
                           size_t(intervals.end() -
                                  std::upper_bound(intervals.begin(), intervals.end(), 33.333)));
                    intervals.clear();
                    update = sceneTime = objects = submit = frameTime = 0;
                    samples = 0;
                }
            }
            if (loadingFrames && !--loadingFrames) {
                if (editorLoading) {
                    editorLoading = false;
                    const bool enteringEditor = FrTrackEditorTransition() > 0;
                    if (enteringEditor) {
                        unloadBackdrop();
                        FrFreeFrontendObjects();
                        void FrReleaseScenePhysics();
                        FrReleaseScenePhysics();
                        scene.clear();
                        g_SoundEngine.StopAll();
                        if (g_DesktopAudio) g_DesktopAudio->stopMusic();
                        CAM_MainCamera = nullptr;
                        camera.m_pCamera = nullptr;
                        g_pActiveStateEngine = nullptr;
                        g_pMenuHeader->ClearMenuHeader();
                        GameSettings.GameType = GAMETYPE_EDITOR;
                        g_bTitleScreenRunGame = FALSE;
                    }
                    FrFinishTrackEditorTransition();
                    if (!enteringEditor) {
                        GameSettings.GameType = GAMETYPE_FRONTEND;
                        GameSettings.Level = LEVEL_FRONTEND;
                        loadFrontendScene(TITLESCREEN_CAMPOS_START, TITLESCREEN_CAMPOS_RACE);
                        g_TopLevelMenuStateEngine.MakeActive(nullptr);
                    }
                    SetFadeEffect(FADE_UP);
                } else if (frontendSwitchLoading) {
                    // Only replace scene resources after the loading screen has been presented.
                    frontendSwitchLoading = false;
                    unloadBackdrop();
                    if (FrBackdropWantsRace()) {
                        beginBackdropLoad();
                    } else {
                        FrFreeFrontendObjects();
                        void FrReleaseScenePhysics();
                        FrReleaseScenePhysics();
                        FrResolveBackdropFrontend(FrBackdropKey() != FrBackdropLoadedKey);
                        loadFrontendScene(TITLESCREEN_CAMPOS_OVERVIEW, TITLESCREEN_CAMPOS_OVERVIEW);
                        SetFadeEffect(FADE_UP);
                    }
                    if (interactive) FrSaveFrontendSettings();
                } else if (backdropLoading) {
                    FrBackdropKeepMenus = TRUE;
                    if(loadRaceSafely()) {
                        FrBackdropKeepMenus = FALSE;
                        FrStartBackdropRace();
                        FrBackdropLoadedKey = FrBackdropKey();
                    }
                    backdropLoading = false;
                } else if (FrReplayFinishLaunch()) {
                    loadRaceSafely();
                } else {
                    // A damaged archive returns to the frontend without starting
                    // a partially validated replay. Keep the error prompt active.
                    racing = false;
                    g_bTitleScreenRunGame = FALSE;
                    GameSettings.Level = LEVEL_FRONTEND;
                    GameSettings.GameType = GAMETYPE_FRONTEND;
                    beginBackdropLoad();
                }
                previous = std::chrono::steady_clock::now();
            }
            if(!startup && !loadingFrames && !racing) FrShowPendingContentError();
            if (scripted && !startup && !FrBackdropRacing && !backdropLoading &&
                g_pActiveStateEngine == &g_SplashScreenStateEngine) {
                for (int axis = 0; axis < 3; ++axis)
                    if ((std::abs)(camera.m_pCamera->WPos.v[axis] - camera.m_pCamPos->vEye.v[axis]) > .01f)
                        throw std::runtime_error("Press Start camera moved away from its fixed position");
            }
            if (scripted) {
                const auto previewTest = std::filesystem::path(argv[2]).filename().string();
                if (previewTest == "stationary-car-preview.txt" || previewTest == "platform-car-preview.txt") {
                    extern long FrCarPreviewLandingIsStable();
                    if (!FrCarPreviewLandingIsStable())
                        throw std::runtime_error("Selection preview bounced or failed to attach on landing");
                }
                for (const auto& step : steps)
                    if (frame == step.end) {
                        FrCheckCarAssets(step.capture.c_str());
                        if (step.capture == "options-saved-scaled-kph") {
                            std::ifstream saved(FrOptionsSavePath);
                            std::string key;
                            long units = -1;
                            while (saved >> key) {
                                if (key == "speed_units") { saved >> units; break; }
                                std::string rest;
                                std::getline(saved, rest);
                            }
                            if (units != SPEED_SCALEDKPH)
                                throw std::runtime_error("Options exit did not save Scaled KPH");
                        }
                        if ((step.capture == "race-camera" || step.capture == "rooftops-driving" ||
                             step.capture == "race-bruiser-loaded" || step.capture == "race-bruiser-driving") &&
                            (!racing || loadingFrames))
                            throw std::runtime_error("Compatibility test did not reach a running race");
                        if (step.capture=="content-custom-only" && g_pMenuHeader->menuItemCount!=1)
                            throw std::runtime_error("Custom-only cup menu contains missing stock cups");
                        if (step.capture=="content-single-modes" && g_pMenuHeader->menuItemCount!=3)
                            throw std::runtime_error("Single-player menu contains unavailable modes");
                        if (step.capture=="content-split-modes" && g_pMenuHeader->menuItemCount!=1)
                            throw std::runtime_error("Split-screen menu contains unavailable modes");
                        if (step.capture.rfind("name-wheel-", 0) == 0) {
                            extern long FrNameUsesPanel();
                            const bool expectPanel = FrFrontendName != "frontend" &&
                                FrLastInputDevice() != FV_PROMPT_KEYBOARD;
                            if (!!FrNameUsesPanel() != expectPanel)
                                throw std::runtime_error("Name entry did not select the expected wheel/keyboard UI");
                        }
                        if (step.capture.rfind("remembered-car-preview-", 0) == 0) {
                            extern long FrFrontendPreviewMatchesSelection();
                            if (gTitleScreenVars.PlayerData[0].iCarNum != CARID_DUSTMITE ||
                                !FrFrontendPreviewMatchesSelection())
                                throw std::runtime_error("Remembered car missing from frontend display");
                        }
                        if (step.capture.rfind("platform-car-preview-", 0) == 0) {
                            extern long FrCarPreviewFollowsPlatform();
                            if (!FrCarPreviewFollowsPlatform())
                                throw std::runtime_error("Selection preview is not following its moving platform");
                        }
                        if (step.capture.rfind("stationary-car-preview-", 0) == 0) {
                            extern long FrCarPreviewIsStationary();
                            if (!FrCarPreviewIsStationary())
                                throw std::runtime_error("Selection preview is still moving after landing");
                        }
                        if (step.capture.rfind("hud-values-", 0) == 0) {
                            if (!FrHudSettingsPreviewActive())
                                throw std::runtime_error("HUD settings preview is not active on the selected row");
                            long scale, center;
                            if (sscanf(step.capture.c_str(), "hud-values-%ld-%ld", &scale, &center) != 2 ||
                                FrHudScale != scale || FrHudCenter != center)
                                throw std::runtime_error("HUD settings step or limit failed");
                        }
                        if (fr::canvasTransform().scale != 1 || fr::canvasTransform().x != 0 ||
                            fr::canvasTransform().y != 0)
                            throw std::runtime_error("HUD transform leaked outside HUD drawing");
                        if (step.capture.rfind("standings-on", 0) == 0 && !FrRaceStandingsVisible())
                            throw std::runtime_error("Race standings should be enabled");
                        if (step.capture == "dreamcast-auto-settings" &&
                            (!FrDreamcastCup || g_pMenuHeader->menuItemCount != 11))
                            throw std::runtime_error("Automatic Dreamcast mode or settings menu mismatch");
                        if (step.capture.rfind("standings-off", 0) == 0 && FrRaceStandingsVisible())
                            throw std::runtime_error("Race standings should be disabled");
                        if (step.capture == "single-settings-same" || step.capture == "single-settings-category") {
                            const int expected=step.capture=="single-settings-same"?6:7;
                            if(g_pMenuHeader->menuItemCount!=expected) throw std::runtime_error("Single race settings visibility failed");
                        }
                        if (step.capture == "single-settings-race") {
                            extern long FrSingleSameCar, FrSingleBotRating;
                            if(!racing || StartData.PlayerNum!=gTitleScreenVars.numberOfCars ||
                               GameSettings.NumberOfLaps!=gTitleScreenVars.numberOfLaps ||
                               GameSettings.AllowPickups!=gTitleScreenVars.pickUps)
                                throw std::runtime_error("Single race settings were not applied");
                            for(int i=0;i<StartData.PlayerNum;++i) {
                                const auto& entry=StartData.PlayerData[i];
                                if(entry.PlayerType==PLAYER_LOCAL || FrSingleSameCar) {
                                    if(entry.CarType!=gTitleScreenVars.PlayerData[0].iCarNum)
                                        throw std::runtime_error("Single race changed the selected player car");
                                } else if(FrResolveBotRating(FrSingleBotRating,gTitleScreenVars.PlayerData[0].iCarNum)>=0 && CarInfo[entry.CarType].Rating!=FrResolveBotRating(FrSingleBotRating,gTitleScreenVars.PlayerData[0].iCarNum))
                                    throw std::runtime_error("Single race bot rating filter failed");
                            }
                            if(FrSingleSameCar && (StartData.PlayerNum!=MAX_RACE_CARS ||
                               AddPlayerToStartData(PLAYER_CPU,MAX_RACE_CARS,0,0,0,CTRL_TYPE_CPU_AI,0,"Overflow")))
                                throw std::runtime_error("Single race exceeded the 16 car limit");
                            puts("PASS single race settings, player identity, bot selection and car limit");
                        }
                        if (step.capture == "intro-disabled-start" &&
                            (startup || g_pActiveStateEngine!=&g_SplashScreenStateEngine))
                            throw std::runtime_error("Disabled intro did not open Press Start directly");
                        if ((step.capture=="intro-option-off" && FrStartupIntro) ||
                            (step.capture=="intro-option-on" && !FrStartupIntro))
                            throw std::runtime_error("Startup intro toggle failed");
                        if (step.capture == "yaw-setting-on" || step.capture == "yaw-setting-off") {
                            const auto* item = g_pMenuHeader->menuItems[g_pMenuHeader->activeMenu->CurrentItemIndex];
                            if (!FrIsYawSteeringSetting(item) ||
                                !!FrYawSteeringEnabled != (step.capture == "yaw-setting-on"))
                                throw std::runtime_error("Yaw steering option selection/toggle failed");
                        }
                        if (step.capture == "yaw-setting-hidden" &&
                            FrIsYawSteeringSetting(g_pMenuHeader->menuItems[
                                g_pMenuHeader->activeMenu->CurrentItemIndex]))
                            throw std::runtime_error("Yaw description selection did not leave its row");
                        if (step.capture == "frontend-hood-autumn" ||
                            step.capture == "frontend-custom-return") {
                            if (FrFrontendName != "frontendh2" || GameSettings.Level != LEVEL_FRONTEND)
                                throw std::runtime_error("Selected frontend not restored");
                        }
                        if ((step.capture == "frontend-hood-spring" || step.capture == "frontend-cancel") &&
                            FrFrontendName != "frontendh4")
                            throw std::runtime_error("Spring frontend selection failed");
                        static double onlineBackdropPhysics = 0;
                        static FrVector3 onlineBackdropPosition{};
                        if (step.capture == "backdrop-online-begin") {
                            if (!FrBackdropRacing || !fr_online::active() || fr_online::racing())
                                throw std::runtime_error("Online backdrop test did not reach the lobby");
                            onlineBackdropPhysics = TotalRacePhysicsTime;
                            onlineBackdropPosition = PLR_PlayerHead->car.Body->Centre.Pos;
                        }
                        if (step.capture == "backdrop-online-moving") {
                            const auto& pos = PLR_PlayerHead->car.Body->Centre.Pos;
                            if (!FrBackdropRacing || !fr_online::active() || fr_online::racing() ||
                                TotalRacePhysicsTime <= onlineBackdropPhysics ||
                                (pos.v[X] == onlineBackdropPosition.v[X] && pos.v[Z] == onlineBackdropPosition.v[Z]))
                                throw std::runtime_error("Online lobby froze its race backdrop");
                            puts("PASS online lobby: backdrop physics and car positions keep advancing");
                        }
                        if (step.capture.rfind("backdrop-race-custom-", 0) == 0) {
                            long installed = 0, players = 0;
                            for (long car = 0; car < NCarTypes; ++car) {
                                if (!FrCarInstalled(car)) continue;
                                if (car < CARID_NTYPES) throw std::runtime_error("Stock car leaked into custom-only fixture");
                                ++installed;
                            }
                            for (auto* player = PLR_PlayerHead; player; player = player->next) {
                                if (player->type != PLAYER_CPU || !FrCarInstalled(player->car.CarType) ||
                                    !player->carmodels.Model[0][0].PolyNum)
                                    throw std::runtime_error("Background selected an absent or invisible car");
                                ++players;
                            }
                            if (installed != 1 || players != DEFAULT_RACE_CARS)
                                throw std::runtime_error("Single custom car did not fill the background grid");
                            puts("PASS custom-only backdrop: full grid of installed cars with loaded body models");
                        }
                        if (step.capture.rfind("backdrop-race", 0) == 0) {
                            long cars = 0, moving = 0;
                            for (auto* p = PLR_PlayerHead; p; p = p->next)
                                if (p->type == PLAYER_CPU) {
                                    ++cars;
                                    moving += p->car.Body->Centre.Vel.v[X] * p->car.Body->Centre.Vel.v[X] +
                                                  p->car.Body->Centre.Vel.v[Z] * p->car.Body->Centre.Vel.v[Z] >
                                              100;
                                }
                            printf("BACKDROP %s: cars %ld moving %ld countdown %lu menu level %ld\n",
                                   step.capture.c_str(), cars, moving, CountdownTime, GameSettings.Level);
                            if (!FrBackdropRacing || cars != 8 || moving < 4 || CountdownTime ||
                                GameSettings.Level != LEVEL_FRONTEND)
                                throw std::runtime_error("Background race is not running behind the menus");
                            // Menu camera moves (e.g. the track selector) must not steer the race camera.
                            auto* target = CAM_MainCamera ? CAM_MainCamera->Object : nullptr;
                            const auto& m = g_CameraPositions[TITLESCREEN_CAMPOS_TRACK_SELECT];
                            if (!target || (CAM_MainCamera->DestOffset.v[X] == m.vEye.v[X] &&
                                            CAM_MainCamera->DestOffset.v[Y] == m.vEye.v[Y] &&
                                            CAM_MainCamera->DestOffset.v[Z] == m.vEye.v[Z]))
                                throw std::runtime_error("Menu moved the background race camera");
                            // Camera changes cut straight to the new car instead of gliding there.
                            if (step.capture == "backdrop-race-custom" &&
                                _stricmp(GetLevelInfo(GetLevelNum(StartData.LevelDir))->szName,
                                         FrBackdropTrack.c_str()))
                                throw std::runtime_error("Chosen custom background track was not loaded");
                            void FrCheckBackdropSoundScale(float);
                            FrCheckBackdropSoundScale(.2f);
                            const float gap = FrBackdropCameraCutGap();
                            printf("BACKDROP camera cut gap %.0f\n", gap);
                            if (gap > 1000)
                                throw std::runtime_error("Background race camera glides after a cut");
                        }
                        if ((step.capture == "frontend-menu-one-row" || step.capture == "frontend-menu-two-rows") &&
                            (g_pMenuHeader->menuItemCount != (step.capture == "frontend-menu-one-row" ? 1 : 2) ||
                             g_pMenuHeader->m_YSize != g_pMenuHeader->m_DestYSize))
                            throw std::runtime_error("Frontend menu box does not match its rows");
                        if (step.capture == "backdrop-frontend" &&
                            (FrBackdropRacing || GameSettings.Level != LEVEL_FRONTEND || !CAM_MainCamera))
                            throw std::runtime_error("Frontend scene not restored from background race");
                        if (step.capture == "frontend-restored" && FrFrontendName != "frontend")
                            throw std::runtime_error("Base frontend selection failed");
                        if (step.capture == "stunt-select-base" &&
                            gTitleScreenVars.iLevelNum != LEVEL_STUNT_ARENA)
                            throw std::runtime_error("Base arena not selectable");
                        if ((step.capture == "stunt-select-school" ||
                             step.capture == "stunt-summary-school") &&
                            strcmp(GetLevelInfo(gTitleScreenVars.iLevelNum)->szName, "schoolstunt"))
                            throw std::runtime_error("School arena not selectable");
                        if (step.capture == "stunt-school-start" &&
                            strcmp(GetLevelInfo(GameSettings.Level)->szName, "schoolstunt"))
                            throw std::runtime_error("Arena selection was overridden");
                        if (step.capture == "stunt-school-start")
                            FrRaceCheck("race-school-start");
                        if (step.button == "CHECK_LIGHTING" || step.button == "CHECK_SHADOW") {
                            void FrTestFrontendRendering(fr::VulkanRenderer&, FrontendScene&, long);
                            FrTestFrontendRendering(renderer, scene, step.button == "CHECK_SHADOW");
                        }
                        if (step.button == "CHECK_MIRRORS") {
                            void FrCheckMirrors();
                            FrCheckMirrors();
                        }
                        ++completedSteps;
                        std::string title;
                        auto* menu = g_pMenuHeader->activeMenu;
                        if (menu && menu->TextIndex != TEXT_NONE && HIWORD(menu->TextIndex)) {
                            // Hardcoded title string (see FrMenuHeader::InitMenuHeader).
                            char utf8[256]{};
                            WideCharToMultiByte(CP_UTF8, 0, (const WCHAR*)menu->TextIndex, -1, utf8, 256,
                                                nullptr, nullptr);
                            title = utf8;
                        } else if (menu && menu->TextIndex >= 0 && menu->TextIndex < TEXT_NTEXTS) {
                            char utf8[256]{};
                            WideCharToMultiByte(CP_UTF8, 0, gTitleScreen_Text[menu->TextIndex], -1, utf8, 256,
                                                nullptr, nullptr);
                            title = utf8;
                        }
                        if (const auto* dialog = dynamic_cast<CShowSimpleMessage*>(g_pActiveStateEngine)) {
                            char utf8[256]{};
                            if (dialog->MenuTitle()) WideCharToMultiByte(CP_UTF8, 0, dialog->MenuTitle(), -1,
                                utf8, sizeof(utf8), nullptr, nullptr);
                            title = utf8;
                        }
                        if (g_pMenuHeader->activeMenu == &Menu_TopLevel || title == "Extras") {
                            bool hasProgress = false;
                            for (long i = 0; i < g_pMenuHeader->menuItemCount; ++i)
                                if (g_pMenuHeader->menuItems[i]->TextIndex == TEXT_PROGRESSTABLE)
                                    hasProgress = true;
                            if (hasProgress != (title == "Extras" && bool(FrStockContentComplete)))
                                throw std::runtime_error("Progress table visibility does not match stock content");
                        }
                        printf("MENU %d: %s item %ld, action %s\n", frame, title.c_str(),
                               menu ? menu->CurrentItemIndex : -1, step.button.c_str());
                        if (step.capture == "online-invalid-ip" &&
                            (fr_online::active() ||
                             fr_online::status() != "Enter a valid IP address without a port"))
                            throw std::runtime_error("Join accepted an explicit port");
                        if (step.capture == "online-connecting-ip" && !fr_online::active())
                            throw std::runtime_error("Bare IP did not start connecting");
                        if (step.capture == "online-battle-config" &&
                            (!fr_online::battleRoom() ||
                             GetLevelInfo(gTitleScreenVars.iLevelNum)->TrackType != TRACK_TYPE_BATTLE))
                            throw std::runtime_error("Battle track filter failed");
                        if (step.capture == "online-battle-running" &&
                            (!fr_online::racing() || GameSettings.GameType != GAMETYPE_NETWORK_BATTLETAG))
                            throw std::runtime_error("Battle mode did not start");
                        if (step.capture == "online-configured-lobby" &&
                            (!fr_online::active() || fr_online::roomName() != "Free-Volt game" ||
                             fr_online::roomLimit() != 8 || fr_online::battleRoom()))
                            throw std::runtime_error("Room configuration did not survive track selection");
                        if (step.capture == "online-solo-running" &&
                            (!fr_online::racing() || fr_online::loading() || NumPlayers != 1))
                            throw std::runtime_error("Solo online race did not start");
                        if (step.capture == "online-solo-waiting" &&
                            (!fr_online::active() || fr_online::racing()))
                            throw std::runtime_error("Pause menu did not return to connected waiting room");
                        if (step.capture == "online-pause" &&
                            (g_pMenuHeader->menuItemCount != 4 ||
                             g_pMenuHeader->menuItems[3]->TextIndex != TEXT_OPTIONS))
                            throw std::runtime_error("Online pause menu is missing actions or Options");
                        if (step.capture == "online-lobby-connected" &&
                            (!fr_online::active() || !fr_online::host() || fr_online::members().size() != 1))
                            throw std::runtime_error("Lobby navigation disconnected the room");
                        if (step.capture == "online-disconnected" && fr_online::active())
                            throw std::runtime_error("Confirmed leave kept the room connected");
                        if (!step.expected.empty() && title != step.expected)
                            throw std::runtime_error("Expected menu '" + step.expected + "', got '" + title +
                                                     "'");
                        if (step.capture == "slide-first-in" &&
                            (startup != 1 || startupSlide != 0 || GetFadeEffect() != FADE_UP))
                            throw std::runtime_error("First slide did not fade in");
                        if (step.capture == "slide-first-out" &&
                            (startup != 1 || startupSlide != 0 || GetFadeEffect() != FADE_DOWN))
                            throw std::runtime_error("First slide did not fade out");
                        if (step.capture == "slide-second-in" &&
                            (startup != 1 || startupSlide != 1 || GetFadeEffect() != FADE_UP))
                            throw std::runtime_error("Enter did not advance exactly one slide");
                        if (step.capture == "slide-held" &&
                            (startup != 1 || startupSlide != 1 || slideLeaving))
                            throw std::runtime_error("Held Enter skipped the next slide");
                        if (step.capture == "slide-second-out" &&
                            (startup != 1 || startupSlide != 1 || GetFadeEffect() != FADE_DOWN))
                            throw std::runtime_error("Second slide did not fade out");
                        if (step.capture == "slide-intro-in" && (startup != 2 || GetFadeEffect() != FADE_UP))
                            throw std::runtime_error("Second Enter did not fade into the 3D intro");
                        if (step.capture == "startup-fade-out" &&
                            (startup != 3 || GetFadeEffect() != FADE_DOWN))
                            throw std::runtime_error("Intro did not fade out");
                        if (step.capture == "startup-fade-black") {
                            const auto pixels = renderer.readback();
                            for (size_t i = 0; i < pixels.size(); i += 4)
                                if (pixels[i] || pixels[i + 1] || pixels[i + 2])
                                    throw std::runtime_error("Intro switched before reaching black");
                        }
                        if (step.capture == "startup-fade-in" && (startup || GetFadeEffect() != FADE_UP))
                            throw std::runtime_error("Press Start did not fade in");
                        if (step.capture == "startup-trail-early") {
                            const auto pixels = renderer.readback();
                            int glow = 0, white = 0;
                            for (int y = 150; y < 240; ++y)
                                for (int x = 200; x < 450; ++x) {
                                    const auto i = (y * 640 + x) * 4;
                                    int r = pixels[i], g = pixels[i + 1], b = pixels[i + 2];
                                    if (r > 180 && r > g * 1.5 && r > b * 1.5)
                                        ++glow;
                                    if (r > 220 && g > 220 && b > 220)
                                        ++white;
                                }
                            if (glow < 100 || white > 400)
                                throw std::runtime_error(
                                    "Intro spark atlas did not produce the compact red/white glow");
                        }
                        if (step.capture == "startup-driveby") {
                            const auto pixels = renderer.readback();
                            int litFloor = 0;
                            // Below the logo/trail: actual textured floor, not UI or cars.
                            for (int y = 370; y < 420; ++y)
                                for (int x = 220; x < 420; ++x) {
                                    const auto i = (y * 640 + x) * 4;
                                    if (pixels[i] + pixels[i + 1] + pixels[i + 2] > 45)
                                        ++litFloor;
                                }
                            if (litFloor < 6000)
                                throw std::runtime_error(
                                    "Intro floor did not receive the original runtime lights");
                        }
                        if (step.capture == "startup-three-cars") {
                            extern void FrCheckIntro();
                            FrCheckIntro();
                        }
                        if (step.capture == "startup-press-start" &&
                            (startup || g_pActiveStateEngine != &g_SplashScreenStateEngine))
                            throw std::runtime_error("Startup did not reach Press Start");
                        if (step.capture.rfind("frontend-effects-", 0) == 0) {
                            void FrCheckFrontendEffects(const char*);
                            FrCheckFrontendEffects(step.capture.c_str());
                        }
                        if (step.capture == "custom-track-selected" &&
                            strcmp(GetLevelInfo(gTitleScreenVars.iLevelNum)->szName, "pmt_cranegap"))
                            throw std::runtime_error("Custom track not selected through original menu");
                        if (step.capture == "menu-name-edited" &&
                            strcmp(gTitleScreenVars.PlayerData[0].nameEnter, "PlayeAa0"))
                            throw std::runtime_error("Namewheel edit produced the wrong name");
                        if (step.capture == "cheat-tracker" &&
                            !IsLevelTypeAvailable(LEVEL_CRUISE2, TRUE, TRUE))
                            throw std::runtime_error("Name entry did not activate TRACKER");
                        if (step.capture == "cheat-carnival") {
                            for (int i = 0; i < NCarTypes; ++i)
                                if (!CarInfo[i].Selectable)
                                    throw std::runtime_error("Name entry did not activate CARNIVAL");
                        }
                        if (step.capture == "cheat-track-variants" &&
                            (!gTitleScreenVars.mirror || !gTitleScreenVars.reverse ||
                             !IsLevelTypeAvailable(gTitleScreenVars.iLevelNum, TRUE, TRUE)))
                            throw std::runtime_error("Unlocked track variants cannot be selected");
                        if (title == "Select Track" && step.button == "A")
                            testedCars.insert(gTitleScreenVars.PlayerData[0].iCarNum);
                        if (step.capture == "menu-game-changed" &&
                            SpeedUnits != SPEED_SCALEDMPH)
                            throw std::runtime_error("Game settings did not change");
                        if (step.capture == "menu-audio-changed" &&
                            (gTitleScreenVars.musicVolume >= initialMusic ||
                             gTitleScreenVars.sfxVolume >= initialSfx || !RegistrySettings.MusicOn))
                            throw std::runtime_error("Audio settings did not change");
                        if (step.capture.rfind("race-", 0) == 0 && racing && !loadingFrames)
                            FrRaceCheck(step.capture.c_str());
                        if (step.capture == "cup-podium" &&
                            (!g_bShowWinLoseSequence || !CupTable.CupCompleted ||
                             !IsCupCompleted(CupTable.CupType)))
                            throw std::runtime_error(
                                "Cup did not reach the original podium and save completion");
                        if (step.capture == "cup-loser-podium" &&
                            (!g_bShowWinLoseSequence || CupTable.CupCompleted ||
                             CupTable.LocalPlayerPos <= 3))
                            throw std::runtime_error(
                                "Cup game over did not reach the original loss sequence");
                        if (step.capture == "cup-podium-cars" &&
                            (!g_bShowWinLoseSequence || PodiumVars.CarDropCount < 1))
                            throw std::runtime_error("Podium cars were not animated");
                        if (step.capture == "cup-podium-cars") {
                            void FrCheckPodium();
                            FrCheckPodium();
                        }
                        if (step.capture == "cup-completed" && (g_bShowWinLoseSequence || racing))
                            throw std::runtime_error("Podium did not return to frontend");
                        if (step.capture == "fade-frontend-half" && (racing || GetFadeEffect() != FADE_DOWN))
                            throw std::runtime_error("Frontend did not fade before loading");
                        if (step.capture == "fade-frontend-black" && (racing || GetFadeEffect() != FADE_DOWN))
                            throw std::runtime_error("Frontend switched before reaching black");
                        if (step.capture == "fade-from-menu-race" && (!racing || GetFadeEffect() != FADE_UP))
                            throw std::runtime_error("Race did not fade in after menu transition");
                        if (step.capture == "fade-reset-black" && GetFadeEffect() != FADE_DOWN_STAY)
                            throw std::runtime_error("Reposition did not fade out");
                        if (step.capture == "fade-reset-return" && GetFadeEffect() != FADE_UP)
                            throw std::runtime_error("Reposition did not fade in");
                        if (step.capture.rfind("dinky-", 0) == 0)
                            FrCheckFrontendCars();
                        if (!step.capture.empty()) {
                            std::string path = "build/" + step.capture + ".bmp";
                            screenshotPath = path.c_str();
                            const bool splitResetCapture = step.capture == "split-reset-first" ||
                                step.capture == "split-reset-second";
                            // Coverage is a frontend-world check; playable tracks and the editor
                            // may legitimately contain black sky and distance fog.
                            screenshot(renderer, !startup && !racing && !loadingFrames && !FrTrackEditorActive() && !splitResetCapture);
                            if (splitResetCapture) {
                                const auto pixels = renderer.readback();
                                size_t lit[2]{};
                                for (size_t i = 0; i < pixels.size(); i += 4)
                                    if (pixels[i] || pixels[i + 1] || pixels[i + 2])
                                        ++lit[i < pixels.size() / 2 ? 0 : 1];
                                const int owner = step.capture == "split-reset-first" ? 0 : 1;
                                if (lit[owner] > 640 * 5 || lit[1 - owner] < 640 * 220)
                                    throw std::runtime_error("Reset fade did not isolate its player's viewport");
                            }
                        }
                        if (step.capture == "fade-loading" || step.capture == "fade-loading-second") {
                            const auto pixels = renderer.readback();
                            // Transparent lower-left corner of the logo must reveal the blue photo,
                            // including the second loading frame after text has changed alpha state.
                            for (int y = 124; y < 130; ++y)
                                for (int x = 140; x < 148; ++x)
                                    if (pixels[(y * 640 + x) * 4 + 2] < 20)
                                        throw std::runtime_error(
                                            "Loading logo black key obscured background");
                        }
                    }
            }
            ++frame;
            if (benchmarkReplay && racing && !loadingFrames && FrBenchmarkReplayFrame()) done = true;
        }

        if (benchmarkReplay && !FrBenchmarkReplayCompleted())
            throw std::runtime_error("Benchmark replay did not reach its termination event");
        if (scripted && !steps.empty() && steps.back().button == "QUIT" && !done)
            throw std::runtime_error("Quit confirmation did not stop the desktop loop");
        if (scripted && completedSteps != int(steps.size()) && !FrBenchmarkReplayCompleted()) {
            extern BOOL g_bTitleScreenRunGame;
            if (steps.empty() || !done || completedSteps + 1 != int(steps.size()) ||
                (steps.back().button != "QUIT" && steps.back().button != "RACE"))
                throw std::runtime_error("Menu flow terminated before its final assertion");
            if (steps.back().button == "RACE" && !g_bTitleScreenRunGame)
                throw std::runtime_error("Original frontend did not request a race");
            printf("PASS original %s transition\n", steps.back().button.c_str());
        }
        if (scripted && std::filesystem::path(argv[2]).filename() == "all-cars.txt") {
            if (expectedCars.empty() || testedCars != expectedCars)
                throw std::runtime_error("Not all currently unlocked cars were loaded");
        }
        printf("PASS frontend: %zu polygons, %zu instances, original camera/menu, %zu SFX, %zu audio frames, "
               "GPU %s\n",
               scene.polygonCount(), scene.instanceCount(), audio.effectCount(), audio.mixedFrames(),
               renderer.deviceName());
        FrFreeInstructions();
        FrFreeMenuHints();
        fr_online::finishTest();
        fr_online::leave();
        if (racing)
            FrUnloadRace(scene);
        else
            FrFreeFrontendObjects();
        FrTrackEditorCleanupDrive();
        if (interactive)
            FrSaveFrontendSettings();
        g_DesktopAudio = nullptr;
        delete g_pFont;
        g_pFont = nullptr;
        g_pBoxTexture->Release();
        g_pTitleBoxTexture->Release();
        g_pTitleSocketTexture->Release();
        return 0;
    } catch (const std::exception& e) {
        fprintf(stderr, "ERROR: %s\n", e.what());
        try {
            FrTrackEditorCleanupDrive();
        } catch (const std::exception& cleanupError) {
            fprintf(stderr, "Temporary test drive cleanup failed: %s\n", cleanupError.what());
        }
        if (argc == 1 && !crashMonitored)
            MessageBoxA(nullptr, e.what(), "Free-Volt", MB_OK | MB_ICONERROR);
        return 1;
    }
}
