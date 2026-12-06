#include "system/fr_system_asset_scope.h"
#include <filesystem>
#include <unordered_map>
#include <algorithm>
#include <cctype>
namespace {
std::unordered_map<std::string, std::string> replacements;
std::string normalize(std::string s) {
    std::replace(s.begin(), s.end(), '\\', '/');
    return s;
}
std::string key(std::string s) {
    for (char& c : s)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
void index(const std::filesystem::path& directory) {
    if (!std::filesystem::is_directory(directory))
        return;
    for (const auto& entry : std::filesystem::directory_iterator(directory))
        if (entry.is_regular_file())
            replacements[key(entry.path().filename().string())] = entry.path().generic_string();
}
} // namespace
std::string FrPortableAssetPath(const char* original) {
    auto path = normalize(original);
    if (path.size() >= 3 && (path[0] == 'D' || path[0] == 'd') && path[1] == ':' && path[2] == '/')
        path.erase(0, 3);
    if (key(path).rfind("gamedata/", 0) == 0)
        path.erase(0, 9);
    return path;
}
void FrClearAssetScope() {
    replacements.clear();
}
void FrSetAssetScope(const char* directory, long reversed) {
    FrClearAssetScope();
    auto path = FrPortableAssetPath(directory);
    const auto custom = std::filesystem::path(path) / "custom";
    index(custom);
    if (reversed)
        index(custom / "reversed");
}
std::string FrResolveAsset(const char* original) {
    std::string path = FrPortableAssetPath(original);
    const auto lower = key(path);
    // Save files and test artifacts must never be redirected by a track.
    if (lower.rfind("gfx/", 0) != 0 && lower.rfind("models/", 0) != 0 &&
        lower.rfind("wavs/", 0) != 0 && lower.rfind("cars/", 0) != 0 &&
        lower.rfind("levels/", 0) != 0)
        return path;
    const auto filename = key(std::filesystem::path(path).filename().string());
    const auto found = replacements.find(filename);
    if (found != replacements.end()) return found->second;
    return path;
}
