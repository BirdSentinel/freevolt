#include "render/fr_render_canvas.h"
#include "physics/fr_physics_bounds_tree.h"
#include <unordered_map>
#include <stdexcept>
#include <cstring>
#include <cstdlib>
//-----------------------------------------------------------------------------
// File: fr_render_sparks.cpp
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "physics/fr_physics_collision.h"
#include "system/fr_system_timing.h"
#include "math/fr_math_geometry.h"
#include "system/fr_system_utilities.h"
#include "object/fr_object_registry.h"
#include "physics/fr_physics_force_fields.h"
#include "render/fr_render_sparks.h"
#include "render/fr_render_pipeline.h"
#include "camera/fr_camera_camera.h"
#include "render/fr_render_visibility.h"
#include "render/fr_render_objects.h"
#include "render/fr_render_distance.h"

//
// Global Function prototypes
//

void InitSparks();
SPARK* GetFreeSpark();
void FreeSpark(SPARK* spark);
void ProcessSparks();
void DrawSparks(void);
void DrawSparkTrail(TRAIL* trail);
void SparkCameraCollide(SPARK* spark, FrVector3* oldPos);
bool SparkWorldCollide(SPARK* spark, FrVector3* oldPos);
bool SparkObjectCollide(SPARK* spark);
bool SparkConvexCollide(SPARK* spark, NEWBODY* body);
bool SparkSphereCollide(SPARK* spark, NEWBODY* body);
REAL SparkProbability(REAL vel);

//
// Global variables
//

SPARK Sparks[MAX_SPARKS];
// Static level collision grids; rebuilt when particles/level state is reset.
static std::unordered_map<COLLGRID*, fr::BoundsTree> sparkCollisionTrees;
static std::vector<unsigned> sparkCandidates;
static fr::BoundsTree sparkObjectTree;
static std::vector<OBJECT*> sparkObjects;
static std::vector<unsigned> sparkObjectCandidates;
static bool sparkObjectsPrepared = FALSE;
void FrClearSparkCollisionCache() {
    sparkCollisionTrees.clear();
    sparkCandidates.clear();
    sparkObjects.clear();
    sparkObjectCandidates.clear();
    sparkObjectsPrepared = FALSE;
}
int NActiveSparks = 0;

TRAIL SparkTrail[MAX_TRAILS];
int NActiveTrails = 0;

REAL gSparkDensity = ONE;
REAL gSmokeDensity = ONE;

//
// Static variables
//

