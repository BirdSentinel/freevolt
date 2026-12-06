#pragma once
#include <vector>
struct FrPreviewPixels {
    unsigned width = 0, height = 0;
    std::vector<unsigned char> rgba;
};
// Worker-safe decoding. The caller resolves the asset path on the main thread.
FrPreviewPixels FrDecodePreviewTexture(const char* resolvedPath);
class FrTexture;
// Isolated, padded finish glyphs from the restored font's native alpha.
std::vector<FrTexture*> FrLoadFinishDigits(const char* source);
void FrTestFinishDigits();
