#pragma once
#include <string>
// Main-thread level asset scope. No files are copied over the installed assets.
void FrSetAssetScope(const char* levelDirectory, long reversed);
void FrClearAssetScope();
std::string FrResolveAsset(const char* original);

// Convert legacy Xbox/data-root paths to portable, game-root-relative paths.
std::string FrPortableAssetPath(const char* original);