// static SPARK_DATA SparkData[SPARK_NTYPES] = {
SPARK_DATA SparkData[SPARK_NTYPES] = {
    {
        // SPARK_SPARK
        {1.0f, 1.0f,                  // XSize, YSize
         240.0f / 256.0f, 0 / 256.0f, // U, V
         16 / 256.0f, 16 / 256.0f,    // Usize, Vsize;
         TPAGE_FX1, 0,                // Tpage, pad;
         0xffffffff},                 // RGB;
        SPARK_WORLD_COLLIDE | SPARK_FIELD_AFFECT | SPARK_CAMERA_COLLIDE | SPARK_SEMI | SPARK_OBJECT_COLLIDE,
        Real(0.1),           // Mass
        Real(0.02),          // Resistance
        Real(0.1),           // Friction
        Real(0.5),           // Restitution
        TO_TIME(Real(0.5)),  // Lifetime (ms)
        TO_TIME(Real(0.05)), // Lifetime variation (ms)
        ZERO,
        ZERO, // Spin rate and variation
        ZERO, // Initial size variation
        ZERO,
        ZERO,        // Grow rate and variation
        TRAIL_SPARK, // trail type
    },
    {
        // SPARK_SPARK2
        {1.0f, 1.0f,                  // XSize, YSize
         240.0f / 256.0f, 0 / 256.0f, // U, V
         16 / 256.0f, 16 / 256.0f,    // Usize, Vsize;
         TPAGE_FX1, 0,                // Tpage, pad;
         0xffffffff},                 // RGB;
        SPARK_SEMI,
        Real(0.1),           // Mass
        Real(0.02),          // Resistance
        Real(0.1),           // Friction
        Real(0.5),           // Restitution
        TO_TIME(Real(0.3)),  // Lifetime (ms)
        TO_TIME(Real(0.02)), // Lifetime variation (ms)
        ZERO,
        ZERO, // Spin rate and variation
        ZERO, // Initial size variation
        ZERO,
        ZERO,       // Grow rate and variation
        TRAIL_NONE, // trail type
    },
    {
        // SPARK_SNOW
        {5.0f, 5.0f,                     // XSize, YSize
         224.0f / 256.0f, 0.0f,          // U, V
         16.0f / 256.0f, 16.0f / 256.0f, // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0xffffff},                      // RGB;
        SPARK_WORLD_COLLIDE | SPARK_OBJECT_COLLIDE | SPARK_FIELD_AFFECT | SPARK_CAMERA_COLLIDE | SPARK_SEMI,
        Real(0.03),          // Mass
        Real(0.1),           // Resistance
        Real(0.6),           // Friction
        Real(0.2),           // Restitution
        TO_TIME(Real(10.0)), // Lifetime (ms)
        TO_TIME(Real(5.0)),  // Lifetime variation (ms)
        ZERO,
        ZERO, // Spin rate and variation
        ZERO, // Initial size variation
        ZERO,
        ZERO, // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_POPCORN: solid kernels, not a glowing magenta spark
        {3.8f, 3.8f,                     // XSize, YSize
         224.0f / 256.0f, 0.0f,          // U, V
         16.0f / 256.0f, 16.0f / 256.0f, // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0xFCFFBD},                      // RGB;
        SPARK_WORLD_COLLIDE | SPARK_OBJECT_COLLIDE | SPARK_FIELD_AFFECT | SPARK_CAMERA_COLLIDE | SPARK_SPINS,
        Real(0.3),           // Mass
        Real(0.01),          // Resistance
        Real(0.7),           // Friction
        Real(0.8),           // Restitution
        TO_TIME(Real(10.0)), // Lifetime (ms)
        TO_TIME(Real(0)),    // Lifetime variation (ms)
        Real(1),
        Real(10), // Spin rate and variation
        Real(2),  // Initial size variation
        ZERO,
        ZERO, // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_GRAVEL
        {3.5f, 3.5f,                  // XSize, YSize
         192.0f / 256.0f, 0 / 256.0f, // U, V
         16 / 256.0f, 16 / 256.0f,    // Usize, Vsize;
         TPAGE_FX1, 0,                // Tpage, pad;
         0xff808080},                 // RGB;
        SPARK_WORLD_COLLIDE | SPARK_OBJECT_COLLIDE | SPARK_FIELD_AFFECT | SPARK_CAMERA_COLLIDE,
        Real(0.1),          // Mass
        Real(0.02),         // Resistance
        Real(0.7),          // Friction
        Real(0.5),          // Restitution
        TO_TIME(Real(1.5)), // Lifetime (ms)
        TO_TIME(Real(0.5)), // Lifetime variation (ms)
        ZERO,
        Real(25), // Spin rate and variation
        ZERO,     // Initial size variation
        ZERO,
        ZERO, // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_SAND
        {2.0f, 2.0f,                  // XSize, YSize
         240.0f / 256.0f, 0 / 256.0f, // U, V
         16 / 256.0f, 16 / 256.0f,    // Usize, Vsize;
         TPAGE_FX1, 0,                // Tpage, pad;
         0xffffffff},                 // RGB;
        SPARK_WORLD_COLLIDE | SPARK_OBJECT_COLLIDE | SPARK_FIELD_AFFECT | SPARK_CAMERA_COLLIDE | SPARK_SEMI,
        Real(0.1),          // Mass
        Real(0.02),         // Resistance
        Real(0.7),          // Friction
        Real(0.5),          // Restitution
        TO_TIME(Real(0.5)), // Lifetime (ms)
        TO_TIME(Real(0.1)), // Lifetime variation (ms)
        ZERO,
        ZERO, // Spin rate and variation
        ZERO, // Initial size variation
        ZERO,
        ZERO, // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_GRASS
        {4.0f, 4.0f,                                                                   // XSize, YSize
         208.0f / 256.0f, 0.0f / 256.0f,                                               // U, V
         16 / 256.0f, 16 / 256.0f,                                                     // Usize, Vsize;
         TPAGE_FX1, 0,                                                                 // Tpage, pad;
         0xffffffff},                                                                  // RGB;
        SPARK_WORLD_COLLIDE | SPARK_OBJECT_COLLIDE | SPARK_FIELD_AFFECT | SPARK_SPINS, // | SPARK_SEMI,
        Real(0.1),                                                                     // Mass
        Real(0.02),                                                                    // Resistance
        Real(1.0),                                                                     // Friction
        Real(0.5),                                                                     // Restitution
        TO_TIME(Real(1.0)),                                                            // Lifetime (ms)
        TO_TIME(Real(0.3)), // Lifetime variation (ms)
        Real(0.0),
        Real(15.0), // Spin rate and variation
        ZERO,       // Initial size variation
        ZERO,
        ZERO, // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_ELECTRIC
        {0.8f, 0.8f,                      // XSize, YSize
         224.0f / 256.0f, 16.0f / 256.0f, // U, V
         16.0f / 256.0f, 16.0f / 256.0f,  // Usize, Vsize;
         TPAGE_FX1, 0,                    // Tpage, pad;
         0xffc0c0ff},                     // RGB;
        SPARK_OBJECT_COLLIDE | SPARK_SEMI | SPARK_FIELD_AFFECT,
        Real(0.1),           // Mass
        Real(0.02),          // Resistance
        Real(0.1),           // Friction
        Real(0.5),           // Restitution
        TO_TIME(Real(0.15)), // Lifetime (ms)
        TO_TIME(Real(0)),    // Lifetime variation (ms)
        ZERO,
        ZERO, // Spin rate and variation
        ZERO, // Initial size variation
        ZERO,
        ZERO,       // Grow rate and variation
        TRAIL_NONE, // trail type
    },
    {
        // SPARK_WATER
        {10.0f, 10.0f,                   // XSize, YSize
         192.0f / 256.0f, 16 / 256.0f,   // U, V
         16.0f / 256.0f, 16.0f / 256.0f, // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0xff4433dd},                    // RGB;
        SPARK_WORLD_COLLIDE | SPARK_OBJECT_COLLIDE | SPARK_FIELD_AFFECT | SPARK_CAMERA_COLLIDE | SPARK_SEMI,
        Real(0.03),         // Mass
        Real(0.001),        // Resistance
        Real(0.8),          // Friction
        Real(0.2),          // Restitution
        TO_TIME(Real(2.0)), // Lifetime (ms)
        TO_TIME(Real(1.0)), // Lifetime variation (ms)
        ZERO,
        ZERO, // Spin rate and variation
        ZERO, // Initial size variation
        ZERO,
        ZERO, // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_DIRT
        {3.5f, 3.5f,                      // XSize, YSize
         208.0f / 256.0f, 16.0f / 256.0f, // U, V
         16.0f / 256.0f, 16.0f / 256.0f,  // Usize, Vsize;
         TPAGE_FX1, 0,                    // Tpage, pad;
         0xFFFFFFFF},                     // RGB;
        SPARK_WORLD_COLLIDE | SPARK_OBJECT_COLLIDE | SPARK_FIELD_AFFECT,
        Real(0.03),         // Mass
        Real(0.001),        // Resistance
        Real(0.4),          // Friction
        Real(0.2),          // Restitution
        TO_TIME(Real(1.5)), // Lifetime (ms)
        TO_TIME(Real(0.5)), // Lifetime variation (ms)
        ZERO,
        Real(25), // Spin rate and variation
        ZERO,     // Initial size variation
        ZERO,
        ZERO, // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_SMOKE1
        {6.0f, 6.0f,                     // XSize, YSize
         0.0f, 0.0f,                     // U, V
         64.0f / 256.0f, 64.0f / 256.0f, // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0x404040},                      // RGB;
        SPARK_OBJECT_COLLIDE | SPARK_WORLD_COLLIDE | SPARK_SPINS | SPARK_GROWS | SPARK_SEMI,
        Real(0.03),         // Mass
        Real(0.002),        // Resistance
        Real(0.0),          // Friction
        Real(0.0),          // Restitution
        TO_TIME(Real(0.5)), // Lifetime (ms)
        TO_TIME(Real(0.1)), // Lifetime variation (ms)
        Real(0.0),
        Real(6.0), // Spin rate and variation
        Real(2.0), // Initial size variation
        Real(0.0),
        Real(36.0), // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_SMOKE2
        {64.0f, 64.0f,                   // XSize, YSize
         0.0f, 0.0f,                     // U, V
         64.0f / 256.0f, 64.0f / 256.0f, // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0x606060},                      // RGB;
        SPARK_OBJECT_COLLIDE | SPARK_WORLD_COLLIDE | SPARK_SPINS | SPARK_GROWS | SPARK_SEMI,
        Real(0.03),         // Mass
        Real(0.02),         // Resistance
        Real(0.001),        // Friction
        Real(0.0),          // Restitution
        TO_TIME(Real(2.6)), // Lifetime (ms)
        TO_TIME(Real(0)),   // Lifetime variation (ms)
        Real(0.0),
        Real(6.0), // Spin rate and variation
        Real(0.0), // Initial size variation
        Real(40.0),
        Real(20.0), // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_SMOKE3
        {4.0f, 4.0f,                     // XSize, YSize
         0.0f, 0.0f,                     // U, V
         64.0f / 256.0f, 64.0f / 256.0f, // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0x404040},                      // RGB;
        SPARK_OBJECT_COLLIDE | SPARK_SPINS | SPARK_GROWS | SPARK_SEMI,
        Real(0.03),         // Mass
        Real(0.0),          // Resistance
        Real(0.0),          // Friction
        Real(0.0),          // Restitution
        TO_TIME(Real(1.5)), // Lifetime (ms)
        TO_TIME(Real(0.1)), // Lifetime variation (ms)
        Real(0.0),
        Real(6.0), // Spin rate and variation
        Real(2.0), // Initial size variation
        Real(0.0),
        Real(36.0), // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_BLUE
        {4.0f, 4.0f,                      // XSize, YSize
         224.0f / 256.0f, 16.0f / 256.0f, // U, V
         16.0f / 256.0f, 16.0f / 256.0f,  // Usize, Vsize;
         TPAGE_FX1, 0,                    // Tpage, pad;
         0x808080},                       // RGB;
        SPARK_SEMI,
        Real(0.0),          // Mass
        Real(0.0),          // Resistance
        Real(0.0),          // Friction
        Real(0.0),          // Restitution
        TO_TIME(Real(0.5)), // Lifetime (ms)
        TO_TIME(Real(0)),   // Lifetime variation (ms)
        Real(0.0),
        Real(0.0), // Spin rate and variation
        Real(0.0), // Initial size variation
        Real(0.0),
        Real(0.0), // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_BIGBLUE
        {4.0f, 4.0f,                      // XSize, YSize
         224.0f / 256.0f, 16.0f / 256.0f, // U, V
         16.0f / 256.0f, 16.0f / 256.0f,  // Usize, Vsize;
         TPAGE_FX1, 0,                    // Tpage, pad;
         0x808080},                       // RGB;
        SPARK_FIELD_AFFECT | SPARK_SEMI,
        Real(0.1),          // Mass
        Real(0.02),         // Resistance
        Real(0.1),          // Friction
        Real(0.5),          // Restitution
        TO_TIME(Real(0.5)), // Lifetime (ms)
        TO_TIME(Real(0.5)), // Lifetime variation (ms)
        Real(0.0),
        Real(0.0), // Spin rate and variation
        Real(8.0), // Initial size variation
        Real(0.0),
        Real(0.0), // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_SMALLORANGE
        {18.0f, 18.0f,                   // XSize, YSize
         192.0f / 256.0f, 32 / 256.0f,   // U, V
         16.0f / 256.0f, 16.0f / 256.0f, // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0xffffffff},                    // RGB;
        SPARK_WORLD_COLLIDE | SPARK_FIELD_AFFECT | SPARK_SEMI,
        Real(0.03),         // Mass
        Real(0.016),        // Resistance
        Real(0.0),          // Friction
        Real(0.4),          // Restitution
        TO_TIME(Real(1.2)), // Lifetime (ms)
        TO_TIME(Real(0.5)), // Lifetime variation (ms)
        ZERO,
        ZERO,    // Spin rate and variation
        Real(2), // Initial size variation
        Real(-2),
        ZERO, // Grow rate and variation
        TRAIL_FIREWORK,
    },
    {
        // SPARK_SMALLRED
        {20.0f, 20.0f,                   // XSize, YSize
         240.0f / 256.0f, 32 / 256.0f,   // U, V
         16.0f / 256.0f, 16.0f / 256.0f, // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0xffffffff},                    // RGB;
        SPARK_WORLD_COLLIDE | SPARK_CREATE_TRAIL | SPARK_FIELD_AFFECT | SPARK_SEMI,
        Real(0.03),         // Mass
        Real(0.012),        // Resistance
        Real(0.0),          // Friction
        Real(0.4),          // Restitution
        TO_TIME(Real(1.5)), // Lifetime (ms)
        TO_TIME(Real(0.5)), // Lifetime variation (ms)
        ZERO,
        ZERO,    // Spin rate and variation
        Real(5), // Initial size variation
        Real(-5),
        ZERO, // Grow rate and variation
        TRAIL_FIREWORK,
    },
    {
        // SPARK_EXPLOSION1

        {12.0f, 12.0f,                   // XSize, YSize
         64.0f / 256.0f, 0 / 256.0f,     // U, V
         64.0f / 256.0f, 64.0f / 256.0f, // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0xffffffff},                    // RGB;
        SPARK_SEMI | SPARK_SPINS | SPARK_GROWS,
        Real(0.03),         // Mass
        Real(0.015),        // Resistance
        Real(0.6),          // Friction
        Real(0.0),          // Restitution
        TO_TIME(Real(0.5)), // Lifetime (ms)
        TO_TIME(Real(0)),   // Lifetime variation (ms)
        ZERO,
        Real(6), // Spin rate and variation
        Real(0), // Initial size variation
        Real(128),
        Real(0), // Grow rate and variation
        TRAIL_NONE,

    },
    {
        // SPARK_EXPLOSION2
        {8.0f, 8.0f,                     // XSize, YSize
         64.0f / 256.0f, 0 / 256.0f,     // U, V
         64.0f / 256.0f, 64.0f / 256.0f, // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0xffffffff},                    // RGB;
        SPARK_SEMI | SPARK_SPINS | SPARK_GROWS,
        Real(0.03),         // Mass
        Real(0.015),        // Resistance
        Real(0.6),          // Friction
        Real(0.0),          // Restitution
        TO_TIME(Real(0.5)), // Lifetime (ms)
        TO_TIME(Real(0.3)), // Lifetime variation (ms)
        ZERO,
        Real(32), // Spin rate and variation
        Real(0),  // Initial size variation
        Real(12),
        Real(5), // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_STAR
        {8.0f, 8.0f,                     // XSize, YSize
         241.0f / 256.0f, 32 / 256.0f,   // U, V
         15.0f / 256.0f, 16.0f / 256.0f, // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0xffffff},                      // RGB;
        SPARK_SEMI | SPARK_GROWS,
        Real(0.0),          // Mass
        Real(0.0),          // Resistance
        Real(0.0),          // Friction
        Real(0.0),          // Restitution
        TO_TIME(Real(0.5)), // Lifetime (ms)
        TO_TIME(Real(0)),   // Lifetime variation (ms)
        Real(0.0),
        Real(0.0), // Spin rate and variation
        Real(0.0), // Initial size variation
        Real(30.0),
        Real(0.0), // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_PROBE_SMOKE
        {700.0f, 150.0f,                  // XSize, YSize
         0.0f / 256.0f, 186.0f / 256.0f,  // U, V
         256.0f / 256.0f, 64.0f / 256.0f, // Usize, Vsize;
         TPAGE_WORLD_START + 1, 0,        // Tpage, pad;
         0xffffffff},                     // RGB;
        SPARK_SEMI | SPARK_GROWS | SPARK_FLAT,
        Real(0.0),          // Mass
        Real(0.0),          // Resistance
        Real(0.0),          // Friction
        Real(0.0),          // Restitution
        TO_TIME(Real(0.5)), // Lifetime (ms)
        TO_TIME(Real(0)),   // Lifetime variation (ms)
        Real(0.0),
        Real(0.0), // Spin rate and variation
        Real(0.0), // Initial size variation
        Real(100.0),
        Real(0.0), // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_SPRINKLER
        {3.0f, 3.0f,                     // XSize, YSize
         192.0f / 256.0f, 16 / 256.0f,   // U, V
         16.0f / 256.0f, 16.0f / 256.0f, // Usize, Vsize;
                                         //      208.0f / 256.0f, 49.0f / 256.0f,        // U, V
                                         //      14.0f / 256.0f, 14.0f / 256.0f,         // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0xff202028},                    // RGB;
        SPARK_FIELD_AFFECT | SPARK_SEMI | SPARK_GROWS,
        Real(0.03),         // Mass
        Real(0.01),         // Resistance
        Real(0.2),          // Friction
        Real(0.2),          // Restitution
        TO_TIME(Real(0.9)), // Lifetime (ms)
        TO_TIME(Real(0.0)), // Lifetime variation (ms)
        ZERO,
        ZERO, // Spin rate and variation
        ZERO, // Initial size variation
        Real(8),
        Real(8), // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_SPRINKLER_BIG
        {3.0f, 3.0f,                     // XSize, YSize
         192.0f / 256.0f, 16 / 256.0f,   // U, V
         16.0f / 256.0f, 16.0f / 256.0f, // Usize, Vsize;
                                         //      208.0f / 256.0f, 49.0f / 256.0f,        // U, V
                                         //      14.0f / 256.0f, 14.0f / 256.0f,         // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0xff08080a},                    // RGB;
        SPARK_FIELD_AFFECT | SPARK_SEMI | SPARK_GROWS | SPARK_SPINS,
        Real(0.03),         // Mass
        Real(0.01),         // Resistance
        Real(0.2),          // Friction
        Real(0.2),          // Restitution
        TO_TIME(Real(1.0)), // Lifetime (ms)
        TO_TIME(Real(0.0)), // Lifetime variation (ms)
        Real(0),
        Real(6), // Spin rate and variation
        ZERO,    // Initial size variation
        Real(128),
        Real(64), // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_DOLPHIN
        {3.0f, 3.0f,                     // XSize, YSize
         192.0f / 256.0f, 16 / 256.0f,   // U, V
         16.0f / 256.0f, 16.0f / 256.0f, // Usize, Vsize;
                                         //      208.0f / 256.0f, 49.0f / 256.0f,        // U, V
                                         //      14.0f / 256.0f, 14.0f / 256.0f,         // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0xff404050},                    // RGB;
        SPARK_FIELD_AFFECT | SPARK_SEMI | SPARK_GROWS,
        Real(0.03),         // Mass
        Real(0.005),        // Resistance
        Real(0.2),          // Friction
        Real(0.2),          // Restitution
        TO_TIME(Real(1.3)), // Lifetime (ms)
        TO_TIME(Real(0.0)), // Lifetime variation (ms)
        ZERO,
        ZERO, // Spin rate and variation
        ZERO, // Initial size variation
        Real(8),
        Real(8), // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_DOLPHIN_BIG
        {3.0f, 3.0f,                     // XSize, YSize
         192.0f / 256.0f, 16 / 256.0f,   // U, V
         16.0f / 256.0f, 16.0f / 256.0f, // Usize, Vsize;
                                         //      208.0f / 256.0f, 49.0f / 256.0f,        // U, V
                                         //      14.0f / 256.0f, 14.0f / 256.0f,         // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0xff101018},                    // RGB;
        SPARK_FIELD_AFFECT | SPARK_SEMI | SPARK_GROWS | SPARK_SPINS,
        Real(0.03),         // Mass
        Real(0.005),        // Resistance
        Real(0.2),          // Friction
        Real(0.2),          // Restitution
        TO_TIME(Real(1.3)), // Lifetime (ms)
        TO_TIME(Real(0.0)), // Lifetime variation (ms)
        Real(0),
        Real(6), // Spin rate and variation
        ZERO,    // Initial size variation
        Real(96),
        Real(48), // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_SPARK3
        {3.0f, 3.0f,                  // XSize, YSize
         240.0f / 256.0f, 0 / 256.0f, // U, V
         16 / 256.0f, 16 / 256.0f,    // Usize, Vsize;
         TPAGE_FX1, 0,                // Tpage, pad;
         0xffffffff},                 // RGB;
        SPARK_WORLD_COLLIDE | SPARK_FIELD_AFFECT | SPARK_CAMERA_COLLIDE | SPARK_SEMI | SPARK_OBJECT_COLLIDE,
        Real(0.1),           // Mass
        Real(0.002),         // Resistance
        Real(0.0),           // Friction
        Real(0.8),           // Restitution
        TO_TIME(Real(4.0)),  // Lifetime (ms)
        TO_TIME(Real(0.05)), // Lifetime variation (ms)
        ZERO,
        ZERO, // Spin rate and variation
        ZERO, // Initial size variation
        ZERO,
        ZERO,        // Grow rate and variation
        TRAIL_SPARK, // trail type
    },

    {
        // SPARK_ROADDUST
        {6.0f, 6.0f,                     // XSize, YSize
         0.0f, 0.0f,                     // U, V
         64.0f / 256.0f, 64.0f / 256.0f, // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0x404040},                      // RGB;
        SPARK_OBJECT_COLLIDE | SPARK_WORLD_COLLIDE | SPARK_SPINS | SPARK_GROWS | SPARK_SEMI,
        Real(0.03),         // Mass
        Real(0.002),        // Resistance
        Real(0.0),          // Friction
        Real(0.0),          // Restitution
        TO_TIME(Real(0.5)), // Lifetime (ms)
        TO_TIME(Real(0.1)), // Lifetime variation (ms)
        Real(0.0),
        Real(6.0), // Spin rate and variation
        Real(2.0), // Initial size variation
        Real(0.0),
        Real(36.0), // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_GRASSDUST
        {6.0f, 6.0f,                     // XSize, YSize
         0.0f, 0.0f,                     // U, V
         64.0f / 256.0f, 64.0f / 256.0f, // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0x141b10},                      // RGB;
        SPARK_OBJECT_COLLIDE | SPARK_WORLD_COLLIDE | SPARK_SPINS | SPARK_GROWS | SPARK_SEMI,
        Real(0.03),         // Mass
        Real(0.002),        // Resistance
        Real(0.0),          // Friction
        Real(0.0),          // Restitution
        TO_TIME(Real(0.5)), // Lifetime (ms)
        TO_TIME(Real(0.1)), // Lifetime variation (ms)
        Real(0.0),
        Real(6.0), // Spin rate and variation
        Real(2.0), // Initial size variation
        Real(0.0),
        Real(36.0), // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_SOILDUST
        {6.0f, 6.0f,                     // XSize, YSize
         0.0f, 0.0f,                     // U, V
         64.0f / 256.0f, 64.0f / 256.0f, // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
                                         //      0x080400},  // RGB;
         0x1c1910},                      // RGB;
        SPARK_OBJECT_COLLIDE | SPARK_WORLD_COLLIDE | SPARK_SPINS | SPARK_GROWS | SPARK_SEMI,
        Real(0.03),         // Mass
        Real(0.002),        // Resistance
        Real(0.0),          // Friction
        Real(0.0),          // Restitution
        TO_TIME(Real(0.5)), // Lifetime (ms)
        TO_TIME(Real(0.1)), // Lifetime variation (ms)
        Real(0.0),
        Real(6.0), // Spin rate and variation
        Real(2.0), // Initial size variation
        Real(120.0),
        Real(20.0), // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_GRAVELDUST
        {6.0f, 6.0f,                     // XSize, YSize
         0.0f, 0.0f,                     // U, V
         64.0f / 256.0f, 64.0f / 256.0f, // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0x404040},                      // RGB;
        SPARK_OBJECT_COLLIDE | SPARK_WORLD_COLLIDE | SPARK_SPINS | SPARK_GROWS | SPARK_SEMI,
        Real(0.03),         // Mass
        Real(0.002),        // Resistance
        Real(0.0),          // Friction
        Real(0.0),          // Restitution
        TO_TIME(Real(0.5)), // Lifetime (ms)
        TO_TIME(Real(0.1)), // Lifetime variation (ms)
        Real(0.0),
        Real(6.0), // Spin rate and variation
        Real(2.0), // Initial size variation
        Real(0.0),
        Real(36.0), // Grow rate and variation
        TRAIL_NONE,
    },
    {
        // SPARK_SANDDUST
        {6.0f, 6.0f,                     // XSize, YSize
         0.0f, 0.0f,                     // U, V
         64.0f / 256.0f, 64.0f / 256.0f, // Usize, Vsize;
         TPAGE_FX1, 0,                   // Tpage, pad;
         0x100800},                      // RGB;
        SPARK_OBJECT_COLLIDE | SPARK_WORLD_COLLIDE | SPARK_SPINS | SPARK_GROWS | SPARK_SEMI,
        Real(0.03),         // Mass
        Real(0.002),        // Resistance
        Real(0.0),          // Friction
        Real(0.0),          // Restitution
        TO_TIME(Real(0.5)), // Lifetime (ms)
        TO_TIME(Real(0.1)), // Lifetime variation (ms)
        Real(0.0),
        Real(6.0), // Spin rate and variation
        Real(2.0), // Initial size variation
        Real(60.0),
        Real(20.0), // Grow rate and variation
        TRAIL_NONE,
    },
};

/////////////////////////////////////////////////////////////////////
//
// Trail Data:
//
/////////////////////////////////////////////////////////////////////

TRAIL_DATA TrailData[TRAIL_NTYPES] = {
    {
        // TRAIL_FIREWORK
        225.0f / 256.0f,
        33.0f / 256.0f, // U, V
        14.0f / 256.0f,
        14.0f / 256.0f, // Usize, Vsize
        225.0f / 256.0f,
        33.0f / 256.0f, // U, V
        0xff,
        0xff,
        0xff,
        0xff, // ARGB
        TRAIL_FADES | TRAIL_SHRINKS,
        Real(0.3),      // Lifetime
        Real(5),        // Width
        TRAIL_MAX_BITS, // number of sections
        TPAGE_FX1,

    },
    {
        // TRAIL_SPARK
        246.0f / 256.0f,
        0.0f / 256.0f, // U, V
        2.0f / 256.0f,
        16.0f / 256.0f, // Usize, Vsize
        246.0f / 256.0f,
        0.0f / 256.0f, // U, V

        0xff,
        0xff,
        0xff,
        0xff, // ARGB
        TRAIL_FADES | TRAIL_SHRINKS,
        Real(0.03), // Lifetime
        Real(1),    // Width
        2,          // number of sections
        TPAGE_FX1,
    },
    {
        // TRAIL_SMOKE
        224.0f / 256.0f,
        48.0f / 256.0f, // U, V
        16.0f / 256.0f,
        16.0f / 256.0f, // Usize, Vsize
        240.0f / 256.0f,
        48.0f / 256.0f, // U, V
        0xff,
        0x88,
        0x88,
        0xaa, // ARGB

        TRAIL_FADES | TRAIL_EXPANDS,
        Real(0.4),      // Lifetime
        Real(10),       // Width
        TRAIL_MAX_BITS, // number of sections
        TPAGE_FX1,
    },
};

/////////////////////////////////////////////////////////////////////
//
// NextFreeTrail:
//
/////////////////////////////////////////////////////////////////////

TRAIL* GetFreeTrail(long trailType) {
    int iTrail;

    if (trailType < 0 || trailType >= TRAIL_NTYPES)
        return NULL;
    const auto& data = TrailData[trailType];
    if (data.MaxTrails < 2 || data.MaxTrails > TRAIL_MAX_BITS || data.LifeTime <= 0)
        return NULL;

    for (iTrail = 0; iTrail < MAX_TRAILS; iTrail++) {
        if (SparkTrail[iTrail].Free) {
            NActiveTrails++;
            SparkTrail[iTrail].Free = FALSE;
            SparkTrail[iTrail].Data = &TrailData[trailType];
            SparkTrail[iTrail].NTrails = 0;
            SparkTrail[iTrail].MaxTrails = TrailData[trailType].MaxTrails;
            SparkTrail[iTrail].FirstTrail = 0;
            return &SparkTrail[iTrail];
        }
    }

    return NULL;
}

/////////////////////////////////////////////////////////////////////
//
// FreeTrail:
//
/////////////////////////////////////////////////////////////////////

void FreeTrail(TRAIL* trail) {
    trail->Free = TRUE;
    NActiveTrails--;
}

/////////////////////////////////////////////////////////////////////
//
// UpdateTrail:
//
/////////////////////////////////////////////////////////////////////

void UpdateTrail(TRAIL* trail, FrVector3* newPos) {
    if (trail->FirstTrail == trail->MaxTrails - 1) {
        trail->FirstTrail = 0;
    } else {
        trail->FirstTrail++;
    }

    if (trail->NTrails < trail->MaxTrails) {
        trail->NTrails++;
    }

    CopyVec(newPos, &trail->Pos[trail->FirstTrail]);
}

void ModifyFirstTrail(TRAIL* trail, FrVector3* newPos) {
    CopyVec(newPos, &trail->Pos[trail->FirstTrail]);
}

/////////////////////////////////////////////////////////////////////
//
// InitSparks:
//
/////////////////////////////////////////////////////////////////////

void InitSparks() {
    FrClearSparkCollisionCache();
    int iSpark, iTrail;

    for (iSpark = 0; iSpark < MAX_SPARKS; iSpark++) {
        Sparks[iSpark].Free = TRUE;
    }
    NActiveSparks = 0;

    for (iTrail = 0; iTrail < MAX_TRAILS; iTrail++) {
        SparkTrail[iTrail].Free = TRUE;
    }
    NActiveTrails = 0;
}

/////////////////////////////////////////////////////////////////////
//
// GetFreeSpark:
//
/////////////////////////////////////////////////////////////////////

static unsigned sparkGenerations[MAX_SPARKS]{};
static long recordedSparkPlayback = 0;
unsigned FrSparkGeneration(int index) { return sparkGenerations[index]; }
long FrSetRecordedSparkPlayback(long enabled) {
    const long previous = recordedSparkPlayback; recordedSparkPlayback = enabled; return previous;
}
SPARK* GetFreeSpark() {
    int iSpark;

    // Find first free spark
    for (iSpark = 0; iSpark < MAX_SPARKS; iSpark++) {
        if (Sparks[iSpark].Free) {
            Sparks[iSpark].Free = FALSE;
            ++sparkGenerations[iSpark];
            NActiveSparks++;
            return &Sparks[iSpark];
        }
    }

    // No free sparks
    return NULL;
}

/////////////////////////////////////////////////////////////////////
//
// FreeSpark:
//
/////////////////////////////////////////////////////////////////////

void FreeSpark(SPARK* spark) {
    if (spark->Trail != NULL) {
        FreeTrail(spark->Trail);
    }

    spark->Free = TRUE;
    NActiveSparks--;
}

// Ambient emitters share this pool with weapons. Make room for a complete
// burst before emitting any of it, keeping recent explosions ahead of scenery.
void ReserveWeaponSparks(int count) {
    if (recordedSparkPlayback) return;
    count = (std::min)(count, MAX_SPARKS);
    while (MAX_SPARKS - NActiveSparks < count) {
        SPARK* oldest = nullptr;
        float age = -1.f;
        for (auto& spark : Sparks) {
            if (spark.Free)
                continue;
            const bool explosion = spark.Data == &SparkData[SPARK_EXPLOSION1] ||
                                   spark.Data == &SparkData[SPARK_EXPLOSION2];
            const float score = spark.Age / (std::max)(.001f, float(spark.Data->LifeTime)) -
                                (explosion ? 2.f : 0.f);
            if (!oldest || score > age) {
                oldest = &spark;
                age = score;
            }
        }
        if (!oldest)
            break;
        FreeSpark(oldest);
    }
}

/////////////////////////////////////////////////////////////////////
//
// UpdateAllSparks:
//
/////////////////////////////////////////////////////////////////////

void ProcessSparks() {

    // Bodies cannot move while this particle pass runs. Snapshot eligible
    // objects once, preserving list order for the sequential contact solver.
    sparkObjects.clear();
    static std::vector<fr::BoundsTree::Box> objectBounds;
    objectBounds.clear();
    if (NActiveSparks)
        for (auto* obj = OBJ_ObjectHead; obj; obj = obj->next)
            if (obj->CollType != COLL_TYPE_NONE && obj->body.CollSkin.AllowObjColls) {
                sparkObjects.push_back(obj);
                const auto& box = obj->body.CollSkin.BBox;
                objectBounds.push_back({{box.XMin, box.YMin, box.ZMin}, {box.XMax, box.YMax, box.ZMax}});
            }
    sparkObjectTree.build(objectBounds);
    sparkObjectsPrepared = TRUE;

    int iSpark;
    FrVector3 imp, angImp, oldPos;
    FIELD_DATA fieldData;
    SPARK* spark;
    bool collided;

    for (iSpark = 0; iSpark < MAX_SPARKS; iSpark++) {
        spark = &Sparks[iSpark];

        // See if this spark is active
        if (spark->Free)
            continue;

        // Check against visimask
        if (CamVisiMask & spark->VisiMask)
            continue;

        // See if it is time to kill the spark
        spark->Age += TimeStep;
        if (spark->Age > spark->Data->LifeTime) {
            if (recordedSparkPlayback) { spark->Age = spark->Data->LifeTime; continue; }
            FreeSpark(spark);
            continue;
        }

        // Get the forces on the spark from the force fields
        if (spark->Data->SparkType & SPARK_FIELD_AFFECT) {
            fieldData.ObjectID = FIELD_PARENT_NONE;
            fieldData.Mass = spark->Data->Mass;
            fieldData.Pos = &spark->Pos;
            fieldData.Vel = &spark->Vel;
            fieldData.AngVel = &ZeroVector;
            fieldData.Quat = &IdentityQuat;
            fieldData.Mat = &Identity;
            fieldData.Priority = 0;

            AllFieldImpulses(&fieldData, &imp, &angImp);

            // Calculate new velocity
            VecPlusEqScalarVec(&spark->Vel, ONE / spark->Data->Mass, &imp);
        }

        // Add frictional drag
        VecMulScalar(&spark->Vel, ONE - (spark->Data->Resistance * FRICTION_TIME_SCALE * TimeStep));

        // Update position
        CopyVec(&spark->Pos, &oldPos);
        VecPlusEqScalarVec(&spark->Pos, TimeStep, &spark->Vel);

        // Deal with collisions
        collided = FALSE;
        if (spark->Data->SparkType & SPARK_OBJECT_COLLIDE) {
            collided = collided || SparkObjectCollide(spark);
        }

        if (spark->Data->SparkType & SPARK_WORLD_COLLIDE) {
            collided = collided || SparkWorldCollide(spark, &oldPos);
        }

        if (!collided) {
            // Rotate the spark
            if (spark->Data->SparkType & SPARK_SPINS) {
                spark->Spin += spark->SpinRate * TimeStep;
            }

            // Expand the spark
            if (spark->Data->SparkType & SPARK_GROWS) {
                spark->Grow += spark->GrowRate * TimeStep;
                // if (spark->Grow < ZERO) spark->Grow = ZERO;
            }
        }

        // Update the trail
        if (spark->Trail != NULL) {
            spark->TrailTime += TimeStep;
            if (spark->TrailTime > spark->Trail->Data->LifeTime / spark->Trail->MaxTrails) {
                UpdateTrail(spark->Trail, &spark->Pos);
                spark->TrailTime = ZERO;
            } else {
                ModifyFirstTrail(spark->Trail, &spark->Pos);
            }
        }
    }
    sparkObjectsPrepared = FALSE;
}

/////////////////////////////////////////////////////////////////////
//
// SparkCameraCollide:
//
/////////////////////////////////////////////////////////////////////

/////////////////////////////////////////////////////////////////////
//
// SparkWorldCollide:
//
/////////////////////////////////////////////////////////////////////

static bool SparkWorldCollideImpl(SPARK* spark, FrVector3* oldPos, bool reference) {
    int iPoly;
    REAL time, depth, velDotNorm;
    FrVector3 dPos, wPos;
    BBOX bBox;
    COLLGRID* grid;
    NEWCOLLPOLY* collPoly;
    bool collided = FALSE;

    grid = PosToCollGrid(&spark->Pos);
    if (grid == NULL)
        return collided;

    SetBBox(&bBox, Min(spark->Pos.v[X], oldPos->v[X]), Max(spark->Pos.v[X], oldPos->v[X]),
            Min(spark->Pos.v[Y], oldPos->v[Y]), Max(spark->Pos.v[Y], oldPos->v[Y]),
            Min(spark->Pos.v[Z], oldPos->v[Z]), Max(spark->Pos.v[Z], oldPos->v[Z]));
    fr::BoundsTree* tree = nullptr;
    if (!reference && grid->NCollPolys > 64) {
        auto entry = sparkCollisionTrees.try_emplace(grid);
        tree = &entry.first->second;
        if (entry.second) {
            std::vector<fr::BoundsTree::Box> bounds;
            bounds.reserve(grid->NCollPolys);
            for (int i = 0; i < grid->NCollPolys; ++i) {
                const auto& box = GetCollPoly(grid->CollPolyIndices[i])->BBox;
                bounds.push_back({{box.XMin, box.YMin, box.ZMin}, {box.XMax, box.YMax, box.ZMax}});
            }
            tree->build(bounds);
        }
    }
    auto query = [&]() {
        tree->query({{bBox.XMin, bBox.YMin, bBox.ZMin}, {bBox.XMax, bBox.YMax, bBox.ZMax}}, sparkCandidates);
    };
    if (tree) query();
    size_t candidate = 0;
    for (iPoly = 0; iPoly < grid->NCollPolys; ++iPoly) {
        if (tree) {
            if (candidate == sparkCandidates.size()) break;
            iPoly = int(sparkCandidates[candidate++]);
        }
        collPoly = GetCollPoly(grid->CollPolyIndices[iPoly]);

        if (PolyCameraOnly(collPoly))
            continue;

        // Quick bounding-box test
        if (!BBTestYXZ(&bBox, &collPoly->BBox))
            continue;

        // Check for point passing through collision polygon
        if (!LinePlaneIntersect(oldPos, &spark->Pos, &collPoly->Plane, &time, &depth)) {
            continue;
        }

        // Calculate the intersection point
        VecMinusVec(&spark->Pos, oldPos, &dPos);
        VecPlusScalarVec(oldPos, time, &dPos, &wPos);

        // Make sure the spark is travelling towards the poly
        velDotNorm = VecDotVec(&spark->Vel, PlaneNormal(&collPoly->Plane));
        if (velDotNorm > ZERO)
            continue;

        // Check intersection point is within the polygon boundary
        if (!PointInCollPolyBounds(&wPos, collPoly)) {
            continue;
        }

        // Keep spark on inside of the poly
        VecPlusEqScalarVec(&spark->Pos, -depth, PlaneNormal(&collPoly->Plane));

        // Rebound
        VecPlusEqScalarVec(&spark->Vel, -velDotNorm, PlaneNormal(&collPoly->Plane));
        VecMulScalar(&spark->Vel, (ONE - spark->Data->Friction));
        VecPlusEqScalarVec(&spark->Vel, -(spark->Data->Restitution * velDotNorm),
                           PlaneNormal(&collPoly->Plane));

        collided = TRUE;
        // A collision can move the endpoint into another subtree. Query again,
        // preserving source order and never revisiting earlier polygons.
        SetBBox(&bBox, Min(spark->Pos.v[X], oldPos->v[X]), Max(spark->Pos.v[X], oldPos->v[X]),
                Min(spark->Pos.v[Y], oldPos->v[Y]), Max(spark->Pos.v[Y], oldPos->v[Y]),
                Min(spark->Pos.v[Z], oldPos->v[Z]), Max(spark->Pos.v[Z], oldPos->v[Z]));
        if (tree) {
            query();
            candidate = std::upper_bound(sparkCandidates.begin(), sparkCandidates.end(), unsigned(iPoly)) -
                        sparkCandidates.begin();
        }
    }

    return collided;
}

bool SparkWorldCollide(SPARK* spark, FrVector3* oldPos) {
    static const bool verify = std::getenv("FREEVOLT_VERIFY_SPARKS") != nullptr;
    SPARK original;
    if (verify) original = *spark;
    const bool collided = SparkWorldCollideImpl(spark, oldPos, FALSE);
    if (verify) {
        const bool expected = SparkWorldCollideImpl(&original, oldPos, TRUE);
        if (collided != expected || memcmp(&original.Pos, &spark->Pos, sizeof(FrVector3)) ||
            memcmp(&original.Vel, &spark->Vel, sizeof(FrVector3)))
            throw std::runtime_error("Particle spatial query differs from full collision scan");
    }
    return collided;
}

/////////////////////////////////////////////////////////////////////
//
// SparkObjectCollide: check for collisions between sparks and objects
//
/////////////////////////////////////////////////////////////////////

static bool SparkObjectCollideImpl(SPARK* spark, bool reference) {
    OBJECT* obj;
    bool collided = FALSE;
    const bool indexed = sparkObjectsPrepared && !reference;
    auto query = [&]() {
        const auto& p = spark->Pos.v;
        sparkObjectTree.query({{p[X], p[Y], p[Z]}, {p[X], p[Y], p[Z]}}, sparkObjectCandidates);
    };
    if (indexed) query();
    size_t candidate = 0;

    for (obj = OBJ_ObjectHead; indexed || obj != NULL; obj = indexed ? nullptr : obj->next) {
        unsigned source = 0;
        if (indexed) {
            if (candidate == sparkObjectCandidates.size()) break;
            source = sparkObjectCandidates[candidate++];
            obj = sparkObjects[source];
        }

        // See if this object allows collisions
        if (obj->CollType == COLL_TYPE_NONE)
            continue;
        if (obj->body.CollSkin.AllowObjColls == FALSE)
            continue;

        // Quick bounding box test
        if (!PointInBBox(&spark->Pos, &obj->body.CollSkin.BBox))
            continue;

        const bool contact = IsBodyConvex(&obj->body) ? SparkConvexCollide(spark, &obj->body) :
                             IsBodySphere(&obj->body) ? SparkSphereCollide(spark, &obj->body) : FALSE;
        if (contact) {
            collided = TRUE;
            if (indexed) {
                query();
                candidate = std::upper_bound(sparkObjectCandidates.begin(), sparkObjectCandidates.end(), source) -
                            sparkObjectCandidates.begin();
            }
        }
    }

    return collided;
}

bool SparkObjectCollide(SPARK* spark) {
    static const bool verify = std::getenv("FREEVOLT_VERIFY_SPARKS") != nullptr;
    SPARK original;
    if (verify) original = *spark;
    const bool collided = SparkObjectCollideImpl(spark, FALSE);
    if (verify) {
        const bool expected = SparkObjectCollideImpl(&original, TRUE);
        if (collided != expected || memcmp(&original.Pos, &spark->Pos, sizeof(FrVector3)) ||
            memcmp(&original.Vel, &spark->Vel, sizeof(FrVector3)))
            throw std::runtime_error("Particle object query differs from full collision scan");
    }
    return collided;
}

bool SparkConvexCollide(SPARK* spark, NEWBODY* body) {
    int iSkin;
    REAL depth, velDotNorm;
    FrVector3 dVel;
    PLANE plane;
    bool collided = FALSE;

    for (iSkin = 0; iSkin < body->CollSkin.NConvex; iSkin++) {

        if (!PointInConvex(&spark->Pos, &body->CollSkin.WorldConvex[iSkin], &plane, &depth))
            continue;

        collided = TRUE;

        // move spark out of object and rebound
        VecPlusEqScalarVec(&spark->Pos, -depth + COLL_EPSILON, PlaneNormal(&plane));
        velDotNorm = VecDotVec(&spark->Vel, PlaneNormal(&plane));
        VecPlusEqScalarVec(&spark->Vel, -(ONE + spark->Data->Restitution) * velDotNorm, PlaneNormal(&plane));

        // Add simple friction
        VecMinusVec(&body->Centre.Vel, &spark->Vel, &dVel);
        VecPlusEqScalarVec(&spark->Vel, spark->Data->Friction, &dVel);
    }

    return collided;
}

bool SparkSphereCollide(SPARK* spark, NEWBODY* body) {
    return FALSE;
}

/////////////////////////////////////////////////////////////////////
//
// CreateSpark: Create a spark travelling along the look direction
// of the passed matrix, with a random variation (0-1).
//
/////////////////////////////////////////////////////////////////////

SPARK* CreateSpark(SPARK_TYPE type, FrVector3* pos, FrVector3* vel, REAL velVar, VISIMASK mask) {
    if (recordedSparkPlayback) return NULL;

    FrVector3 dV;
    SPARK* spark;

    // Empty custom slots are disabled. Never index outside the table or
    // simulate zero-mass particles from an undefined track effect.
    if (type < 0 || type >= SPARK_NTYPES)
        return NULL;
    if (type >= SPARK_DEFAULT_NTYPES && (SparkData[type].Mass <= 0 || SparkData[type].LifeTime <= 0))
        return NULL;

    // Get the next available spark
    spark = GetFreeSpark();

    // make sure there were some left
    if (spark == NULL)
        return NULL;

    // Set the visimask
    spark->VisiMask = mask;

    // Choose the random vector to add to the velocity
    SetVec(&dV, velVar - frand(2 * velVar), velVar - frand(2 * velVar), velVar - frand(2 * velVar));

    // Generate the initial velocity
    VecPlusVec(vel, &dV, &spark->Vel)

        // Set the initial position
        CopyVec(pos, &spark->Pos);

    // Setup pointer to physical info for this spark type
    spark->Data = &SparkData[type];

    // Set the death time
    spark->Age = frand(SparkData[type].LifeTimeVar);

    // Set initial rotation
    if (spark->Data->SparkType & SPARK_SPINS) {
        spark->Spin = frand(ONE);
        spark->SpinRate =
            spark->Data->SpinRateBase + (spark->Data->SpinRateVar * HALF) - frand(spark->Data->SpinRateVar);
    } else {
        spark->Spin = ZERO;
        spark->SpinRate = ZERO;
    }

    // Set initial growth amount
    spark->Grow = frand(spark->Data->SizeVar);
    if (spark->Data->SparkType & SPARK_GROWS) {
        spark->GrowRate = spark->Data->GrowRateBase + frand(spark->Data->GrowRateVar);
    } else {
        spark->GrowRate = ZERO;
    }

    // Set up the trail
    if (spark->Data->SparkType & SPARK_CREATE_TRAIL) {
        spark->Trail = GetFreeTrail(spark->Data->TrailType);
        if (spark->Trail != NULL) {
            CopyVec(&spark->Pos, &spark->Trail->Pos[0]);
            spark->TrailTime = ZERO;
        }
    } else {
        spark->Trail = NULL;
    }

    // Sucess
    return spark;
}

/////////////////////////////////////////////////////////////////////
//
// SparkProbability: return the probability of a spark being
// generated for a sliding velocity as passed
//
/////////////////////////////////////////////////////////////////////

REAL SparkProbability(REAL vel) {
    REAL prob;

    prob = gSparkDensity * (vel - MIN_SPARK_VEL) / (MAX_SPARK_VEL - MIN_SPARK_VEL);

    if (prob < ZERO)
        return ZERO;
    if (prob > ONE)
        return ONE;
    return prob;
}

/////////////////////////////////////////////////////////////////////
//
// RenderSpark: draw one spark
//
/////////////////////////////////////////////////////////////////////

void DrawSparkTrail(TRAIL* trail) {
    int iTrail, thisTrail, lastTrail;
    long a, r, g, b;
    REAL dx, dy, dt, dLen, width;
    DRAW_SEMI_POLY poly;
    VERTEX_TEX1 sPos, ePos;
    VERTEX_TEX1* vert = poly.Verts;

    poly.Fog = FALSE;
    poly.VertNum = 4;
    poly.Tpage = trail->Data->TexturePage;
    poly.SemiType = TRUE;

    SET_TPAGE((short)poly.Tpage);
    vert[3].tu = trail->Data->U;
    vert[3].tv = trail->Data->V;

    vert[0].tu = trail->Data->U + trail->Data->Usize;
    vert[0].tv = trail->Data->V;

    vert[1].tu = trail->Data->U + trail->Data->Usize;
    vert[1].tv = trail->Data->V + trail->Data->Vsize;

    vert[2].tu = trail->Data->U;
    vert[2].tv = trail->Data->V + trail->Data->Vsize;

    ZWRITE_OFF();
    FOG_OFF();
    BLEND_ON();
    BLEND_SRC(fr::One);
    BLEND_DEST(fr::One);

    thisTrail = trail->FirstTrail;
    lastTrail = (trail->FirstTrail - 1);
    if (lastTrail < 0)
        lastTrail = trail->MaxTrails - 1;

    // Calculate first section end coordinates
    RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &trail->Pos[thisTrail], (REAL*)&ePos);
    RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &trail->Pos[lastTrail], (REAL*)&sPos);
    dx = ePos.sx - sPos.sx;
    dy = ePos.sy - sPos.sy;
    dLen = (REAL)sqrt(dx * dx + dy * dy);
    dt = dx;
    dx = dy / dLen;
    dy = -dt / dLen;

    // Set up first end vertices
    width = trail->Data->Width;
    vert[2].sx = ePos.sx + dx * width * ePos.rhw * RenderSettings.MatScaleX;
    vert[2].sy = ePos.sy + dy * width * ePos.rhw * RenderSettings.MatScaleY;
    vert[2].sz = ePos.sz;
    vert[2].rhw = ePos.rhw;
    vert[3].sx = ePos.sx - dx * width * ePos.rhw * RenderSettings.MatScaleX;
    vert[3].sy = ePos.sy - dy * width * ePos.rhw * RenderSettings.MatScaleY;
    vert[3].sz = ePos.sz;
    vert[3].rhw = ePos.rhw;

    for (iTrail = 1; iTrail < trail->NTrails; iTrail++) {

        // Get coordinates of next section
        RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &trail->Pos[lastTrail], (REAL*)&sPos);
        dx = ePos.sx - sPos.sx;
        dy = ePos.sy - sPos.sy;
        dLen = (REAL)sqrt(dx * dx + dy * dy);
        if (dLen < SMALL_REAL) {
            continue;
        }
        dt = dx;
        dx = dy / dLen;
        dy = -dt / dLen;

        // Set up next end vertices
        if (trail->Data->Type & TRAIL_SHRINKS) {
            width = trail->Data->Width - (trail->Data->Width * iTrail) / trail->MaxTrails;
        } else if (trail->Data->Type & TRAIL_EXPANDS) {
            width = trail->Data->Width + (3 * trail->Data->Width * iTrail) / (trail->MaxTrails * 2);
        } else {
            width = trail->Data->Width;
        }
        vert[0].sx = sPos.sx - dx * width * sPos.rhw * RenderSettings.MatScaleX;
        vert[0].sy = sPos.sy - dy * width * sPos.rhw * RenderSettings.MatScaleY;
        vert[0].sz = sPos.sz;
        vert[0].rhw = sPos.rhw;
        vert[1].sx = sPos.sx + dx * width * sPos.rhw * RenderSettings.MatScaleX;
        vert[1].sy = sPos.sy + dy * width * sPos.rhw * RenderSettings.MatScaleY;
        vert[1].sz = sPos.sz;
        vert[1].rhw = sPos.rhw;

        // Choose a colour
        if (trail->Data->Type & TRAIL_FADES) {
            a = trail->Data->A - iTrail * (trail->Data->A / trail->NTrails);
            r = trail->Data->R - iTrail * (trail->Data->R / trail->NTrails);
            g = trail->Data->G - iTrail * (trail->Data->G / trail->NTrails);
            b = trail->Data->B - iTrail * (trail->Data->B / trail->NTrails);
        } else {
            a = trail->Data->A;
            r = trail->Data->R;
            g = trail->Data->G;
            b = trail->Data->B;
        }
        vert[0].color = vert[1].color = r << 16 | g << 8 | b;
        if (trail->Data->Type & TRAIL_FADES) {
            a = trail->Data->A - (iTrail - 1) * (trail->Data->A / trail->NTrails);
            r = trail->Data->R - (iTrail - 1) * (trail->Data->R / trail->NTrails);
            g = trail->Data->G - (iTrail - 1) * (trail->Data->G / trail->NTrails);
            b = trail->Data->B - (iTrail - 1) * (trail->Data->B / trail->NTrails);
        } else {
            a = trail->Data->A;
            r = trail->Data->R;
            g = trail->Data->G;
            b = trail->Data->B;
        }
        vert[2].color = vert[3].color = r << 16 | g << 8 | b;

        if (iTrail == trail->NTrails - 1) {
            vert[3].tu = trail->Data->EndU;
            vert[3].tv = trail->Data->EndV;

            vert[0].tu = trail->Data->EndU + trail->Data->Usize;
            vert[0].tv = trail->Data->EndV;

            vert[1].tu = trail->Data->EndU + trail->Data->Usize;
            vert[1].tv = trail->Data->EndV + trail->Data->Vsize;

            vert[2].tu = trail->Data->EndU;
            vert[2].tv = trail->Data->EndV + trail->Data->Vsize;
        }

        // draw the poly
        fr::drawScreen(fr::Primitive::Fan, poly.Verts, poly.VertNum);

        // copy last to next
        ePos.sx = sPos.sx;
        ePos.sy = sPos.sy;
        ePos.sz = sPos.sz;
        ePos.rhw = sPos.rhw;

        vert[2].sx = vert[1].sx;
        vert[2].sy = vert[1].sy;
        vert[2].sz = vert[1].sz;
        vert[2].rhw = vert[1].rhw;
        vert[3].sx = vert[0].sx;
        vert[3].sy = vert[0].sy;
        vert[3].sz = vert[0].sz;
        vert[3].rhw = vert[0].rhw;

        // move on
        thisTrail = lastTrail;
        if (--lastTrail < 0)
            lastTrail = trail->MaxTrails - 1;
    }
}

void DrawSparks() {
    int iSpark;
    long per, semi;
    FrMatrix3 mat;
    FACING_POLY poly, *sparkPoly;
    SPARK* spark;

    const auto savedAlphaReference = fr::canvasState().alphaReference;
    ZWRITE_OFF();
    // World cutout materials may leave a high alpha reference behind. Soft
    // particle edges must not inherit that threshold.

    // loop thru all sparks
    for (iSpark = 0; iSpark < MAX_SPARKS; iSpark++) {
        if (!Sparks[iSpark].Free) {
            spark = &Sparks[iSpark];
            sparkPoly = &spark->Data->FacingPoly;

            // Check against visimask
            if (CamVisiMask & spark->VisiMask)
                continue;

            // Set up faceme info
            poly.Tpage = sparkPoly->Tpage;
            poly.Xsize = sparkPoly->Xsize;
            poly.Ysize = sparkPoly->Ysize;
            poly.U = sparkPoly->U;
            poly.V = sparkPoly->V;
            poly.Usize = sparkPoly->Usize;
            poly.Vsize = sparkPoly->Vsize;

            poly.RGB = sparkPoly->RGB;

            // Expand poly if spark
            poly.Xsize += spark->Grow;
            poly.Ysize += spark->Grow;
            if (poly.Xsize < 0.0f) {
                continue;
            }
            if (poly.Ysize < 0.0f) {
                continue;
            }

            // Bound the entire quad even when rotated. Reject it before building
            // the billboard matrix, clipping triangles or queuing transparent draws.
            float depth;
            const float radius = poly.Xsize + poly.Ysize;
            if (TestSphereToFrustum(&spark->Pos, radius, &depth) == SPHERE_OUT)
                continue;
            if (depth > 6500 && radius * 64 < depth && FrDistantDetailsActive())
                continue;

            // set the semi transparency flag
            if (spark->Data->SparkType & SPARK_SEMI) {
                // semi = 0;
                semi = -1;
                per = (long)((100.0f * (spark->Data->LifeTime - spark->Age)) / spark->Data->LifeTime);
                ModelChangeGouraud((MODEL_RGB*)&poly.RGB, per);
                BLEND_ON();
                BLEND_SRC(fr::One);
                BLEND_DEST(fr::One);
            } else {
                long alpha;
                semi = -1;
                per = (long)((255.0f * (spark->Data->LifeTime - spark->Age)) / spark->Data->LifeTime);
                alpha = per << 24;
                poly.RGB = (poly.RGB & 0xffffff) | alpha;
                BLEND_ALPHA();
                BLEND_SRC(fr::SourceAlpha);
                BLEND_DEST(fr::InverseSourceAlpha);
            }

            fr::canvasState().alphaReference = 1;
            // Rotate the spark if necessary and then draw
            if (spark->Data->SparkType & SPARK_SPINS) {
                RotationZ(&mat, spark->Spin);
                if (spark->Data->SparkType & SPARK_FLAT) {
                    DrawHorizontalPoly(&Sparks[iSpark].Pos, /*&mat, */ &poly, semi, 0);
                } else {
                    DrawFacingPolyRot(&Sparks[iSpark].Pos, &mat, &poly, semi, 0);
                }
            } else {
                if (spark->Data->SparkType & SPARK_FLAT) {
                    DrawHorizontalPoly(&Sparks[iSpark].Pos, &poly, semi, 0);
                } else {
                    DrawFacingPoly(&Sparks[iSpark].Pos, &poly, semi, 0);
                }
            }
        }
    }
    fr::canvasState().alphaReference = savedAlphaReference;
}

/////////////////////////////////////////////////////////////////////
//
// DrawTrails:
//
/////////////////////////////////////////////////////////////////////

void DrawTrails() {
    int iTrail;

    for (iTrail = 0; iTrail < MAX_TRAILS; iTrail++) {
        if (SparkTrail[iTrail].Free)
            continue;

        DrawSparkTrail(&SparkTrail[iTrail]);
    }
}

//--------------------------------------------------------------------------------------------------------------------------
