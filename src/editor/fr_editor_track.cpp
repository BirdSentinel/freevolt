#include "editor/fr_editor_track.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <set>
#include <map>

namespace fr_editor {
namespace {
void require(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}
struct Reader {
    std::ifstream f;
    explicit Reader(const std::filesystem::path& p) : f(p, std::ios::binary) {
        require(bool(f), "Cannot open editor assets.");
    }
    template <class T> T get() {
        T v{};
        f.read(reinterpret_cast<char*>(&v), sizeof(v));
        require(bool(f), "Truncated editor assets.");
        return v;
    }
    unsigned count(unsigned max = 8192) {
        unsigned n = get<uint16_t>();
        require(n <= max, "Invalid editor asset count.");
        return n;
    }
};
struct Writer {
    std::ofstream f;
    explicit Writer(const std::filesystem::path& p) : f(p, std::ios::binary) {
        require(bool(f), "Cannot write track file.");
    }
    template <class T> void put(T v) {
        f.write(reinterpret_cast<const char*>(&v), sizeof(v));
        require(bool(f), "Cannot write track file.");
    }
    void finish() {
        f.close();
        require(!f.fail(), "Cannot finish track file.");
    }
};
Vec add(Vec a, Vec b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
Vec sub(Vec a, Vec b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Vec mul(Vec a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}
float dot(Vec a, Vec b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
float length(Vec a) {
    return std::sqrt(dot(a, a));
}
Vec normal(Vec a, Vec b, Vec c) {
    a = sub(a, b);
    c = sub(c, b);
    Vec n{a.y * c.z - a.z * c.y, a.z * c.x - a.x * c.z, a.x * c.y - a.y * c.x};
    float l = length(n);
    return l > 0.0001f ? mul(n, 1 / l) : Vec{};
}
std::vector<unsigned short> indices(Reader& r) {
    std::vector<unsigned short> v(r.count());
    for (auto& i : v)
        i = r.get<uint16_t>();
    return v;
}
std::vector<Poly> polygons(Reader& r) {
    std::vector<Poly> v(r.count());
    for (auto& p : v) {
        p.vertices = indices(r);
        require(p.vertices.size() == 3 || p.vertices.size() == 4, "Invalid editor polygon.");
    }
    return v;
}
std::vector<std::pair<int, int>> cells(const Theme& theme, Tile tile, int x, int z) {
    require(tile.module >= 0 && tile.module < int(theme.modules.size()), "Unknown track module.");
    std::vector<std::pair<int, int>> out;
    for (const auto& u : theme.modules[tile.module].units) {
        Vec v = transform({float(u.x), 0, float(u.z)}, tile.direction);
        int cx = x + int(v.x), cz = z + int(v.z);
        require(cx >= 0 && cz >= 0 && cx < Track::size && cz < Track::size,
                "This module extends outside the grid.");
        out.push_back({cx, cz});
    }
    return out;
}
void validName(const std::string& name) {
    require(!name.empty() && name.size() <= 24 && name.find_first_not_of(' ') != std::string::npos,
            "Use a track name of 1-24 characters.");
    for (unsigned char c : name)
        require(c >= 32 && c < 127 && c != '\'' && c != '"',
                "Use letters, numbers and simple punctuation in the name.");
}
void validPickups(const Track& track) {
    require(track.pickups.size() <= 192, "Maximum 192 pickups per track.");
    for (auto p : track.pickups)
        require(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) && p.x >= -500 &&
                    p.x <= track.width * 1000 - 500 && p.z >= -500 && p.z <= track.height * 1000 - 500 &&
                    p.y >= -2200 && p.y <= 0,
                "Invalid pickup position.");
}
struct Bounds {
    Vec lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f};
    void include(Vec v) {
        lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)};
        hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)};
    }
    void write(Writer& w) {
        w.put(lo.x);
        w.put(hi.x);
        w.put(lo.y);
        w.put(hi.y);
        w.put(lo.z);
        w.put(hi.z);
    }
};
void removeInternalFaces(std::vector<Face>& faces) {
    // Shared module hull caps must disappear or every seam becomes a wall.
    // Match geometry irrespective of vertex order, as the original compiler does.
    using Key = std::vector<std::array<int, 3>>;
    std::map<Key, std::vector<size_t>> buckets;
    std::vector<bool> removed(faces.size());
    for (size_t i = 0; i < faces.size(); ++i) {
        const auto& f = faces[i];
        Key key;
        for (int j = 0; j < f.count; ++j)
            key.push_back({int(std::lround(f.vertices[j].x * 10)), int(std::lround(f.vertices[j].y * 10)),
                           int(std::lround(f.vertices[j].z * 10))});
        std::sort(key.begin(), key.end());
        auto& matches = buckets[key];
        Vec n = normal(f.vertices[0], f.vertices[1], f.vertices[2]);
        for (auto j : matches)
            if (!removed[j] &&
                dot(n, normal(faces[j].vertices[0], faces[j].vertices[1], faces[j].vertices[2])) < -.99f) {
                removed[j] = removed[i] = true;
                break;
            }
        matches.push_back(i);
    }
    size_t at = 0;
    for (size_t i = 0; i < faces.size(); ++i)
        if (!removed[i])
            faces[at++] = faces[i];
    faces.resize(at);
}
struct Route {
    std::vector<Zone> zones;
    std::vector<Vec> points;
    Vec start;
    int direction = 0;
};
Route route(const Theme& theme, const Track& track) {
    Route out;
    int start = -1, grids = 0;
    for (int z = 0; z < Track::size; ++z)
        for (int x = 0; x < Track::size; ++x) {
            const auto tile = track.tiles[z * Track::size + x];
            if (!tile.module)
                continue;
            Vec offset{float(x * 1000), float(-tile.elevation * 125), float(z * 1000)};
            if (tile.module == 1) {
                ++grids;
                start = int(out.zones.size());
                out.start = offset;
                out.direction = tile.direction;
            }
            for (auto zone : theme.modules.at(tile.module).zones) {
                zone.centre = transform(zone.centre, tile.direction, offset);
                // RTU zones end at the nominal module height. Dips and the car body
                // extend below that height, so include a small vertical tolerance.
                zone.size.y += 250.f;
                for (auto& link : zone.links)
                    link = transform(link, tile.direction, offset);
                if (tile.direction % 2)
                    std::swap(zone.size.x, zone.size.z);
                out.zones.push_back(zone);
            }
        }
    require(grids == 1, "Place exactly one Start grid (module 1).");
    require(out.zones.size() >= 4 && out.zones.size() < 512,
            "A race needs a closed circuit of at least four sections.");
    auto unordered = out.zones;
    out.zones.clear();
    std::set<int> visited;
    int current = start, exit = 1;
    do {
        require(visited.insert(current).second, "The route joins itself before reaching the start.");
        auto zone = unordered[current];
        out.zones.push_back(zone);
        // Link positions lie on the driving surface; zone centres can be far above it.
        Vec in = zone.links[1 - exit], end = zone.links[exit];
        Vec centre = zone.centre;
        centre.y = (in.y + end.y) * 0.5f;
        for (Vec p : {in, centre}) {
            if (out.points.empty() || length(sub(p, out.points.back())) > 10)
                out.points.push_back(p);
        }
        int next = -1, nextExit = 0;
        for (int j = 0; j < int(unordered.size()); ++j)
            if (j != current)
                for (int k = 0; k < 2; ++k) {
                    Vec d = sub(end, unordered[j].links[k]);
                    if (std::abs(d.x) < 0.25f && std::abs(d.z) < 0.25f && std::abs(d.y) < 1.f) {
                        require(next == -1, "Ambiguous connection: two sections use the same exit.");
                        next = j;
                        nextExit = 1 - k;
                    }
                }
        require(next >= 0, "The circuit is open or adjacent sections have different heights.");
        current = next;
        exit = nextExit;
    } while (current != start);
    require(visited.size() == unordered.size(), "All driving sections must belong to the same circuit.");
    require(out.points.size() < 1024, "Too many route nodes.");
    return out;
}
} // namespace

