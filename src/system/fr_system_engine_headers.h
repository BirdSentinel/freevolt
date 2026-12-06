#pragma once
#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h"
#include "math/fr_math_geometry.h"
#include "render/fr_render_models.h"
#include "render/fr_render_particles.h"
#include "object/fr_object_antenna.h"
#include "physics/fr_physics_collision.h"
#include "physics/fr_physics_rigid_body.h"
#include "vehicle/fr_vehicle_car.h"
#include "vehicle/fr_vehicle_controls.h"
#include "input/fr_input_dispatch.h"
#include "object/fr_object_registry.h"
#include "object/fr_object_factory.h"
#include "race/fr_race_players.h"
#include "physics/fr_physics_motion.h"
#include "nav/fr_nav_dispatch.h"
#include "nav/fr_nav_car_driver.h"
#include "nav/fr_nav_player_setup.h"
#include "render/fr_render_lighting.h"
#include "render/fr_render_pipeline.h"
#include "render/fr_render_objects.h"
#include "physics/fr_physics_force_fields.h"
#include "camera/fr_camera_camera.h"
#include "system/fr_system_timing.h"
#include "system/fr_system_settings.h"
#include "level/fr_level_catalogue.h"
#include "level/fr_level_loader.h"
#include "race/fr_race_start_grid.h"
#include "render/fr_render_visibility.h"
#include "object/fr_object_pickups.h"
#include "object/fr_object_weapons.h"
#include "race/fr_race_cheats.h"
#include "system/fr_system_utilities.h"
#include "sound/fr_sound_effect_engine.h"
#include "math/fr_math_linear_solver.h"
#include "nav/fr_nav_nodes.h"
#include "nav/fr_nav_zones.h"
#include "nav/fr_nav_progress_nodes.h"

void ApplyParallelAxisTheorem(FrMatrix3*, REAL, FrVector3*);
void CopyCollPoly(NEWCOLLPOLY*, NEWCOLLPOLY*);
void FreeLight(LIGHT*);
void CopyCollPoly(NEWCOLLPOLY*, NEWCOLLPOLY*);

#include "nav/fr_nav_paths.h"

#include "race/fr_race_ghost.h"

extern unsigned long NPhysicsLoops;
