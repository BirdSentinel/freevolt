#include "editor/fr_editor_track.h"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>

namespace fr_editor {
namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
template<class T> T read(std::istream& in) {
    T value{};
    in.read(reinterpret_cast<char*>(&value), sizeof(value));
    require(bool(in), "Incomplete object model.");
    return value;
}
bool safePath(const std::string& name) {
    const std::filesystem::path path(name);
    if (path.is_absolute() || path.has_root_name() || name.find(':') != std::string::npos) return false;
    for (const auto& part : path) if (part == "..") return false;
    return true;
}
struct DiskPoly {
    int16_t type, page;
    uint16_t indices[4];
    uint32_t colors[4];
    UV uv[4];
};
struct DiskVertex { Vec position, normal; };
static_assert(sizeof(DiskPoly) == 60 && sizeof(DiskVertex) == 24);
std::string lower(std::string s) {
    for (auto& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
struct Builtin {
    int type; const char* name; const char* model;
    std::array<int,4> flags{};
};
const Builtin builtins[] = {
    {0,"Barrel","barrel"}, {1,"Beach ball","beachball"},
    {3,"Aeroplane","plane",{80,100,32,0}}, {4,"Helicopter","copter",{80,20,50,0}},
    {5,"Fire-breathing dragon","dragon1"}, {6,"Animated water","water"},
    {8,"Boat","boat1"}, {8,"Steam boat","boat2",{1,0,0,0}},
    {9,"Speed gate","speedup",{100,20,40,5}}, {10,"Radar","radar"},
    {11,"Balloon","balloon"}, {12,"Rocking horse","horse"}, {13,"Train","train"},
    {14,"Flashing light: post","light1",{0,0,50,0}}, {15,"Football","football"},
    {17,"Spaceman","spaceman"}, {36,"Wobbly cone","cone"}, {37,"Probe logo","probe"},
    {40,"Sprinkler","spbase"}, {41,"Sprinkler hose","sphose"}, {43,"Basketball","basketball"},
    {57,"Bottle","bottle"}, {58,"Bucket","bucket"}, {59,"Traffic cone","trafficcone"},
    {47,"Flowing stream","stream",{0,30,0,0}}, {47,"Swimming pool","poolwater",{1,30,0,0}},
    {52,"Tumbleweed","tumble_weed"}, {54,"Lantern","lantern"}, {56,"Sliding door","slider"},
    {60,"Can","lantern"}, {61,"Floating object","lantern"}, {65,"Ship light","shiplight"},
    {66,"Packet","packet"}, {67,"ABC block","abcblock"},
    {69,"Water ripples","stream",{0,2,0,0}}
};
std::vector<std::string> parts(const Decoration& d) {
    if (d.type == 5) return {"models/dragon1.m","models/dragon2.m","models/dragon3.m"};
    if (d.type == 40) return {"models/spbase.m","models/sphead.m"};
    if (d.type == 3) return {"models/plane.m","models/plane2.m"};
    if (d.type == 4) return {"models/copter.m","models/copter2.m","models/copter3.m"};
    if (d.type == 13) return {"models/train.m","models/train2.m","models/train3.m"};
    if(d.type==42) return {"models/basketball.m"};
    if(d.category==3) return {}; // Old drafts used edit/spot.m for effect markers.
    return d.model.empty() ? std::vector<std::string>{} : std::vector<std::string>{d.model};
}
// Texture domains of the built-in models, never inferred from installed custom tracks.
std::string modelTextures(const std::string& model) {
    const auto name = lower(std::filesystem::path(model).stem().string());
    if (name.rfind("dragon",0)==0) return "levels/toy2/dragon.bmp";
    if (name=="beachball" || name=="speedup" || name=="flap" || name=="firework") return "gfx/fxpage1.bmp";
    static const std::map<std::string,std::string> domains = {
        {"barrel","muse2"},{"mercury","muse2"},{"venus","muse2"},{"earth","muse2"},
        {"mars","muse2"},{"jupiter","muse2"},{"saturn","muse2"},{"uranus","muse2"},
        {"neptune","muse2"},{"rings","muse2"},{"spaceman","muse2"},
        {"plane","toy2"},{"copter","toy2"},{"train","toy2"},{"train2","toy2"},{"train3","toy2"},
        {"horse","toylite"},{"balloon","toylite"},{"abcblock","toylite"},
        {"spbase","nhood1"},{"sphead","nhood1"},{"sphose","nhood1"},
        {"basketball","nhood1"},{"trafficcone","nhood1"},{"n2trafficcone","nhood2"},
        {"bucket","garden1"},{"spbasegarden","garden1"},{"spheadgarden","garden1"},
        {"bottle","market1"},{"packet","market1"},{"packet1","market2"},{"slider","market2"},
        {"shiplight","ship2"},{"tumble_weed","wild_west1"},{"lantern","wild_west2"},
        {"cone","toy2"},{"probe","nhood1"}
    };
    auto found = domains.find(name);
    return found == domains.end() ? "" : "levels/"+found->second+"/"+found->second;
}
std::filesystem::path textureFile(const Decoration& d, int page, const std::filesystem::path& root) {
    if (std::filesystem::path(d.textureStem).has_extension()) return root/d.textureStem;
    std::string suffix(1,char('a'+page%26));
    if (page>=26) suffix+=char('a'+page/26-1);
    return root/(d.textureStem+suffix+".bmp");
}
int textureIndex(const std::filesystem::path& file, std::vector<std::filesystem::path>& textures) {
    require(std::filesystem::is_regular_file(file), "The object's source texture is missing.");
    auto found=std::find(textures.begin(),textures.end(),file);
    if(found==textures.end()) { textures.push_back(file); return int(textures.size()-1); }
    return int(found-textures.begin());
}

}
Vec rotateObject(Vec v, int direction, int pitch) {
    constexpr float c = .7071067811865475f;
    constexpr float sinTable[] = {0,c,1,c,0,-c,-1,-c};
    const float sp=sinTable[pitch&7], cp=sinTable[(pitch+2)&7];
    const float sy=sinTable[direction&7], cy=sinTable[(direction+2)&7];
    const Vec tilted{v.x,cp*v.y-sp*v.z,sp*v.y+cp*v.z};
    return {cy*tilted.x+sy*tilted.z,tilted.y,-sy*tilted.x+cy*tilted.z};
}
Vec transformObject(Vec v, const Decoration& object) {
    const auto r=rotateObject(v,object.type==30 || object.type==50 ? 0 : object.direction,
                             object.type==30 || object.type==50 ? 0 : object.pitch);
    return {r.x+object.position.x,r.y+object.position.y,r.z+object.position.z};
}
void validateDecorations(const Track& track) {
    require(track.decorations.size() <= 512, "Maximum 512 placed objects.");
    for (const auto& d : track.decorations) {
        require(safePath(d.model) && safePath(d.textureStem), "Invalid object asset path.");
        require(d.name.size() <= 160 && d.model.size() <= 512 && d.textureStem.size() <= 512,
                "Object asset name is too long.");
        require(d.direction >= 0 && d.direction < 8 && d.pitch >= 0 && d.pitch < 8 && d.category >= 0 && d.category <= 3,
                "Invalid object orientation or category.");
        // Only level effects with no frontend/player ownership are accepted as live objects.
        const bool effect = d.type == 30 || d.type == 50 || d.type == 16 || d.type == 33 ||
            d.type == 38 || d.type == 49 || d.type == 63 || d.type == 64 || d.type == 69 ||
            d.type == 2 || d.type == 42 || d.type == 55 || d.type == 68 || d.type == 70 || d.type == 71 || d.type == 73;
        require(d.type == -1 || effect || std::any_of(std::begin(builtins),std::end(builtins),
            [&](const auto& b) { return b.type == d.type; }), "Unsupported live object type.");
        auto range=[&](int value,int high) { require(value>=0 && value<=high,"Invalid object variant."); };
        if(d.type==2) { range(d.flags[0],11); range(d.flags[1],11); }
        if(d.type==8) range(d.flags[0],1);
        if(d.type==14) range(d.flags[0],2);
        if(d.type==47 || d.type==69) range(d.flags[0],5);
        if(d.type==55) range(d.flags[0],4);
        if(d.type==49) range(d.flags[0],47);
        if(d.type==16) { range(d.flags[0],63); require(d.flags[3]>0,"Particle rate must be positive."); }
        if(d.type==42) require(d.flags[1]==1 || d.flags[1]==15 || d.flags[1]==36 || d.flags[1]==43,
            "Unsupported thrown object.");
        const auto p = d.position;
        require(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
                p.x >= -500 && p.x <= track.width * 1000 - 500 &&
                p.z >= -500 && p.z <= track.height * 1000 - 500 && p.y >= -10000 && p.y <= 1000,
                "Object is outside the grid.");
    }
}
std::vector<Decoration> decorationCatalogue(const std::filesystem::path& root) {
    std::vector<Decoration> result;
    for (const auto& pair : {std::pair<const char*,int>{"Pickup",30}, {"Star",50}}) {
        Decoration d;
        d.name = pair.first; d.type = pair.second;
        d.model = pair.second == 30 ? "models/pickup.m" : "models/star.m";
        result.push_back(d);
    }
    for (const auto& b : builtins) {
        Decoration d;
        d.name=b.name; d.category=1; d.type=b.type; d.flags=b.flags;
        d.model=std::string("models/")+b.model+".m"; d.textureStem=modelTextures(d.model);
        result.push_back(d);
    }
    const char* planets[]={"mercury","venus","earth","mars","jupiter","saturn","uranus","neptune","pluto","moon","rings"};
    for(int i=0;i<11;++i) {
        Decoration d; d.name=std::string("Planet: ")+planets[i]; d.category=1; d.type=2;
        d.model=std::string("models/")+planets[i]+".m"; d.textureStem=modelTextures(d.model);
        d.flags={i,i,0,15}; result.push_back(d);
    }
    for(int style=1;style<3;++style) {
        Decoration d; d.name=style==1 ? "Flashing light: wall" : "Flashing light: tunnel";
        d.type=14; d.category=1; d.flags={style,0,50,0};
        d.model="models/light"+std::to_string(style+1)+".m"; result.push_back(d);
    }
    const char* waterModels[]={"stream","poolwater","gardenwater1","gardenwater2","gardenwater3","gardenwater4"};
    for(int style=1;style<6;++style) {
        Decoration d; d.name=std::string("Water ripples: ")+waterModels[style];
        d.type=69; d.category=1; d.flags={style,2,0,0};
        d.model=std::string("models/")+waterModels[style]+".m"; result.push_back(d);
    }
    // Only shipped model files are offered as static geometry. Unknown textured
    // models are omitted instead of guessing a texture from a random level.
    if (std::filesystem::is_directory(root/"models"))
        for (const auto& e : std::filesystem::directory_iterator(root/"models")) {
            if (!e.is_regular_file() || lower(e.path().extension().string())!=".m") continue;
            Decoration d;
            d.category=2; d.name=e.path().stem().string();
            d.model=std::filesystem::relative(e.path(),root).generic_string();
            d.textureStem=modelTextures(d.model);
            result.push_back(d);
        }
    const Builtin effects[] = {
        {16,"Sparks","",{1,50,0,1}}, {33,"Laser","",{1,3,0,1}},
        {38,"Clouds",""}, {63,"Rain",""}, {64,"Lightning",""},
        {2,"Sun","",{11,11,0,0}}, {42,"Basketball thrower","",{0,43,80,1}},
        {55,"Sky: neighbourhood","",{3,0,0,0}}, {55,"Sky: ship","",{0,0,0,0}},
        {55,"Sky: storm","",{1,0,0,0}}, {55,"Sky: wild west","",{2,0,0,0}},
        {55,"Sky: rooftops","",{4,0,0,0}},
        {68,"Water volume","",{500,100,500,0}}, {70,"Waving flag",""},
        {71,"Fountain jet",""}, {73,"Local fog volume","",{500,100,500,0}}
    };
    for (const auto& b : effects) {
        Decoration d; d.name=b.name; d.category=3; d.type=b.type; d.flags=b.flags;
        result.push_back(d);
    }
    const char* particles[]={"Sparks","Bright sparks","Snow","Popcorn","Gravel","Sand","Grass",
        "Electric sparks","Water spray","Dirt","Smoke: light","Smoke: dark","Smoke: thick",
        "Blue glow","Large blue glow","Orange glow","Red glow","Explosion: fire","Explosion: smoke",
        "Stars","Exhaust smoke","Sprinkler spray","Large sprinkler spray","Fountain spray",
        "Large fountain spray","Metal sparks","Road dust","Grass dust","Soil dust","Gravel dust","Sand dust"};
    for(int i=0;i<int(std::size(particles));++i) {
        if(i==1) continue; // Existing Sparks preset uses this type.
        Decoration d; d.name=std::string("Particles: ")+particles[i];
        d.type=16; d.category=3; d.flags={i,20,10,5}; result.push_back(d);
    }
    const char* ambient[] = {"hood/birds1",       "hood/dogbark",      "hood/kids",
                             "hood/tv",           "hood/lawnmower",    "hood/digger",
                             "hood/birds2",       "hood/birds3",       "toy/arcade",
                             "hood/stream",       "garden/tropics2",   "garden/tropics3",
                             "garden/tropics4",   "muse/museumam",     "market/aircond1",
                             "market/cabnhum2",   "market/carpark",    "market/freezer1",
                             "market/iceyarea",   "muse/escalate",     "muse/rotating",
                             "muse/largdoor",     "garden/stream",     "ghost/coyote1",
                             "ghost/bats",        "ghost/eagle1",      "ghost/minedrip",
                             "ghost/rattler",     "ship/intamb1",      "ship/seagulls",
                             "ship/shiphorn",     "ship/thunder1",     "ship/strmrain",
                             "ship/wash",         "garden/animal1",    "garden/animal2",
                             "garden/animal3",    "garden/animal4",    "hood/cityamb2",
                             "ghost/townbell",    "roof/traffic_mush", "roof/helicopter_loop",
                             "roof/siren_loop",   "roof/wind_loop",    "roof/steamhiss_loop",
                             "roof/electric_hum", "roof/telemetry",    "roof/air_con"};
    for (int i=0;i<int(std::size(ambient));++i) {
        if(!std::filesystem::is_regular_file(root/(std::string("wavs/")+ambient[i]+".wav"))) continue;
        Decoration d; d.type=49; d.category=3;
        d.name=std::string("Sound: ")+ambient[i]; d.flags={i,10,0,0}; result.push_back(d);
    }
    std::stable_sort(result.begin()+2,result.end(),[](const auto& a,const auto& b) {
        return a.category != b.category ? a.category < b.category : a.name < b.name;
    });
    // Do not expose entries that cannot actually be previewed/exported. Missing
    // optional asset packs and invalid/empty PRMs are common in installed levels.
    result.erase(std::remove_if(result.begin(),result.end(),[&](const auto& d) {
        try {
            if (d.type==55) {
                const char* dirs[]={"ship1","ship2","wild_west1","nhood1","roof"};
                for(const char* face:{"sky_ft.bmp","sky_rt.bmp","sky_bk.bmp","sky_lt.bmp","sky_tp.bmp","sky_bt.bmp"})
                    if(!std::filesystem::is_regular_file(root/"levels"/dirs[d.flags[0]]/face)) return true;
            }
            std::vector<std::filesystem::path> pages;
            return decorationGeometry(d,root,pages).empty();
        } catch (const std::exception&) { return true; }
    }), result.end());
    require(!result.empty() && result.front().type == 30, "Missing editor pickup model.");
    return result;
}
std::vector<Face> decorationPreview(const Decoration& item, float seconds,
    const std::function<std::vector<Face>(const Decoration&)>& mesh) {
    std::vector<Face> result;
    constexpr float tau=6.28318530718f;
    // Same local axes and pivots as AI_*Handler / RenderTrain. No live world,
    // sounds, physics or particle generators are created for a menu preview.
    auto append=[&](const std::string& model, Vec offset=Vec{}, int axis=0, float turns=0,
                    const std::string& morph=std::string{}, float blend=0) {
        auto part=item; part.type=-1; part.category=2; part.direction=part.pitch=0;
        part.position={}; part.model=model; part.textureStem=modelTextures(model);
        auto faces=mesh(part);
        std::vector<Face> target;
        if(!morph.empty()) { part.model=morph; part.textureStem=modelTextures(morph); target=mesh(part); }
        const float c=std::cos(turns*tau), s=std::sin(turns*tau);
        for(size_t f=0;f<faces.size();++f) for(int j=0;j<faces[f].count;++j) {
            auto& v=faces[f].vertices[j];
            if(target.size()==faces.size() && target[f].count==faces[f].count) {
                const auto b=target[f].vertices[j];
                v={v.x+(b.x-v.x)*blend,v.y+(b.y-v.y)*blend,v.z+(b.z-v.z)*blend};
            }
            if(axis==1) v={v.x,c*v.y+s*v.z,-s*v.y+c*v.z};
            if(axis==2) v={c*v.x-s*v.z,v.y,s*v.x+c*v.z};
            if(axis==3) v={c*v.x+s*v.y,-s*v.x+c*v.y,v.z};
            v=transformObject({v.x+offset.x,v.y+offset.y,v.z+offset.z},item);
        }
        result.insert(result.end(),faces.begin(),faces.end());
    };
    if(item.type==13) {
        append("models/train.m");
        // Two large rear wheels and two small front wheels, not one at origin.
        for(float x:{98.f,-98.f}) append("models/train2.m",{x,-136,330},1,-seconds*.3f);
        for(float x:{98.f,-98.f}) append("models/train3.m",{x,-92,-204},1,-seconds*.5f);
    } else if(item.type==3) {
        append("models/plane.m"); append("models/plane2.m",{0,-120,110},3,seconds*2);
    } else if(item.type==4) {
        append("models/copter.m");
        append("models/copter2.m",{0,-340,66},2,seconds*2);
        append("models/copter3.m",{28,-252,-200},1,seconds*2.5f);
    } else if(item.type==40) {
        append("models/spbase.m");
        append("models/sphead.m",{0,-38,0},2,-seconds*.2f+std::sin(seconds*14.285f)*.04f);
    } else if(item.type==5) {
        const float phase=std::fmod(seconds,8.f);
        float blend=phase<=2 ? phase/2 : phase<=4 ? 1 : phase<=6 ? (6-phase)/2 : 0;
        if(phase>2 && phase<2.2f) blend=1+std::sin((phase-2)*2.5f*tau)*.03f;
        if(phase>6 && phase<6.2f) blend=-std::sin((phase-6)*2.5f*tau)*.03f;
        append("models/dragon1.m");
        append("models/dragon2.m",{},0,0,"models/dragon3.m",blend);
    } else if(item.type==10) append(item.model,{},2,seconds*.75f);
    else if(item.type==12) append(item.model,{},1,std::sin(seconds*4)/50);
    else if(item.type==2) append(item.model,{},2,seconds*item.flags[3]*72.f/4096.f);
    else if(item.type==11) append(item.model,{0,std::sin(seconds)*16,0});
    else if(item.type==8) append(item.model,{0,std::sin(seconds)*15,0},1,std::sin(seconds*.7f)/90);
    else append(item.model);
    return result;
}
std::vector<Face> decorationGeometry(const Decoration& item, const std::filesystem::path& root,
                                     std::vector<std::filesystem::path>& textures) {
    require(safePath(item.model) && safePath(item.textureStem), "Invalid object asset path.");
    if (item.category == 3 && item.type >= 0) {
        const unsigned color = item.type == 33 ? 0xffff5050 : item.type == 64 ? 0xffffdc30 :
            item.type == 38 ? 0xffeeeeff : item.type == 16 ? 0xffffa040 : 0xff50c8ff;
        const Vec ring[] = {{100,0,0},{0,0,100},{-100,0,0},{0,0,-100}};
        std::vector<Face> marker;
        for (int side=0;side<4;++side) for (int half=0;half<2;++half) {
            Face f; f.count=3; f.flags=2;
            f.vertices[0] = {0,half ? 120.f : -120.f,0};
            f.vertices[1]=ring[side]; f.vertices[2]=ring[(side+1)%4];
            f.colors.fill(color);
            for (int i=0;i<3;++i) f.vertices[i]=transformObject(f.vertices[i],item);
            marker.push_back(f);
        }
        return marker;
    }
    if (item.type >= 0 && item.category == 1)
        return decorationPreview(item,0,[&](const Decoration& part) {
            return decorationGeometry(part,root,textures);
        });
    std::ifstream in(root / item.model, std::ios::binary);
    require(bool(in), "Object model is missing.");
    const auto polyCount = read<uint16_t>(in), vertexCount = read<uint16_t>(in);
    require(polyCount <= 16384 && vertexCount <= 32767, "Object model is too large.");
    std::vector<DiskPoly> polys(polyCount);
    for (auto& p : polys) p = read<DiskPoly>(in);
    std::vector<DiskVertex> vertices(vertexCount);
    for (auto& v : vertices) v = read<DiskVertex>(in);
    std::vector<Face> out;
    for (const auto& p : polys) {
        Face f; f.count = (p.type & 1) ? 4 : 3; f.flags = p.type & (1 | 2 | 4 | 256 | 1024);
        for (int j=0;j<f.count;++j) {
            require(p.indices[j] < vertices.size(), "Invalid model vertex.");
            f.vertices[j] = transformObject(vertices[p.indices[j]].position,item);
            require(std::isfinite(f.vertices[j].x) && std::isfinite(f.vertices[j].y) &&
                    std::isfinite(f.vertices[j].z), "Invalid model position.");
            f.colors[j] = p.colors[j] | ((p.type & 4) ? 0 : 0xff000000); f.uv[j] = p.uv[j];
        }
        if (p.page >= 0) {
            require(p.page < 64 && !item.textureStem.empty(), "Unknown model texture domain.");
            f.page=textureIndex(textureFile(item,p.page,root),textures);
        }
        out.push_back(f);
    }
    return out;
}
void exportDecorationAssets(const Track& track, const std::filesystem::path& root,
                            const std::filesystem::path& destination,
                            std::vector<std::filesystem::path>& textures) {
    std::set<std::string> written;
    for (const auto& d : track.decorations) {
        if (d.type < 0) continue;
        if (d.type==70) textureIndex(root/"levels/wild_west1/wild_west1g.bmp",textures);
        for (const auto& model : parts(d)) {
            if (!written.insert(model).second) continue;
            require(model.rfind("models/",0)==0 && safePath(model), "Invalid built-in model.");
            std::ifstream in(root/model,std::ios::binary);
            require(bool(in), "Missing built-in object model.");
            const auto polyCount=read<uint16_t>(in), vertexCount=read<uint16_t>(in);
            require(polyCount<=16384 && vertexCount<=32767,"Invalid built-in object model.");
            std::vector<DiskPoly> polys(polyCount);
            for(auto& p:polys) p=read<DiskPoly>(in);
            std::vector<DiskVertex> vertices(vertexCount);
            for(auto& v:vertices) v=read<DiskVertex>(in);
            auto part=d; part.model=model; part.textureStem=modelTextures(model);
            // Dragon and beach ball use dedicated engine texture pages. Other
            // objects need their original world atlas remapped to this export.
            if(d.type!=5 && d.type!=1 && d.type!=9)
                for(auto& p:polys) if(p.page>=0) {
                    require(!part.textureStem.empty(),"Unknown built-in texture domain.");
                    p.page=int16_t(8+textureIndex(textureFile(part,p.page,root),textures));
                }
            require(textures.size()<=56,"Objects use more than 56 additional texture pages.");
            std::filesystem::create_directories(destination);
            std::ofstream out(destination/std::filesystem::path(model).filename(),std::ios::binary);
            out.write(reinterpret_cast<const char*>(&polyCount),2);
            out.write(reinterpret_cast<const char*>(&vertexCount),2);
            out.write(reinterpret_cast<const char*>(polys.data()),polys.size()*sizeof(DiskPoly));
            out.write(reinterpret_cast<const char*>(vertices.data()),vertices.size()*sizeof(DiskVertex));
            require(bool(out),"Cannot write built-in object model.");
        }
        if(d.type==5) {
            std::filesystem::copy_file(root/"levels/toy2/dragon.bmp",destination/"dragon.bmp",
                std::filesystem::copy_options::overwrite_existing);
        }
    }
}

} // namespace fr_editor
