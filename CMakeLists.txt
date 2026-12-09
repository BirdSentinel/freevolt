cmake_minimum_required(VERSION 3.20)
project(FreeVolt VERSION 0.9.4 LANGUAGES C CXX RC)
if(NOT WIN32 OR NOT MSVC)
  message(FATAL_ERROR "The current desktop port requires Windows and MSVC.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options(/EHsc /W2 /wd5033 /Gy /Gw /Zc:inline)
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
  # Never silently truncate a runtime pointer when porting legacy engine code.
  add_compile_options(/we4311 /we4302)
endif()
add_compile_definitions(NOMINMAX _CRT_SECURE_NO_WARNINGS)

find_package(SDL3 REQUIRED CONFIG PATHS "${CMAKE_SOURCE_DIR}/third_party/SDL3-3.4.18/cmake" NO_DEFAULT_PATH)

set(FREEVOLT_ENGINE_DEFINITIONS SHIPPING FREEVOLT_ENGINE_LAYOUT FREEVOLT_OFFLINE FREEVOLT_COMPAT_STUBS FREEVOLT_DISABLE_LEGACY_NETWORK)

# --- Engine libraries -------------------------------------------------------
add_library(freevolt_assets STATIC src/system/fr_system_asset_scope.cpp)
target_include_directories(freevolt_assets PUBLIC src)

add_library(freevolt_vulkan STATIC src/render/fr_render_vulkan_renderer.cpp src/render/fr_render_opengl_renderer.cpp)
target_include_directories(freevolt_vulkan PUBLIC src PRIVATE third_party/vulkan/include)
target_link_libraries(freevolt_vulkan PUBLIC user32 gdi32 opengl32 SDL3::SDL3)

add_library(freevolt_render_frame STATIC src/render/fr_render_frame.cpp src/render/fr_render_canvas.cpp src/platform/fr_platform_bitmap_loader.cpp)
target_include_directories(freevolt_render_frame PUBLIC src src/platform)
target_link_libraries(freevolt_render_frame PUBLIC freevolt_assets freevolt_vulkan gdi32 windowscodecs ole32)

# Engine core module list lives in tools/engine-modules.json.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "tools/engine-modules.json")
file(READ "${CMAKE_SOURCE_DIR}/tools/engine-modules.json" module_json)
string(JSON module_count LENGTH "${module_json}")
math(EXPR module_last "${module_count}-1")
set(engine_sources)
foreach(i RANGE ${module_last})
  string(JSON module GET "${module_json}" ${i})
  list(APPEND engine_sources "${module}")
endforeach()
add_library(freevolt_engine_core STATIC ${engine_sources})
target_include_directories(freevolt_engine_core PUBLIC src src/platform src/sound)
target_compile_definitions(freevolt_engine_core PUBLIC ${FREEVOLT_ENGINE_DEFINITIONS})

add_library(freevolt_frontend_scene STATIC
  src/render/fr_render_frontend_scene.cpp
  src/render/fr_render_scene_lighting.cpp
  src/render/fr_render_environment.cpp)
target_link_libraries(freevolt_frontend_scene PUBLIC freevolt_render_frame)
target_include_directories(freevolt_frontend_scene PUBLIC src/sound)
target_compile_definitions(freevolt_frontend_scene PUBLIC ${FREEVOLT_ENGINE_DEFINITIONS})

add_library(freevolt_audio STATIC src/sound/fr_sound_audio.cpp)
target_include_directories(freevolt_audio PRIVATE src/sound)
target_link_libraries(freevolt_audio PUBLIC freevolt_assets winmm mfplat mfreadwrite mfuuid ole32)

add_library(freevolt_track_editor STATIC src/editor/fr_editor_track.cpp src/editor/fr_editor_decoration.cpp)
target_include_directories(freevolt_track_editor PUBLIC src)

include(cmake/Network.cmake)

# --- Game executable --------------------------------------------------------
add_executable(freevolt
  src/race/fr_race_split_screen.cpp
  src/system/fr_system_main.cpp
  src/system/fr_system_runtime_globals.cpp
  src/sound/fr_sound_effect_bridge.cpp
  src/input/fr_input_desktop.cpp
  src/input/fr_input_control_translation.cpp
  src/ui/fr_ui_logo.cpp
  src/platform/fr_platform_runtime.cpp
  src/editor/fr_editor_track_ui.cpp
  src/system/fr_system_debug_window.cpp
  src/system/fr_system_debug_commands.cpp
  src/network/fr_network_session.cpp
  src/network/fr_network_ip_lookup.cpp
  src/network/fr_network_lobby_ui.cpp
  src/network/fr_network_effects.cpp
  src/ui/fr_ui_control_hints.cpp
  src/camera/fr_camera_camera.cpp
  src/math/fr_math_geometry.cpp
  src/math/fr_math_linear_solver.cpp
  src/render/fr_render_visibility.cpp
  src/ui/fr_ui_text.cpp
  src/ui/fr_ui_font.cpp
  src/ui/fr_ui_menu.cpp
  src/ui/fr_ui_menu_text.cpp
  src/ui/fr_ui_menu_draw.cpp
  src/ui/fr_ui_confirm.cpp
  src/ui/fr_ui_race_difficulty.cpp
  src/ui/fr_ui_title_screen_camera.cpp
  src/ui/fr_ui_top_level_menu.cpp
  src/ui/fr_ui_single_player_game.cpp
  src/ui/fr_ui_enter_name.cpp
  src/ui/fr_ui_select_car.cpp
  src/ui/fr_ui_select_track.cpp
  src/ui/fr_ui_race_overview.cpp
  src/ui/fr_ui_show_message.cpp
  src/ui/fr_ui_options.cpp
  src/ui/fr_ui_select_language.cpp
  src/ui/fr_ui_help.cpp
  src/ui/fr_ui_controller_help.cpp
  src/render/fr_render_model_loader.cpp
  src/level/fr_level_paths.cpp
  src/sound/fr_sound_music_bridge.cpp
  src/vehicle/fr_vehicle_parameter_reader.cpp
  src/race/fr_race_name_cheats.cpp
  src/ui/fr_ui_scene_objects.cpp
  src/ui/fr_ui_menu_globals.cpp
  src/object/fr_object_props.cpp
  src/ui/fr_ui_track_screen.cpp
  src/render/fr_render_object_dispatch.cpp
  src/race/fr_race_records.cpp
  src/system/fr_system_unsupported_operations.cpp
  src/system/fr_system_initialization.cpp
  src/vehicle/fr_vehicle_car.cpp
  src/race/fr_race_player_lifecycle.cpp
  src/physics/fr_physics_rigid_body.cpp
  src/physics/fr_physics_collision.cpp
  src/render/fr_render_particles.cpp
  src/object/fr_object_antenna.cpp
  src/physics/fr_physics_wheel.cpp
  src/nav/fr_nav_dispatch.cpp
  src/nav/fr_nav_car_driver.cpp
  src/nav/fr_nav_player_setup.cpp
  src/physics/fr_physics_motion.cpp
  src/input/fr_input_dispatch.cpp
  src/physics/fr_physics_force_fields.cpp
  src/nav/fr_nav_nodes.cpp
  src/nav/fr_nav_zones.cpp
  src/nav/fr_nav_progress_nodes.cpp
  src/object/fr_object_pickups.cpp
  src/object/fr_object_lifecycle.cpp
  src/nav/fr_nav_paths.cpp
  src/race/fr_race_ghost.cpp
  src/race/fr_race_replay.cpp
  src/race/fr_replay_archive.cpp
  src/race/fr_custom_championship.cpp
  src/render/fr_render_sparks.cpp
  src/object/fr_object_triggers.cpp
  src/race/fr_race_benchmark.cpp
  src/object/fr_object_weapon_target.cpp
  src/system/fr_system_engine_globals.cpp
  src/physics/fr_physics_simulation.cpp
  src/render/fr_render_vehicle_adapter.cpp
  src/system/fr_system_runtime_diagnostics.cpp
  src/object/fr_object_wobble_toy.cpp
  src/ui/fr_ui_intro_sequence.cpp
  src/ui/fr_ui_splash.cpp
  src/system/fr_system_settings_store.cpp
  src/level/fr_level_multiplayer_catalogue.cpp
  src/race/fr_race_progression.cpp
  src/ui/fr_ui_preview_cars.cpp
  src/render/fr_render_fade.cpp
  src/ui/fr_ui_loading_screen.cpp
  src/system/fr_system_timing.cpp
  src/render/fr_render_hud.cpp
  src/race/fr_race_start_grid.cpp
  src/level/fr_level_metadata.cpp
  src/race/fr_race_start_data.cpp
  src/physics/fr_physics_field_loader.cpp
  src/race/fr_race_championship.cpp
  src/input/fr_input_race.cpp
  src/race/fr_race_runtime.cpp
  src/race/fr_race_backdrop.cpp
  src/nav/fr_nav_route_guide.cpp
  src/camera/fr_camera_weapon_view.cpp
  src/camera/fr_camera_photo.cpp
  src/object/fr_object_piano.cpp
  src/render/fr_render_race_effects.cpp
  src/render/fr_render_mirrors.cpp
  src/system/fr_system_race_debug.cpp
  src/object/fr_object_factory.cpp
  src/render/fr_render_objects.cpp
  src/object/fr_object_weapons.cpp
  src/ui/fr_ui_in_game_menu.cpp
  src/ui/fr_ui_confirm_give_up.cpp
  src/render/fr_render_shadows.cpp
  src/object/fr_object_instances.cpp
  src/render/fr_render_world.cpp
  src/render/fr_render_race_lighting.cpp
  src/object/fr_object_instance_loader.cpp
  src/race/fr_race_offline_modes.cpp
  src/race/fr_race_modes.cpp
  src/ui/fr_ui_best_times.cpp
  src/ui/fr_ui_progress_table.cpp
  src/race/fr_race_progress.cpp
  src/nav/fr_nav_battle_bots.cpp
  src/ui/fr_ui_podium.cpp
  src/ui/fr_ui_podium_scene.cpp
  src/platform/fr_platform_sdl_platform.cpp
  src/ui/fr_ui_desktop_settings.cpp
  src/level/fr_level_custom_tracks.cpp
  src/render/fr_render_sky.cpp
  src/system/fr_system_asset_scope_diagnostics.cpp
  src/render/fr_render_particle_properties.cpp
  src/vehicle/fr_vehicle_skins.cpp
  src/ui/fr_ui_car_preview.cpp
  src/physics/fr_physics_water_contact.cpp
  src/vehicle/fr_vehicle_options.cpp
  src/race/fr_race_boat.cpp
  src/nav/fr_nav_boat_driver.cpp
  src/render/fr_render_boat_wake.cpp
  # Built-in self checks reachable through --test-* command line switches.
  src/selftest/fr_selftest_race_gameplay.cpp
  src/selftest/fr_selftest_fades.cpp
  src/selftest/fr_selftest_model_lighting.cpp
  src/selftest/fr_selftest_loading_screen.cpp
  src/selftest/fr_selftest_track_limits.cpp
  # Explorer icon and SDL window icon, embedded without runtime asset paths.
  gfx/freevolt.rc)
target_include_directories(freevolt PRIVATE gfx)
set_target_properties(freevolt PROPERTIES WIN32_EXECUTABLE TRUE)
target_compile_definitions(freevolt PRIVATE FV_BUILD_VERSION="${PROJECT_VERSION}")
target_compile_options(freevolt PRIVATE /Zi)
target_link_options(freevolt PRIVATE /ENTRY:mainCRTStartup /OPT:REF /DEBUG)
target_link_libraries(freevolt PRIVATE
  freevolt_track_editor freevolt_network freevolt_frontend_scene freevolt_audio SDL3::SDL3
  gdiplus comctl32 bcrypt winhttp iphlpapi dbghelp)
set_property(TARGET freevolt PROPERTY INTERPROCEDURAL_OPTIMIZATION FALSE)
add_custom_command(TARGET freevolt POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL3::SDL3> $<TARGET_FILE_DIR:freevolt>)

# --- Runtime editor resources -----------------------------------------------
# Installed into game/ at configure time; the game never reads the source tree.
file(MAKE_DIRECTORY "${CMAKE_SOURCE_DIR}/game/edit" "${CMAKE_SOURCE_DIR}/game/wavs/edit")
file(COPY "${CMAKE_SOURCE_DIR}/gfx" "${CMAKE_SOURCE_DIR}/models" DESTINATION "${CMAKE_SOURCE_DIR}/game")
file(GLOB editor_resources LIST_DIRECTORIES false "${CMAKE_SOURCE_DIR}/edit/*")
file(COPY ${editor_resources} DESTINATION "${CMAKE_SOURCE_DIR}/game/edit")
file(GLOB editor_sounds "${CMAKE_SOURCE_DIR}/edit/sounds/*.wav")
file(COPY ${editor_sounds} DESTINATION "${CMAKE_SOURCE_DIR}/game/wavs/edit")

# --- Release link-time optimization -----------------------------------------
option(FREEVOLT_LTO "Enable interprocedural optimization for Release builds" ON)
if(FREEVOLT_LTO)
  include(CheckIPOSupported)
  check_ipo_supported(RESULT freevolt_ipo_supported OUTPUT freevolt_ipo_error LANGUAGES CXX)
  if(NOT freevolt_ipo_supported)
    message(FATAL_ERROR "Release LTO is unavailable: ${freevolt_ipo_error}")
  endif()
  get_property(freevolt_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
  foreach(freevolt_target IN LISTS freevolt_targets)
    get_target_property(freevolt_target_type ${freevolt_target} TYPE)
    if(freevolt_target_type STREQUAL "STATIC_LIBRARY" OR freevolt_target_type STREQUAL "EXECUTABLE")
      set_property(TARGET ${freevolt_target} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
      if(freevolt_target_type STREQUAL "EXECUTABLE")
        # Fully regenerate optimized code after asset-path/string changes.
        target_link_options(${freevolt_target} PRIVATE "$<$<CONFIG:Release>:/LTCG>")
      endif()
    endif()
  endforeach()
endif()