Vec transform(Vec v, int d, Vec offset) {
    switch (d & 3) {
        case 1:
            v = {v.z, v.y, -v.x};
            break;
        case 2:
            v = {-v.x, v.y, -v.z};
            break;
        case 3:
            v = {-v.z, v.y, v.x};
            break;
    }
    return add(v, offset);
}
Theme loadTheme(const std::filesystem::path& path) {
    Reader r(path);
    require(r.get<uint32_t>() == 0x20555452 && r.get<uint16_t>() == 13 && r.get<uint16_t>() == 1,
            "Unsupported RTU theme (expected PC version 13).");
    Theme t;
    t.vertices.resize(r.count());
    for (auto& v : t.vertices)
        v = r.get<Vec>();
    t.polys = polygons(r);
    t.colors.resize(r.count());
    for (auto& c : t.colors) {
        c.resize(r.count(4));
        for (auto& v : c)
            v = r.get<uint32_t>();
    }
    t.sets.resize(r.count());
    for (auto& s : t.sets)
        s = indices(r);
    t.meshes.resize(r.count());
    for (auto& m : t.meshes)
        m = indices(r);
    t.uv.resize(r.count());
    for (auto& uv : t.uv)
        uv = r.get<UV>();
    t.uvPolys = polygons(r);
    t.units.resize(r.count(1024));
    for (auto& u : t.units) {
        u.mesh = r.get<uint16_t>();
        u.skins.resize(r.count());
        for (auto& s : u.skins) {
            s.page = r.get<uint8_t>();
            s.poly = r.get<uint16_t>();
            s.rotation = r.get<uint8_t>();
        }
        u.surfaces.resize(r.count());
        for (auto& s : u.surfaces)
            s = r.get<uint8_t>();
        r.get<Vec>();
        u.colors = indices(r);
        r.get<uint16_t>();
    }
    t.modules.resize(r.count(512));
    for (auto& m : t.modules) {
        m.units.resize(r.count(64));
        for (auto& i : m.units) {
            i.unit = r.get<uint16_t>();
            i.direction = r.get<uint16_t>();
            i.x = r.get<int16_t>();
            i.z = r.get<int16_t>();
            i.elevation = r.get<int16_t>();
        }
        m.zones.resize(r.count(32));
        for (auto& z : m.zones)
            z = r.get<Zone>();
        for (auto& lanes : m.lanes) {
            lanes.resize(r.count(128));
            for (auto& l : lanes)
                l = r.get<Lane>();
        }
        const unsigned lights = r.count(64);
        for (unsigned j = 0; j < lights * 52; ++j)
            r.get<uint8_t>();
    }
    require(r.get<uint16_t>() == 9, "Unexpected editor texture pages.");
    r.get<uint16_t>();
    require(r.f.peek() == EOF, "Unexpected editor asset data.");
    for (const auto& p : t.polys)
        for (auto i : p.vertices)
            require(i < t.vertices.size(), "Invalid vertex index.");
    for (const auto& p : t.uvPolys)
        for (auto i : p.vertices)
            require(i < t.uv.size(), "Invalid texture coordinate.");
    for (const auto& s : t.sets)
        for (auto i : s)
            require((i & 0x7fff) < t.polys.size(), "Invalid polygon index.");
    for (const auto& m : t.meshes) {
        require(m.size() == 3, "Invalid mesh.");
        for (auto i : m)
            require(i < t.sets.size(), "Invalid mesh set.");
    }
    for (const auto& u : t.units) {
        require(u.mesh < t.meshes.size(), "Invalid unit mesh.");
        for (auto s : u.skins)
            require(s.poly < t.uvPolys.size() && (s.page & 127) <= 8, "Invalid skin.");
    }
    for (const auto& m : t.modules)
        for (auto i : m.units)
            require(i.unit < t.units.size() && i.direction < 4, "Invalid module instance.");
    Reader environment(path.parent_path() / "reference-room.bin");
    for (char c : std::string("FVROOM01"))
        require(environment.get<char>() == c, "Invalid editor environment.");
    const unsigned groups = environment.get<uint32_t>();
    require(groups >= 3 && groups < 4096, "Invalid editor environment groups.");
    t.farClip = environment.get<float>();
    t.fogStart = environment.get<float>();
    t.fogColor = environment.get<uint32_t>();
    require(t.fogStart >= 0 && t.farClip > t.fogStart && t.farClip <= 100000,
            "Invalid editor environment fog.");
    for (unsigned group = 0; group < groups; ++group) {
        const unsigned count = environment.get<uint32_t>();
        require(count > 0 && count < 32768, "Invalid editor scenery mesh.");
        std::vector<Face> faces;
        for (unsigned i = 0; i < count; ++i) {
            Face face;
            face.count = environment.get<int32_t>();
            face.page = environment.get<int32_t>();
            face.material = environment.get<int32_t>();
            require((face.count == 3 || face.count == 4) && face.page >= -1 && face.page < 8,
                    "Invalid editor scenery face.");
            for (auto& v : face.vertices)
                v = environment.get<Vec>();
            for (auto& color : face.colors)
                color = environment.get<uint32_t>();
            for (auto& uv : face.uv)
                uv = environment.get<UV>();
            faces.push_back(face);
        }
        if (group == 0)
            t.floor = std::move(faces);
        else if (group + 1 == groups)
            t.roomCollision = std::move(faces);
        else
            t.room.push_back(std::move(faces));
    }
    return t;
}
std::vector<Face> geometry(const Theme& t, const Tile& tile, int x, int z, bool collision, bool foundations) {
    std::vector<Face> out;
    for (const auto& instance : t.modules.at(tile.module).units) {
        const auto& u = t.units.at(instance.unit);
        const auto& mesh = t.meshes.at(u.mesh);
        Vec offset =
            transform({float(instance.x * 1000), float(-instance.elevation * 125), float(instance.z * 1000)},
                      tile.direction, {float(x * 1000), float(-tile.elevation * 125), float(z * 1000)});
        int direction = (instance.direction + tile.direction) & 3;
        size_t surface = 0;
        for (int set = 0; set < 3; ++set)
            for (size_t p = 0; p < t.sets[mesh[set]].size(); ++p, ++surface) {
                if (collision ? set != 2 : set == 2)
                    continue;
                unsigned index = t.sets[mesh[set]][p];
                const auto& poly = t.polys.at(index & 0x7fff);
                Face f;
                f.count = int(poly.vertices.size());
                // Original compiler reverses RTU winding for the runtime world format.
                const int order[4] = {2, 1, 0, 3};
                for (int j = 0; j < f.count; ++j)
                    f.vertices[j] = transform(t.vertices.at(poly.vertices[order[j]]), direction, offset);
                if (surface < u.surfaces.size())
                    f.material = u.surfaces[surface];
                if (!collision && set == 1 && p < u.skins.size()) {
                    const auto skin = u.skins[p];
                    f.page = (skin.page & 127) - 1;
                    const auto& uvPoly = t.uvPolys.at(skin.poly);
                    int count = int(uvPoly.vertices.size());
                    for (int j = 0; j < f.count; ++j) {
                        int v =
                            (int(skin.rotation & 3) + order[j] * ((skin.page & 128) ? count - 1 : 1)) % count;
                        f.uv[j] = t.uv.at(uvPoly.vertices[v]);
                    }
                }
                for (int j = 0; j < f.count; ++j) {
                    f.colors[j] = 0xffc0c0c0;
                    if (set == 1 && p < u.colors.size() && u.colors[p] < t.colors.size()) {
                        const auto& c = t.colors[u.colors[p]];
                        if (order[j] < int(c.size()))
                            f.colors[j] = 0xff000000 | c[order[j]];
                    }
                }
                out.push_back(f);
            }
        // The original compiler adds a four-sided peg ring from every raised
        // unit down to ground. These walls are generated, not stored in RTU.
        if (foundations && offset.y < 0) {
            const Vec corners[] = {{-500, 0, 500}, {500, 0, 500}, {500, 0, -500}, {-500, 0, -500}};
            for (int side = 0; side < 4; ++side) {
                const Vec a = transform(corners[side], direction, offset);
                const Vec b = transform(corners[(side + 1) % 4], direction, offset);
                Face f;
                f.count = 4;
                f.vertices = {b, a, Vec{a.x, 0, a.z}, Vec{b.x, 0, b.z}};
                const unsigned shade = unsigned(std::clamp(64.f - offset.y / 2000.f * 128.f, 64.f, 192.f));
                const unsigned top = 0xff000000u | shade | (shade << 8) | (shade << 16);
                f.colors = {top, top, 0xff404040u, 0xff404040u};
                out.push_back(f);
            }
        }
    }
    return out;
}
std::vector<std::vector<Face>> trackGeometry(const Theme& theme, const Track& track, bool collision) {
    std::vector<std::vector<Face>> result;
    std::array<bool, Track::size * Track::size> occupied{};
    for (int z = 0; z < track.height; ++z)
        for (int x = 0; x < track.width; ++x) {
            const auto tile = track.tiles[z * Track::size + x];
            if (!tile.module)
                continue;
            for (auto cell : cells(theme, tile, x, z)) {
                require(cell.first >= 0 && cell.first < track.width && cell.second >= 0 &&
                            cell.second < track.height,
                        "Module extends outside the track.");
                occupied[cell.second * Track::size + cell.first] = true;
            }
            result.push_back(geometry(theme, tile, x, z, collision, true));
        }
    // Reuse the original exported floor, room, props, lighting and collision hull.
    // The playable floor always follows the selected grid dimensions.
    for (int z = 0; z < track.height; ++z)
        for (int x = 0; x < track.width; ++x)
            if (!occupied[z * Track::size + x]) {
                auto floor = theme.floor;
                if (collision) {
                    Face f;
                    f.count = 4;
                    f.vertices = {Vec{-500, 0, -500}, Vec{-500, 0, 500}, Vec{500, 0, 500}, Vec{500, 0, -500}};
                    floor = {f};
                }
                for (auto& face : floor)
                    for (int v = 0; v < face.count; ++v) {
                        face.vertices[v].x += x * 1000.f;
                        face.vertices[v].z += z * 1000.f;
                    }
                result.push_back(std::move(floor));
            }
    auto remap = [](float value, int cells) {
        if (value < -500) return value;
        if (value > 15500) return value + (cells-16)*1000.f;
        return (value+500)*(cells/16.f)-500;
    };
    auto isBoxes = [](const std::vector<Face>& faces) {
        bool raised = false;
        for (const auto& f : faces) for (int i=0;i<f.count;++i) {
            const auto& p=f.vertices[i];
            if(p.x<5549 || p.x>10501 || p.z<15874 || p.z>17001) return false;
            raised |= p.y<0;
        }
        return raised;
    };
    auto append = [&](const std::vector<Face>& source, bool boxes) {
        std::vector<Face> faces;
        // Anchor the complete stack to the adjoining wall corner, not the grid centre.
        Vec shift{track.width<16 ? (track.width-16)*1000.f : remap(13500.f,track.width)-13500.f,
                  0,(track.height-16)*1000.f};
        for(const auto& original:source) {
            Face face=original;
            float minY=original.vertices[0].y,maxY=minY,maxX=original.vertices[0].x;
            for(int i=1;i<face.count;++i) {
                minY=std::min(minY,original.vertices[i].y); maxY=std::max(maxY,original.vertices[i].y);
                maxX=std::max(maxX,original.vertices[i].x);
            }
            const bool wall=!boxes && maxY>minY;
            const bool leftWall=maxX<=-499.f;
            auto wallCoordinate=[&](float value,int axis) {
                const int cells=axis==0?track.width:track.height;
                if(!wall || cells>=16) return remap(value,cells);
                // Move whole wall assemblies toward the smaller grid. Their
                // original lengths may extend beyond it, but never compress.
                const float offset=axis==0 ? (leftWall?0.f:(cells-16)*1000.f)
                                          : (cells-16)*(leftWall?500.f:1000.f);
                return value+offset;
            };
            for(int i=0;i<face.count;++i) {
                auto& p=face.vertices[i];
                if(boxes) { p.x+=shift.x; p.z+=shift.z; }
                else { p.x=wallCoordinate(p.x,0); p.z=wallCoordinate(p.z,1); }
            }
            auto emit=[&](Face panel) {
                if((wall || boxes) && !collision) {
                    // Use world position in both axes, also on return/end panels.
                    // A constant coordinate may already lie beyond the floor.
                    auto floorShade=[](float distance) {
                        // Match the reference floor's 750/1500/3000-unit margin.
                        if(distance<=750) return 1.f;
                        if(distance<=1500) return 1.f-(distance-750)/750.f*(95.f/255.f);
                        return std::max(0.f,(3000-distance)/1500.f)*(160.f/255.f);
                    };
                    for(int i=0;i<panel.count;++i) {
                        const auto& p=panel.vertices[i];
                        float shade=1;
                        if(track.width<16)
                            shade=std::min(shade,floorShade(std::max(-500-p.x,p.x-(track.width*1000-500))));
                        if(track.height<16)
                            shade=std::min(shade,floorShade(std::max(-500-p.z,p.z-(track.height*1000-500))));
                        const auto color=panel.colors[i];
                        panel.colors[i]=(color&0xff000000u) |
                            (uint32_t(((color>>16)&255)*shade)<<16) |
                            (uint32_t(((color>>8)&255)*shade)<<8) | uint32_t((color&255)*shade);
                    }
                }
                faces.push_back(panel);
            };
            // Tile rectangular wall panels at their original texel density.
            // Short panels crop the final repeat instead of squeezing the texture.
            bool tiled=false;
            if(!collision && !boxes && face.count==4 && face.page>=0) {
                for(int axis=0;axis<2 && !tiled;++axis) {
                    auto horizontal=[&](const Vec& p) { return axis==0?p.x:p.z; };
                    auto perpendicular=[&](const Vec& p) { return axis==0?p.z:p.x; };
                    float low=horizontal(original.vertices[0]),high=low;
                    for(int i=1;i<4;++i) { low=std::min(low,horizontal(original.vertices[i])); high=std::max(high,horizontal(original.vertices[i])); }
                    if(high-low<.01f) continue;
                    int partner[4]{};
                    bool rectangle=true;
                    for(int i=0;i<4;++i) {
                        partner[i]=-1;
                        if(perpendicular(original.vertices[i])!=perpendicular(original.vertices[0])) rectangle=false;
                        for(int j=0;j<4;++j)
                            if(original.vertices[i].y==original.vertices[j].y &&
                               std::abs(horizontal(original.vertices[i])-horizontal(original.vertices[j]))==high-low) partner[i]=j;
                        if(partner[i]<0) rectangle=false;
                    }
                    if(!rectangle) continue;
                    const float start=wallCoordinate(low,axis);
                    const float end=wallCoordinate(high,axis);
                    const float length=end-start, tile=high-low;
                    if(std::abs(length-tile)<.01f) continue;
                    for(float offset=0;offset<length-.01f;offset+=tile) {
                        const float portion=std::min(tile,length-offset);
                        Face panel=face;
                        for(int i=0;i<4;++i) {
                            const bool right=horizontal(original.vertices[i])==high;
                            const int left=right?partner[i]:i, r=right?i:partner[i];
                            auto& p=panel.vertices[i];
                            const float coordinate=start+offset+(right?portion:0);
                            if(axis==0) p.x=coordinate; else p.z=coordinate;
                            const float t=right?portion/tile:0;
                            panel.uv[i]={original.uv[left].u+(original.uv[r].u-original.uv[left].u)*t,
                                         original.uv[left].v+(original.uv[r].v-original.uv[left].v)*t};
                        }
                        emit(panel);
                    }
                    tiled=true;
                }
            }
            if(!tiled) emit(face);
        }
        result.push_back(std::move(faces));
    };
    if (collision) {
        // The reference collision hull combines the room and the box stack.
        // Transform those faces by the same rule as their visible meshes.
        std::vector<Face> hull;
        for(const auto& face:theme.roomCollision) {
            append({face},isBoxes({face}));
            hull.insert(hull.end(),result.back().begin(),result.back().end());
            result.pop_back();
        }
        result.push_back(std::move(hull));
    } else {
        const std::vector<Face>* lamp=nullptr;
        for (const auto& mesh : theme.room) {
            bool light=!mesh.empty();
            for(const auto& f:mesh) for(int i=0;i<f.count;++i)
                light &= f.page<0 && f.vertices[i].y==-3000;
            if(light) {
                if(!lamp) lamp=&mesh;
            } else append(mesh,isBoxes(mesh));
        }
        if(lamp) {
            Vec lo=lamp->front().vertices[0],hi=lo;
            for(const auto& f:*lamp) for(int i=0;i<f.count;++i) {
                lo.x=std::min(lo.x,f.vertices[i].x); hi.x=std::max(hi.x,f.vertices[i].x);
                lo.z=std::min(lo.z,f.vertices[i].z); hi.z=std::max(hi.z,f.vertices[i].z);
            }
            // Keep each fixture rigid; adjust the count instead of packing the
            // original eighteen lamps into a smaller ceiling. Equal half-cell
            // margins centre the distribution between the track boundaries.
            const int columns=std::max(1,track.width/4),rows=std::max(1,track.height/4);
            for(int row=0;row<rows;++row) for(int column=0;column<columns;++column) {
                const float dx=-500+(column+.5f)*track.width*1000.f/columns-(lo.x+hi.x)*.5f;
                const float dz=-500+(row+.5f)*track.height*1000.f/rows-(lo.z+hi.z)*.5f;
                auto mesh=*lamp;
                for(auto& f:mesh) for(int i=0;i<f.count;++i) {
                    f.vertices[i].x+=dx; f.vertices[i].z+=dz;
                }
                result.push_back(std::move(mesh));
            }
        }
    }
    return result;
}
void erase(Track& track, const Theme& theme, int x, int z) {
    for (int i = 0; i < int(track.tiles.size()); ++i)
        if (track.tiles[i].module) {
            auto occupied = cells(theme, track.tiles[i], i % Track::size, i / Track::size);
            if (std::find(occupied.begin(), occupied.end(), std::make_pair(x, z)) != occupied.end())
                track.tiles[i] = {};
        }
}
Tile moduleAt(const Track& track, const Theme& theme, int x, int z) {
    for (int i = 0; i < int(track.tiles.size()); ++i)
        if (track.tiles[i].module) {
            auto footprint = cells(theme, track.tiles[i], i % Track::size, i / Track::size);
            if (std::find(footprint.begin(), footprint.end(), std::make_pair(x, z)) != footprint.end())
                return track.tiles[i];
        }
    return {};
}
void resize(Track& track, const Theme& theme, int width, int height) {
    require(width >= 1 && height >= 1 && width <= Track::size && height <= Track::size,
            "Grid dimensions must be 1-64.");
    for (int i = 0; i < int(track.tiles.size()); ++i)
        if (track.tiles[i].module)
            for (auto c : cells(theme, track.tiles[i], i % Track::size, i / Track::size))
                require(c.first < width && c.second < height,
                        "Move the track inward before shrinking the grid.");
    for (auto p : track.pickups)
        require(p.x < width * 1000 - 500 && p.z < height * 1000 - 500,
                "A pickup is outside the smaller grid.");
    auto resized = track;
    resized.width = width; resized.height = height;
    validateDecorations(resized);
    track.width = width;
    track.height = height;
}
void shift(Track& track, const Theme& theme, int dx, int dz) {
    Track out = track;
    out.tiles = {};
    for (int i = 0; i < int(track.tiles.size()); ++i)
        if (track.tiles[i].module) {
            int x = i % Track::size + dx, z = i / Track::size + dz;
            require(x >= 0 && z >= 0 && x < track.width && z < track.height, "Track would leave the grid.");
            for (auto c : cells(theme, track.tiles[i], x, z))
                require(c.first < track.width && c.second < track.height, "Track would leave the grid.");
            out.tiles[z * Track::size + x] = track.tiles[i];
        }
    for (auto& p : out.pickups) {
        p.x += dx * 1000;
        p.z += dz * 1000;
    }
    for (auto& d : out.decorations) { d.position.x += dx * 1000; d.position.z += dz * 1000; }
    validPickups(out);
    validateDecorations(out);
    track = std::move(out);
}
void place(Track& track, const Theme& theme, Tile tile, int x, int z) {
    require(tile.direction >= 0 && tile.direction < 4 && tile.elevation >= 0 && tile.elevation <= 16,
            "Invalid module transform.");
    auto footprint = cells(theme, tile, x, z);
    for (auto c : footprint)
        require(c.first < track.width && c.second < track.height, "Module extends outside the grid.");
    Track copy = track;
    for (auto c : footprint)
        erase(copy, theme, c.first, c.second);
    copy.tiles.at(z * Track::size + x) = tile;
    track = std::move(copy);
}
void save(const Track& track, const std::filesystem::path& path) {
    validName(track.name);
    validPickups(track);
    validateDecorations(track);
    require(!std::filesystem::exists(path), "This draft already exists. Choose a new slot.");
    std::filesystem::create_directories(path.parent_path());
    auto tmp = path;
    tmp += ".tmp";
    std::ofstream f(tmp);
    require(bool(f), "Cannot save track.");
    f << "FVTRACK 5 " << std::quoted(track.name) << '\n' << track.width << ' ' << track.height << '\n';
    for (auto t : track.tiles)
        f << t.module << ' ' << t.direction << ' ' << t.elevation << '\n';
    f << track.pickups.size() << '\n';
    for (auto p : track.pickups)
        f << p.x << ' ' << p.y << ' ' << p.z << '\n';
    f << track.decorations.size() << '\n';
    for (const auto& d : track.decorations) {
        f << std::quoted(d.name) << ' ' << std::quoted(d.model) << ' ' << std::quoted(d.textureStem)
          << ' ' << d.category << ' ' << d.type << ' ' << d.direction << ' ' << d.pitch;
        for (int flag : d.flags) f << ' ' << flag;
        f << ' ' << d.position.x << ' ' << d.position.y << ' ' << d.position.z << '\n';
    }
    f.close();
    require(!f.fail(), "Cannot finish track save.");
    // The destination is a new numbered draft, so a failed save cannot destroy an earlier one.
    require(!std::filesystem::exists(path), "This draft already exists. Choose a new slot.");
    std::filesystem::rename(tmp, path);
}
Track load(const Theme& theme, const std::filesystem::path& file) {
    require(std::filesystem::file_size(file) < 2097152, "Track draft is too large.");
    std::ifstream f(file);
    std::string magic;
    int version = 0;
    Track out;
    require(bool(f >> magic >> version >> std::quoted(out.name)) && magic == "FVTRACK" &&
                (version >= 1 && version <= 5),
            "Invalid track draft.");
    validName(out.name);
    if (version >= 3)
        require(bool(f >> out.width >> out.height) && out.width >= 1 && out.width <= Track::size &&
                    out.height >= 1 && out.height <= Track::size,
                "Invalid grid size.");
    const int stride = version >= 3 ? Track::size : 16;
    std::set<std::pair<int, int>> occupied;
    for (int i = 0; i < stride * stride; ++i) {
        auto& t = out.tiles[(i / stride) * Track::size + i % stride];
        require(bool(f >> t.module >> t.direction >> t.elevation), "Incomplete track draft.");
        require(t.direction >= 0 && t.direction < 4 && t.elevation >= 0 && t.elevation <= 16,
                "Invalid module transform.");
        auto footprint = cells(theme, t, i % stride, i / stride);
        if (t.module)
            for (auto c : footprint)
                require(occupied.insert(c).second, "Overlapping modules in draft.");
    }
    if (version >= 2) {
        int count = 0;
        require(bool(f >> count) && count >= 0 && count <= 192, "Invalid pickup count.");
        for (int i = 0; i < count; ++i) {
            Vec p;
            require(bool(f >> p.x >> p.y >> p.z) && std::isfinite(p.x) && std::isfinite(p.y) &&
                        std::isfinite(p.z) && p.x >= -500 && p.x <= out.width * 1000 - 500 && p.z >= -500 &&
                        p.z <= out.height * 1000 - 500 && p.y >= -2200 && p.y <= 0,
                    "Invalid pickup position.");
            out.pickups.push_back(p);
        }
    }
    if (version >= 4) {
        int count;
        require(bool(f >> count) && count >= 0 && count <= 512, "Invalid object count.");
        for (int i=0;i<count;++i) {
            Decoration d;
            require(bool(f >> std::quoted(d.name) >> std::quoted(d.model) >> std::quoted(d.textureStem)
                         >> d.category >> d.type >> d.direction), "Invalid object data.");
            if (version >= 5) require(bool(f >> d.pitch), "Invalid object pitch.");
            else { require(d.direction >= 0 && d.direction < 4, "Invalid legacy object rotation."); d.direction *= 2; }
            if(d.type==30 || d.type==50) d.direction=d.pitch=0;
            for (auto& flag : d.flags) require(bool(f >> flag), "Invalid object flags.");
            require(bool(f >> d.position.x >> d.position.y >> d.position.z), "Invalid object position.");
            out.decorations.push_back(d);
        }
        validateDecorations(out);
    }
    resize(out, theme, out.width, out.height);
    validPickups(out);
    f >> std::ws;
    require(f.eof(), "Unexpected track draft data.");
    return out;
}

