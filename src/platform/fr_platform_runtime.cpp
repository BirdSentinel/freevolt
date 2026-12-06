#include "system/fr_system_asset_scope.h"
#include <filesystem>
// Test-only link boundary for editor/race functions outside this frontend test.
// Every callable boundary fails loudly; none is a successful substitute for game logic.
#include <stdexcept>
#include <string>
#include <cstdio>
#include "system/fr_system_engine.h"
#include "camera/fr_camera_camera.h"
#include "render/fr_render_models.h"
#include "render/fr_render_world.h"
#include "object/fr_object_instances.h"
#include "physics/fr_physics_collision.h"
#include "input/fr_input_device.h"
#include "editor/fr_editor_ai.h"
#undef fopen
[[noreturn]] static void unavailable() {
    throw std::runtime_error("Frontend test reached an unlinked editor/race dependency");
}
IDirect3DDevice9* D3Ddevice = nullptr;
char Keys[256]{}, LastKeys[256]{};

void DumpMessage(const char* title, const char* message) {
    fprintf(stderr, "ASSET: %s: %s\n", title ? title : "Asset error", message ? message : "Unknown error");
    fflush(stderr);
    throw std::runtime_error(std::string(title ? title : "Asset error") + ": " +
                             (message ? message : "Unknown error"));
}

void DrawAxis(FrMatrix3*, FrVector3*) {
    unavailable();
}
void DrawBoundingBox(float, float, float, float, float, float, long, long, long, long, long, long) {
    unavailable();
}
unsigned long FrameCount = 0;
long EditMode = 0;
float EditScale = 1;
FrVector3 EditOffset{};

MODEL EditAiNodeModel[2]{};
extern std::string FrSaveRoot;
FILE* BKK_fopen(const char* path, const char* mode) {
    std::string p = FrPortableAssetPath(path);
    if (mode[0] != 'r' || strchr(mode, '+')) {
        auto root = std::filesystem::weakly_canonical(FrSaveRoot),
             target = std::filesystem::weakly_canonical(p);
        auto a = root.begin(), b = target.begin();
        for (; a != root.end() && b != target.end() && *a == *b; ++a, ++b) {
        }
        if (a != root.end() || b == target.end())
            throw std::runtime_error("Write outside save directory: " + p);
    }
    if (mode[0] == 'r' && !strchr(mode, '+'))
        p = FrResolveAsset(p.c_str());
    return std::fopen(p.c_str(), mode);
}

void QuitGame() {
    throw std::runtime_error("Original level loader reported a fatal asset error");
}
