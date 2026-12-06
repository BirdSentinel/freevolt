#pragma once
#include <array>
#include <filesystem>
#include <string>
#include <vector>
#include <functional>

// RTU geometry and grid conventions originate in rvsource/Track Editor.
// This model has no dependency on the retired Direct3D editor window.
namespace fr_editor {
struct Vec {
    float x = 0, y = 0, z = 0;
};
struct UV {
    float u, v;
};
struct Poly {
    std::vector<unsigned short> vertices;
};
struct Skin {
    unsigned char page;
    unsigned short poly;
    unsigned char rotation;
};
struct Unit {
    unsigned short mesh;
    std::vector<Skin> skins;
    std::vector<unsigned char> surfaces;
    std::vector<unsigned short> colors;
};
struct Instance {
    unsigned short unit, direction;
    short x, z, elevation;
};
struct Zone {
    Vec centre, size, links[2];
};
struct Lane {
    Vec left, right;
    float line;
};
struct Module {
    std::vector<Instance> units;
    std::vector<Zone> zones;
    std::vector<Lane> lanes[2];
};
struct Face;
struct Theme {
    std::vector<Face> floor, roomCollision;
    std::vector<std::vector<Face>> room;
    float farClip = 10000, fogStart = 8000;
    unsigned fogColor = 0;
    std::vector<Vec> vertices;
    std::vector<Poly> polys, uvPolys;
    std::vector<std::vector<unsigned>> colors;
    std::vector<std::vector<unsigned short>> sets, meshes;
    std::vector<UV> uv;
    std::vector<Unit> units;
    std::vector<Module> modules;
};
struct Tile {
    int module = 0, direction = 0, elevation = 0;
};
struct Decoration {
    std::string name, model, textureStem;
    int category = 0, type = -1, direction = 0, pitch = 0;
    std::array<int, 4> flags{};
    Vec position;
};
struct Track {
    static constexpr int size = 64;
    int width = 16, height = 16;
    std::string name = "New track";
    std::array<Tile, size * size> tiles{};
    std::vector<Vec> pickups;
    std::vector<Decoration> decorations;
};
struct Face {
    std::array<Vec, 4> vertices{};
    std::array<UV, 4> uv{};
    std::array<unsigned, 4> colors{};
    int count = 0, page = -1, material = 0, flags = 0;
};
std::vector<Decoration> decorationCatalogue(const std::filesystem::path& root);
std::vector<Face> decorationGeometry(const Decoration& item, const std::filesystem::path& root,
                                     std::vector<std::filesystem::path>& textures);
// Assembles native model parts using game pivots; resolver may cache local meshes.
std::vector<Face> decorationPreview(const Decoration& item, float seconds,
    const std::function<std::vector<Face>(const Decoration&)>& mesh);
void exportDecorationAssets(const Track& track, const std::filesystem::path& root,
    const std::filesystem::path& destination, std::vector<std::filesystem::path>& textures);
void validateDecorations(const Track& track);
Theme loadTheme(const std::filesystem::path& file);
Vec transform(Vec v, int direction, Vec offset = {});
Vec rotateObject(Vec v, int direction, int pitch);
Vec transformObject(Vec v, const Decoration& object);
std::vector<Face> geometry(const Theme& theme, const Tile& tile, int x, int z, bool collision = false,
                           bool foundations = false);
std::vector<std::vector<Face>> trackGeometry(const Theme& theme, const Track& track, bool collision = false);
void place(Track& track, const Theme& theme, Tile tile, int x, int z);
void erase(Track& track, const Theme& theme, int x, int z);
void resize(Track& track, const Theme& theme, int width, int height);
void shift(Track& track, const Theme& theme, int x, int z);
Tile moduleAt(const Track& track, const Theme& theme, int x, int z);
Track starter(const Theme& theme);
void save(const Track& track, const std::filesystem::path& file);
Track load(const Theme& theme, const std::filesystem::path& file);
// Publishes a new, complete track directory; never replaces an installed track.
void publish(const Theme& theme, const Track& track, const std::filesystem::path& destination,
             const std::filesystem::path& assets, const std::function<void(int)>& progress = {});
} // namespace fr_editor