Track starter(const Theme& theme) {
    // Find a one-cell flat quarter bend using the original module connection data.
    int corner = -1, straight = -1;
    for (int i = 3; i < int(theme.modules.size()); ++i) {
        const auto& m = theme.modules[i];
        if (m.units.size() != 1 || m.zones.size() != 1)
            continue;
        const auto& a = m.zones[0].links[0];
        const auto& b = m.zones[0].links[1];
        if (std::abs(a.y) > 0.1f || std::abs(b.y) > 0.1f)
            continue;
        if (std::abs(a.x - b.x) > 499 && std::abs(a.z - b.z) > 499 && corner < 0)
            corner = i;
        if (std::abs(a.x) < 0.1f && std::abs(b.x) < 0.1f && std::abs(a.z - b.z) > 999 && straight < 0)
            straight = i;
    }
    require(corner >= 0 && straight >= 0, "Theme has no basic circuit modules.");
    Track track;
    track.name = "First circuit";
    auto at = [&](int x, int z, int module, Vec a, Vec b) {
        const auto& zone = theme.modules[module].zones[0];
        for (int d = 0; d < 4; ++d) {
            Vec p = transform(zone.links[0], d), q = transform(zone.links[1], d);
            if ((length(sub(p, a)) < 1 && length(sub(q, b)) < 1) ||
                (length(sub(q, a)) < 1 && length(sub(p, b)) < 1)) {
                place(track, theme, {module, d, 0}, x, z);
                return;
            }
        }
        throw std::runtime_error("Cannot orient starter module.");
    };
    at(5, 5, corner, {0, 0, 500}, {500, 0, 0});
    at(9, 5, corner, {-500, 0, 0}, {0, 0, 500});
    at(5, 9, corner, {0, 0, -500}, {500, 0, 0});
    at(9, 9, corner, {-500, 0, 0}, {0, 0, -500});
    for (int i = 6; i < 9; ++i) {
        at(i, 5, straight, {-500, 0, 0}, {500, 0, 0});
        at(i, 9, straight, {-500, 0, 0}, {500, 0, 0});
        at(5, i, i == 7 ? 1 : straight, {0, 0, -500}, {0, 0, 500});
        at(9, i, straight, {0, 0, -500}, {0, 0, 500});
    }
    route(theme, track);
    return track;
}

void publish(const Theme& theme, const Track& track, const std::filesystem::path& destination,
             const std::filesystem::path& assets, const std::function<void(int)>& progress) {
    auto stage = [&](int index) {
        if (progress)
            progress(index);
    };
    stage(0);
    validName(track.name);
    validPickups(track);
    validateDecorations(track);
    auto path = route(theme, track);
    stage(1);
    require(!std::filesystem::exists(destination), "Track directory already exists. Export a new version.");
    auto cubes = trackGeometry(theme, track);
    std::vector<Face> collision;
    for (auto& faces : trackGeometry(theme, track, true))
        collision.insert(collision.end(), faces.begin(), faces.end());
    std::vector<std::filesystem::path> objectTextures;
    const auto assetRoot = assets.parent_path().empty() ? std::filesystem::path(".") : assets.parent_path();
    for (const auto& d : track.decorations) {
        if (d.type >= 0) continue;
        auto faces = decorationGeometry(d, assetRoot, objectTextures);
        for (auto& face : faces) if (face.page >= 0) face.page += 8;
        require(objectTextures.size() <= 56, "Objects use more than 56 additional texture pages.");
        collision.insert(collision.end(), faces.begin(), faces.end());
        for (size_t start=0;start<faces.size();start+=4096)
            cubes.emplace_back(faces.begin()+start,faces.begin()+(std::min)(start+4096,faces.size()));
    }
    stage(2);
    removeInternalFaces(collision);
    require(collision.size() < 32767, "Track has too many collision polygons.");
    auto staging = destination;
    staging += ".building";
    require(!std::filesystem::exists(staging), "An unfinished export exists. Choose another export slot.");
    std::filesystem::create_directories(staging);
    try {
        std::string base = (staging / destination.filename()).string();
        exportDecorationAssets(track, assetRoot, staging / "custom", objectTextures);
        require(objectTextures.size() <= 56, "Objects use more than 56 additional texture pages.");
        Writer world(base + ".w");
        stage(3);
        world.put(uint32_t(cubes.size()));
        for (const auto& faces : cubes) {
            Bounds bounds;
            unsigned vertices = 0;
            for (const auto& f : faces)
                for (int j = 0; j < f.count; ++j) {
                    bounds.include(f.vertices[j]);
                    ++vertices;
                }
            require(!faces.empty() && faces.size() < 32767 && vertices < 32767,
                    "Module exceeds world format limits.");
            Vec centre = mul(add(bounds.lo, bounds.hi), 0.5f);
            world.put(centre);
            world.put(length(sub(bounds.hi, centre)));
            bounds.write(world);
            world.put(int16_t(faces.size()));
            world.put(int16_t(vertices));
            unsigned v = 0;
            for (const auto& f : faces) {
                world.put(int16_t((f.flags & ~1) | (f.count == 4 ? 1 : 0)));
                world.put(int16_t(f.page));
                for (int j = 0; j < 4; ++j)
                    world.put(uint16_t(v + (j < f.count ? j : 0)));
                for (auto c : f.colors)
                    world.put(uint32_t(c));
                for (auto uv : f.uv)
                    world.put(uv);
                v += f.count;
            }
            for (const auto& f : faces) {
                Vec n = normal(f.vertices[0], f.vertices[1], f.vertices[2]);
                for (int j = 0; j < f.count; ++j) {
                    world.put(f.vertices[j]);
                    world.put(n);
                }
            }
        }
        // One bounding sphere per mesh keeps renderer culling effective without legacy cube merging.
        world.put(uint32_t(cubes.size()));
        for (unsigned i = 0; i < cubes.size(); ++i) {
            Bounds b;
            for (const auto& f : cubes[i])
                for (int j = 0; j < f.count; ++j)
                    b.include(f.vertices[j]);
            Vec c = mul(add(b.lo, b.hi), .5f);
            world.put(c);
            world.put(length(sub(b.hi, c)));
            world.put(uint32_t(1));
            world.put(uint32_t(i));
        }
        world.finish();
        Writer ncp(base + ".ncp");
        stage(4);
        ncp.put(int16_t(collision.size()));
        std::vector<Bounds> boxes;
        auto plane = [&](Vec a, Vec b, Vec c) {
            Vec n = normal(a, b, c);
            ncp.put(n);
            ncp.put(-dot(a, n));
            return n;
        };
        for (const auto& f : collision) {
            ncp.put(int32_t(f.count == 4 ? 1 : 0));
            ncp.put(int32_t(f.material));
            Vec n = plane(f.vertices[0], f.vertices[1], f.vertices[2]);
            for (int j = 0; j < 4; ++j) {
                if (j < f.count)
                    plane(add(f.vertices[j], n), f.vertices[j], f.vertices[(j + 1) % f.count]);
                else {
                    ncp.put(Vec{});
                    ncp.put(0.f);
                }
            }
            Bounds b;
            for (int j = 0; j < f.count; ++j)
                b.include(f.vertices[j]);
            b.write(ncp);
            boxes.push_back(b);
        }
        ncp.put(-3500.f);
        ncp.put(-3500.f);
        ncp.put(float(track.width + 10));
        ncp.put(float(track.height + 10));
        ncp.put(1000.f);
        for (int z = -3; z <= track.height + 6; ++z)
            for (int x = -3; x <= track.width + 6; ++x) {
                std::vector<int32_t> ids;
                for (unsigned i = 0; i < boxes.size(); ++i)
                    if (boxes[i].hi.x >= x * 1000 - 700 && boxes[i].lo.x <= x * 1000 + 700 &&
                        boxes[i].hi.z >= z * 1000 - 700 && boxes[i].lo.z <= z * 1000 + 700)
                        ids.push_back(i);
                ncp.put(int32_t(ids.size()));
                for (auto i : ids)
                    ncp.put(i);
            }
        ncp.finish();
        Writer taz(base + ".taz");
        stage(5);
        taz.put(uint32_t(path.zones.size()));
        for (unsigned i = 0; i < path.zones.size(); ++i) {
            const auto& z = path.zones[i];
            taz.put(i);
            taz.put(z.centre);
            for (int j = 0; j < 9; ++j)
                taz.put(j % 4 == 0 ? 1.f : 0.f);
            taz.put(z.size);
        }
        taz.finish();
        int count = int(path.points.size());
        std::vector<float> distances(count);
        float total = 0;
        for (int i = 1; i < count; ++i) {
            total += length(sub(path.points[i], path.points[i - 1]));
            distances[i] = total;
        }
        total += length(sub(path.points[0], path.points.back()));
        Writer pan(base + ".pan");
        pan.put(int32_t(count));
        pan.put(int32_t(0));
        pan.put(total);
        Writer fan(base + ".fan");
        fan.put(int16_t(count));
        fan.put(int16_t(0));
        for (int i = 0; i < count; ++i) {
            const int prev = (i + count - 1) % count, next = (i + 1) % count;
            float remaining = i ? total - distances[i] : 0.f;
            pan.put(path.points[i]);
            pan.put(remaining);
            for (int j = 0; j < 4; ++j)
                pan.put(int32_t(j ? -1 : prev));
            for (int j = 0; j < 4; ++j)
                pan.put(int32_t(j ? -1 : next));
            fan.put(uint8_t(1));
            fan.put(uint8_t(i == 0));
            fan.put(uint16_t(3));
            fan.put(.5f);
            fan.put(remaining);
            fan.put(.5f);
            fan.put(0.f);
            fan.put(int32_t(25));
            fan.put(int32_t(25));
            fan.put(int32_t(prev));
            fan.put(int32_t(-1));
            fan.put(int32_t(next));
            fan.put(int32_t(-1));
            Vec d = sub(path.points[next], path.points[prev]);
            float l = std::sqrt(d.x * d.x + d.z * d.z);
            require(l > 1, "Invalid navigation direction.");
            Vec side{d.z / l * 280, 0, -d.x / l * 280};
            // The runtime swaps the file's right/left endpoints when loading FAN.
            for (int j = 0; j < 2; ++j) {
                fan.put(int32_t(25));
                fan.put(add(path.points[i], mul(side, j ? -1.f : 1.f)));
            }
        }
        pan.finish();
        fan.put(int32_t(0));
        fan.put(total);
        fan.finish();
        // FILE_OBJECT: type, four flags, position, up, look (56 bytes).
        Writer objects(base + ".fob");
        stage(6);
        const auto liveCount = std::count_if(track.decorations.begin(), track.decorations.end(),
                                             [](const auto& d) { return d.type >= 0; });
        objects.put(int32_t(track.pickups.size() + liveCount));
        for (auto p : track.pickups) {
            objects.put(int32_t(30)); // OBJECT_TYPE_PICKUP
            for (int i = 0; i < 4; ++i)
                objects.put(int32_t(0));
            objects.put(p);
            objects.put(Vec{0, 1, 0});
            objects.put(Vec{0, 0, 1});
        }
        for (const auto& d : track.decorations) {
            if (d.type < 0) continue;
            objects.put(int32_t(d.type));
            auto flags=d.flags;
            if(d.type==13) {
                // Save both intersections so wrapping enters from the opposite wall.
                const auto look=rotateObject({0,0,-1},d.direction,d.pitch);
                auto edgeDistance=[&](float sign) {
                    float length=4000.f;
                    bool bounded=false;
                    auto boundary=[&](float position,float velocity,float maximum) {
                        velocity*=sign;
                        if(std::abs(velocity)<.00001f) return;
                        const float distance=((velocity>0 ? maximum : -500.f)-position)/velocity;
                        if(distance>=0 && (!bounded || distance<length)) { length=distance; bounded=true; }
                    };
                    boundary(d.position.x,look.x,track.width*1000.f-500.f);
                    boundary(d.position.z,look.z,track.height*1000.f-500.f);
                    return int32_t(length);
                };
                flags[0]=edgeDistance(1);
                flags[1]=edgeDistance(-1);
                flags[3]=0x5453; // Two-boundary editor train route.
            }
            if(d.type==70) {
                auto source=assetRoot/"levels/wild_west1/wild_west1g.bmp";
                flags[3]=0x4000+8+int(std::find(objectTextures.begin(),objectTextures.end(),source)-objectTextures.begin());
            }
            for (auto flag : flags) objects.put(int32_t(flag));
            objects.put(d.position);
            // FILE_OBJECT.Up is the local +Y basis, not world-space "up" (-Y).
            // Negating it rolls native models 180 degrees around their look axis.
            const bool pickup = d.type == 30 || d.type == 50;
            objects.put(rotateObject({0,1,0},pickup ? 0 : d.direction,pickup ? 0 : d.pitch));
            objects.put(rotateObject({0,0,1},pickup ? 0 : d.direction,pickup ? 0 : d.pitch));
        }
        objects.finish();
        Vec start = path.start;
        const float farClip = 150000.f;
        std::ofstream inf(base + ".inf");
        inf << "NAME '" << track.name << "'\nSTARTPOS " << start.x << ' ' << start.y << ' ' << start.z
            << "\nSTARTPOSREV " << start.x << ' ' << start.y << ' ' << start.z
            << "\nSTARTROT " << path.direction * .25f << "\nSTARTROTREV " << ((path.direction + 2) % 4) * .25f
            << "\nSTARTGRID 3\nSTARTGRIDREV 3\nFARCLIP " << farClip << "\nFOGSTART "
            << farClip << "\nFOGCOLOR " << ((theme.fogColor >> 16) & 255) << ' '
            << ((theme.fogColor >> 8) & 255) << ' ' << (theme.fogColor & 255)
            << "\nVERTFOGSTART 0\nVERTFOGEND 0\nWORLDRGBPER "
               "100\nMODELRGBPER 100\nINSTANCERGBPER 100\n";
        for (size_t i=0;i<objectTextures.size();++i)
            inf << "TEXTUREPROPS " << (i+8) << " 1 1 0\n";
        inf.close();
        require(!inf.fail(), "Cannot write track information.");
        for (int page = 1; page <= 8; ++page) {
            stage(7);
            char name[32];
            snprintf(name, sizeof(name), "tpage_%02d.bmp", page);
            std::filesystem::copy_file(assets / name, base + char('a' + page - 1) + ".bmp");
        }
        for (size_t i=0;i<objectTextures.size();++i) {
            const int page = int(i)+8;
            std::string suffix(1,char('a'+page%26));
            if (page >= 26) suffix += char('a'+page/26-1);
            std::filesystem::copy_file(objectTextures[i], base + suffix + ".bmp");
        }
        save(track, staging / "source.fvtrack");
        stage(8);
        std::filesystem::rename(staging, destination);
    } catch (...) {
        // Only this operation's newly created staging directory is removed.
        std::error_code ec;
        std::filesystem::remove_all(staging, ec);
        throw;
    }
}
} // namespace fr_editor
