#include "system/fr_system_asset_scope.h"
#include "platform/fr_platform_bitmap_loader.h"
#include <map>
#include <filesystem>
#include <algorithm>
#include <cmath>
#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"
#include <stdexcept>
#include <string>
#include <fstream>
#include <wincodec.h>
#include <wrl/client.h>
namespace {
struct Bitmap {
    int width, height;
    std::vector<unsigned char> rgba;
    bool explicitAlpha = false;
};
Bitmap load(const char* path, bool resolve = true) {
    std::string filename = resolve ? FrResolveAsset(path) : std::string(path);
    if (!std::filesystem::is_regular_file(filename)) {
        filename = "gfx/error.bmp";
        if (!std::filesystem::is_regular_file(filename))
            return {2, 2, {255,0,255,255, 0,0,0,255, 0,0,0,255, 255,0,255,255}, true};
    }
    path = filename.c_str();
    if (filename.size() >= 4 && _stricmp(filename.c_str() + filename.size() - 4, ".tga") == 0) {
        std::ifstream input(path, std::ios::binary);
        unsigned char h[18]{};
        if (!input.read(reinterpret_cast<char*>(h), 18))
            throw std::runtime_error("Missing TGA: " + filename);
        const int width = h[12] | (h[13] << 8), height = h[14] | (h[15] << 8), bytes = h[16] / 8;
        if (h[1] || (h[2] != 2 && h[2] != 10) || (bytes != 3 && bytes != 4) || !width || !height)
            throw std::runtime_error("Unsupported TGA: " + filename);
        input.seekg(h[0], std::ios::cur);
        Bitmap result{width, height, std::vector<unsigned char>(size_t(width) * height * 4)};
        result.explicitAlpha = bytes == 4;
        size_t n = 0, total = size_t(width) * height;
        auto pixel = [&](const unsigned char* p) {
            if (n >= total)
                throw std::runtime_error("Invalid TGA packet");
            size_t x = n % width, y = n / width;
            if (!(h[17] & 32))
                y = height - 1 - y;
            if (h[17] & 16)
                x = width - 1 - x;
            auto* out = result.rgba.data() + 4 * (y * width + x);
            out[0] = p[2];
            out[1] = p[1];
            out[2] = p[0];
            out[3] = bytes == 4 ? p[3] : 255;
            ++n;
        };
        while (n < total) {
            unsigned char packet = 0, p[4]{};
            if (h[2] == 10 && !input.read(reinterpret_cast<char*>(&packet), 1))
                throw std::runtime_error("Truncated TGA");
            unsigned count = h[2] == 10 ? (packet & 127) + 1 : 1;
            if (packet & 128) {
                if (!input.read(reinterpret_cast<char*>(p), bytes))
                    throw std::runtime_error("Truncated TGA");
                for (unsigned i = 0; i < count; ++i)
                    pixel(p);
            } else
                for (unsigned i = 0; i < count; ++i) {
                    if (!input.read(reinterpret_cast<char*>(p), bytes))
                        throw std::runtime_error("Truncated TGA");
                    pixel(p);
                }
        }
        return result;
    }
    // Windows LoadImage rejects some valid BITMAPV5HEADER assets with alpha masks.
    // Decode the PC game's 32-bit BI_BITFIELDS files directly, preserving alpha.
    {
        std::ifstream input(path, std::ios::binary);
        BITMAPFILEHEADER fh{};
        DWORD headerSize = 0;
        input.read(reinterpret_cast<char*>(&fh), sizeof(fh));
        input.read(reinterpret_cast<char*>(&headerSize), 4);
        if (input && fh.bfType == 0x4d42 && headerSize >= 40 && headerSize <= 124) {
            std::vector<unsigned char> header(headerSize);
            memcpy(header.data(), &headerSize, 4);
            input.read(reinterpret_cast<char*>(header.data() + 4), headerSize - 4);
            BITMAPINFOHEADER info{};
            memcpy(&info, header.data(), sizeof(info));
            if (input && info.biBitCount == 24 && info.biCompression == BI_RGB) {
                int width = info.biWidth, height = std::abs(info.biHeight);
                if (width <= 0 || width > 16384 || height <= 0 || height > 16384 ||
                    size_t(width) * height > 32 * 1024 * 1024)
                    throw std::runtime_error("Invalid BMP dimensions: " + filename);
                Bitmap result{width, height, std::vector<unsigned char>(size_t(width) * height * 4)};
                std::vector<unsigned char> row((width * 3 + 3) & ~3);
                input.seekg(fh.bfOffBits);
                for (int y = 0; y < height; ++y) {
                    if (!input.read(reinterpret_cast<char*>(row.data()), row.size()))
                        throw std::runtime_error("Truncated BMP pixels: " + filename);
                    int destY = info.biHeight > 0 ? height - 1 - y : y;
                    for (int x = 0; x < width; ++x) {
                        auto* pixel = &result.rgba[(size_t(destY) * width + x) * 4];
                        pixel[0] = row[x * 3 + 2];
                        pixel[1] = row[x * 3 + 1];
                        pixel[2] = row[x * 3];
                        pixel[3] = 255;
                    }
                }
                return result;
            }
            // 32-bit BI_RGB files exported from image editors often carry real alpha
            // in the fourth byte (e.g. foliage cut-outs). LoadImage drops it, so
            // decode directly and keep alpha unless the channel is entirely unused.
            if (input && info.biBitCount == 32 && info.biCompression == BI_RGB) {
                int width = info.biWidth, height = std::abs(info.biHeight);
                if (width <= 0 || width > 16384 || height <= 0 || height > 16384 ||
                    size_t(width) * height > 32 * 1024 * 1024)
                    throw std::runtime_error("Invalid BMP dimensions: " + filename);
                Bitmap result{width, height, std::vector<unsigned char>(size_t(width) * height * 4)};
                std::vector<unsigned char> row(size_t(width) * 4);
                input.seekg(fh.bfOffBits);
                bool anyAlpha = false, partialAlpha = false;
                for (int y = 0; y < height; ++y) {
                    if (!input.read(reinterpret_cast<char*>(row.data()), row.size()))
                        throw std::runtime_error("Truncated BMP pixels: " + filename);
                    int destY = info.biHeight > 0 ? height - 1 - y : y;
                    for (int x = 0; x < width; ++x) {
                        auto* pixel = &result.rgba[(size_t(destY) * width + x) * 4];
                        pixel[0] = row[x * 4 + 2];
                        pixel[1] = row[x * 4 + 1];
                        pixel[2] = row[x * 4];
                        pixel[3] = row[x * 4 + 3];
                        anyAlpha |= pixel[3] != 0;
                        partialAlpha |= pixel[3] != 255;
                    }
                }
                result.explicitAlpha = anyAlpha && partialAlpha;
                if (!result.explicitAlpha)
                    for (size_t i = 3; i < result.rgba.size(); i += 4)
                        result.rgba[i] = 255;
                return result;
            }
            if (input && headerSize >= 56 && info.biBitCount == 32 && info.biCompression == BI_BITFIELDS) {
                int width = info.biWidth, height = std::abs(info.biHeight);
                if (width <= 0 || width > 16384 || height <= 0 || height > 16384 ||
                    size_t(width) * height > 32 * 1024 * 1024)
                    throw std::runtime_error("Invalid BMP dimensions: " + filename);
                DWORD masks[4]{};
                memcpy(masks, header.data() + 40, 16);
                Bitmap result{width, height, std::vector<unsigned char>(size_t(width) * height * 4)};
                result.explicitAlpha = masks[3] != 0;
                input.seekg(fh.bfOffBits);
                std::vector<DWORD> row(width);
                for (int y = 0; y < height; ++y) {
                    if (!input.read(reinterpret_cast<char*>(row.data()), width * 4))
                        throw std::runtime_error("Truncated BMP pixels: " + filename);
                    int destY = info.biHeight > 0 ? height - 1 - y : y;
                    for (int x = 0; x < width; ++x)
                        for (int ch = 0; ch < 4; ++ch) {
                            DWORD mask = masks[ch];
                            unsigned shift = 0;
                            while (mask && !(mask & 1)) {
                                mask >>= 1;
                                ++shift;
                            }
                            result.rgba[(size_t(destY) * width + x) * 4 + ch] =
                                mask ? static_cast<unsigned char>(
                                           (static_cast<unsigned long long>((row[x] >> shift) & mask) * 255) /
                                           mask)
                                     : 255;
                        }
                }
                return result;
            }
        }
    }
    HBITMAP bitmap = static_cast<HBITMAP>(
        LoadImageA(nullptr, path, IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE | LR_CREATEDIBSECTION));
    if (!bitmap) {
        // Custom PC tracks also ship PNG/JPEG data under .bmp filenames.
        // WIC detects the actual file format and preserves source alpha.
        HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        struct ComScope {
            HRESULT result;
            ~ComScope() {
                if (SUCCEEDED(result))
                    CoUninitialize();
            }
        } scope{init};
        Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
        Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
        Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
        Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
        wchar_t wide[MAX_PATH]{};
        MultiByteToWideChar(CP_ACP, 0, path, -1, wide, MAX_PATH);
        UINT w = 0, h = 0;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_PPV_ARGS(&factory))) ||
            FAILED(factory->CreateDecoderFromFilename(wide, nullptr, GENERIC_READ,
                                                      WICDecodeMetadataCacheOnLoad, &decoder)) ||
            FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&w, &h)) || !w || !h || w > 16384 ||
            h > 16384 || size_t(w) * h > 32 * 1024 * 1024 ||
            FAILED(factory->CreateFormatConverter(&converter)) ||
            FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
                                         nullptr, 0, WICBitmapPaletteTypeCustom)))
            throw std::runtime_error(std::string("Cannot decode texture: ") + path);
        Bitmap result{int(w), int(h), std::vector<unsigned char>(size_t(w) * h * 4)};
        WICPixelFormatGUID format{};
        Microsoft::WRL::ComPtr<IWICComponentInfo> component;
        Microsoft::WRL::ComPtr<IWICPixelFormatInfo2> pixelInfo;
        BOOL transparent = FALSE;
        if (SUCCEEDED(frame->GetPixelFormat(&format)) &&
            SUCCEEDED(factory->CreateComponentInfo(format, &component)) &&
            SUCCEEDED(component.As(&pixelInfo)) && SUCCEEDED(pixelInfo->SupportsTransparency(&transparent)))
            result.explicitAlpha = transparent != FALSE;
        if (FAILED(converter->CopyPixels(nullptr, w * 4, UINT(result.rgba.size()), result.rgba.data())))
            throw std::runtime_error(std::string("Cannot read texture pixels: ") + path);
        // Indexed PNG transparency belongs to the palette, not the indexed pixel
        // format. Preserve tRNS alpha before considering the legacy black key.
        Microsoft::WRL::ComPtr<IWICPalette> palette;
        if (SUCCEEDED(factory->CreatePalette(&palette)) && SUCCEEDED(frame->CopyPalette(palette.Get()))) {
            BOOL paletteAlpha = FALSE;
            if (SUCCEEDED(palette->HasAlpha(&paletteAlpha)) && paletteAlpha)
                result.explicitAlpha = true;
        }
        return result;
    }
    BITMAP desc{};
    GetObject(bitmap, sizeof(desc), &desc);
    Bitmap result{desc.bmWidth, desc.bmHeight, {}};
    result.rgba.resize(size_t(result.width) * result.height * 4);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = result.width;
    info.bmiHeader.biHeight = -result.height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    HDC dc = CreateCompatibleDC(nullptr);
    int lines = GetDIBits(dc, bitmap, 0, result.height, result.rgba.data(), &info, DIB_RGB_COLORS);
    DeleteDC(dc);
    DeleteObject(bitmap);
    if (lines != result.height)
        throw std::runtime_error("UI bitmap decode failed");
    for (size_t i = 0; i < result.rgba.size(); i += 4) {
        std::swap(result.rgba[i], result.rgba[i + 2]);
        result.rgba[i + 3] = 255;
    }
    return result;
}
} // namespace
namespace {
struct TextureSource {
    std::string source, mask, resolvedSource, resolvedMask;
    bool linear, key, smoothAlpha;
    unsigned maxDimension;
};
std::map<FrTexture*, TextureSource> textureSources;
void forgetTexture(FrTexture* texture) {
    textureSources.erase(texture);
}
FrTexture* decodeTexture(const TextureSource& info) {
    auto color = load(info.source.c_str());
    const bool placeholder = !std::filesystem::is_regular_file(FrResolveAsset(info.source.c_str()));
    if (placeholder) color.explicitAlpha = true;
    if (!placeholder && !info.mask.empty() && std::filesystem::is_regular_file(FrResolveAsset(info.mask.c_str()))) {
        auto alpha = load(info.mask.c_str());
        if (color.width == alpha.width && color.height == alpha.height) {
            for (size_t i = 0; i < color.rgba.size(); i += 4)
                color.rgba[i + 3] = alpha.rgba[i];
        } else {
            // HD restorations retain the original mask and silhouette. Sample
            // it at texel centres rather than stretching its edge coordinates.
            for (int y = 0; y < color.height; ++y)
                for (int x = 0; x < color.width; ++x) {
                    const float sx = (x + .5f) * alpha.width / color.width - .5f,
                                sy = (y + .5f) * alpha.height / color.height - .5f;
                    const int ix = int(floorf(sx)), iy = int(floorf(sy));
                    const float fx = sx - ix, fy = sy - iy;
                    auto sample = [&](int px, int py) {
                        px = px < 0 ? 0 : px >= alpha.width ? alpha.width - 1 : px;
                        py = py < 0 ? 0 : py >= alpha.height ? alpha.height - 1 : py;
                        return float(alpha.rgba[(size_t(py) * alpha.width + px) * 4]);
                    };
                    const float a = sample(ix, iy) * (1 - fx) + sample(ix + 1, iy) * fx;
                    const float b = sample(ix, iy + 1) * (1 - fx) + sample(ix + 1, iy + 1) * fx;
                    color.rgba[(size_t(y) * color.width + x) * 4 + 3] =
                        static_cast<unsigned char>(a * (1 - fy) + b * fy + .5f);
                }
        }
    }
    // Native alpha takes precedence over legacy black colour-keying (including opaque black tyres).
    if (info.key && info.mask.empty() && !color.explicitAlpha)
        for (size_t i = 0; i < color.rgba.size(); i += 4)
            if (!(color.rgba[i] | color.rgba[i + 1] | color.rgba[i + 2]))
                color.rgba[i + 3] = 0;
    if (info.maxDimension && unsigned(std::max(color.width, color.height)) > info.maxDimension) {
        const double scale = double(info.maxDimension) / std::max(color.width, color.height);
        const int w = std::max(1, int(color.width * scale)), h = std::max(1, int(color.height * scale));
        std::vector<unsigned char> pixels(size_t(w) * h * 4);
        // Average each source area to keep tiny box lettering stable at a distance.
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const int x0 = x * color.width / w, x1 = (x + 1) * color.width / w;
                const int y0 = y * color.height / h, y1 = (y + 1) * color.height / h;
                unsigned long long sum[4]{};
                for (int sy = y0; sy < y1; ++sy)
                    for (int sx = x0; sx < x1; ++sx)
                        for (int c = 0; c < 4; ++c)
                            sum[c] += color.rgba[(size_t(sy) * color.width + sx) * 4 + c];
                for (int c = 0; c < 4; ++c)
                    pixels[(size_t(y) * w + x) * 4 + c] =
                        static_cast<unsigned char>(sum[c] / (size_t(x1 - x0) * (y1 - y0)));
            }
        color.width = w;
        color.height = h;
        color.rgba = std::move(pixels);
    }
    return FrCreateTexture(color.width, color.height, color.rgba.data(), info.linear, info.smoothAlpha);
}
} // namespace
namespace {
std::vector<Bitmap> finishDigits(const Bitmap& atlas) {
    if (atlas.width != 1254 || atlas.height != 1254 || !atlas.explicitAlpha)
        return {};
    constexpr int bounds[10][4] = {
        {0, 649, 156, 907}, {174, 651, 310, 906}, {305, 649, 467, 906},
        {464, 649, 625, 907}, {618, 651, 784, 906}, {778, 652, 940, 907},
        {935, 649, 1089, 907}, {1092, 651, 1250, 906},
        {0, 963, 153, 1223}, {153, 962, 309, 1223}};
    std::vector<Bitmap> result;
    for (const auto& rect : bounds) {
        const int w = rect[2] - rect[0], h = rect[3] - rect[1];
        auto pixel = [&](int x, int y) {
            return &atlas.rgba[4 * (size_t(y + rect[1]) * atlas.width + x + rect[0])];
        };
        // The rectangles overlap neighbouring silhouettes. Keep only the main
        // opaque component, not every pixel within a rectangular UV crop.
        std::vector<unsigned char> seen(w * h), core(w * h);
        std::vector<int> largest;
        for (int start = 0; start < w * h; ++start) {
            if (seen[start] || pixel(start % w, start / w)[3] < 128)
                continue;
            std::vector<int> component{start};
            seen[start] = 1;
            for (size_t i = 0; i < component.size(); ++i) {
                const int x = component[i] % w, y = component[i] / w;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = x + dx, ny = y + dy;
                        if (nx < 0 || nx >= w || ny < 0 || ny >= h)
                            continue;
                        const int n = ny * w + nx;
                        if (!seen[n] && pixel(nx, ny)[3] >= 128) {
                            seen[n] = 1;
                            component.push_back(n);
                        }
                    }
            }
            if (component.size() > largest.size())
                largest = std::move(component);
        }
        if (largest.empty())
            throw std::runtime_error("Missing finish digit silhouette");
        for (int n : largest)
            core[n] = 1;
        constexpr int pad = 4;
        Bitmap digit{w + pad * 2, h + pad * 2,
                     std::vector<unsigned char>(size_t(w + pad * 2) * (h + pad * 2) * 4), true};
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                bool keep = core[y * w + x] != 0;
                // Retain the one-pixel antialiased fringe of THIS silhouette.
                // Unrelated opaque fragments and low-alpha atlas noise stay out.
                if (!keep && pixel(x, y)[3] < 128)
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx)
                            if (x + dx >= 0 && x + dx < w && y + dy >= 0 && y + dy < h &&
                                core[(y + dy) * w + x + dx])
                                keep = true;
                if (keep)
                    memcpy(&digit.rgba[4 * (size_t(y + pad) * digit.width + x + pad)], pixel(x, y), 4);
            }
        result.push_back(std::move(digit));
    }
    return result;
}
} // namespace

std::vector<FrTexture*> FrLoadFinishDigits(const char* source) {
    std::vector<FrTexture*> textures;
    for (const auto& digit : finishDigits(load(source)))
        textures.push_back(FrCreateTexture(digit.width, digit.height, digit.rgba.data(), false, true));
    return textures;
}

void FrTestFinishDigits() {
    const auto digits = finishDigits(load("gfx/fr_font.bmp"));
    if (digits.size() != 10)
        throw std::runtime_error("Expected ten isolated finish digits");
    for (const auto& digit : digits) {
        unsigned opaque = 0;
        for (int y = 0; y < digit.height; ++y)
            for (int x = 0; x < digit.width; ++x) {
                const auto a = digit.rgba[4 * (size_t(y) * digit.width + x) + 3];
                if ((x < 4 || y < 4 || x >= digit.width - 4 || y >= digit.height - 4) && a)
                    throw std::runtime_error("Finish digit padding is not transparent");
                opaque += a >= 128;
            }
        if (opaque < 20000)
            throw std::runtime_error("Finish digit silhouette was clipped");
        std::vector<unsigned char> visited(size_t(digit.width) * digit.height);
        std::vector<int> connected;
        for (size_t n = 0; n < visited.size(); ++n)
            if (digit.rgba[n * 4 + 3] >= 128) {
                connected.push_back(int(n));
                visited[n] = 1;
                break;
            }
        for (size_t i = 0; i < connected.size(); ++i) {
            const int x = connected[i] % digit.width, y = connected[i] / digit.width;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    if (x + dx < 0 || x + dx >= digit.width || y + dy < 0 || y + dy >= digit.height)
                        continue;
                    const int n = (y + dy) * digit.width + x + dx;
                    if (!visited[n] && digit.rgba[n * 4 + 3] >= 128) {
                        visited[n] = 1;
                        connected.push_back(n);
                    }
                }
        }
        if (connected.size() != opaque)
            throw std::runtime_error("Foreign pixel fragment remains in a finish digit");
    }
    puts("PASS all ten finish digits: full silhouettes and transparent padding");
}

FrPreviewPixels FrDecodePreviewTexture(const char* resolvedPath) {
    auto bitmap = load(resolvedPath, false);
    if (!bitmap.explicitAlpha)
        for (size_t i = 0; i < bitmap.rgba.size(); i += 4)
            if (!(bitmap.rgba[i] | bitmap.rgba[i + 1] | bitmap.rgba[i + 2]))
                bitmap.rgba[i + 3] = 0;
    // Bound the GPU upload for a small menu preview, even with 8K skin packs.
    const float scale = std::min(1.f, 1024.f / std::max(bitmap.width, bitmap.height));
    FrPreviewPixels out;
    out.width = std::max(1u, unsigned(bitmap.width * scale));
    out.height = std::max(1u, unsigned(bitmap.height * scale));
    if (out.width == unsigned(bitmap.width) && out.height == unsigned(bitmap.height)) {
        out.rgba = std::move(bitmap.rgba);
    } else {
        out.rgba.resize(size_t(out.width) * out.height * 4);
        for (unsigned y = 0; y < out.height; ++y)
            for (unsigned x = 0; x < out.width; ++x) {
                const unsigned sx = unsigned(size_t(x) * bitmap.width / out.width);
                const unsigned sy = unsigned(size_t(y) * bitmap.height / out.height);
                memcpy(&out.rgba[(size_t(y) * out.width + x) * 4],
                       &bitmap.rgba[(size_t(sy) * bitmap.width + sx) * 4], 4);
            }
    }
    return out;
}
FrTexture* FrLoadBitmapTexture(const char* source, const char* mask, bool linearCoordinates, bool blackKey,
                               bool smoothAlpha, unsigned maxDimension) {
    TextureSource info{source,
                       mask ? mask : "",
                       FrResolveAsset(source),
                       mask ? FrResolveAsset(mask) : "",
                       linearCoordinates,
                       blackKey,
                       smoothAlpha, maxDimension};
    auto* texture = decodeTexture(info);
    textureSources.emplace(texture, std::move(info));
    texture->onDestroy = forgetTexture;
    return texture;
}
void FrRefreshAssetTextures() {
    // Scope changes happen between frames. Keep the pointer stable for fonts,
    // UI and other long-lived owners; Vulkan retains in-flight texture storage.
    for (auto& entry : textureSources) {
        auto& info = entry.second;
        const auto source = FrResolveAsset(info.source.c_str()),
                   mask = info.mask.empty() ? "" : FrResolveAsset(info.mask.c_str());
        if (source == info.resolvedSource && mask == info.resolvedMask)
            continue;
        auto* next = decodeTexture(info);
        auto* texture = entry.first;
        texture->id = next->id;
        texture->width = next->width;
        texture->height = next->height;
        next->Release();
        info.resolvedSource = source;
        info.resolvedMask = mask;
    }
}
FrTexture* FrLoadLogoTiles(const char* prefix) {
    Bitmap tiles[3];
    for (int i = 0; i < 3; ++i) {
        std::string path = std::string(prefix) + char('a' + i) + ".bmp";
        tiles[i] = load(path.c_str());
    }
    const int w = tiles[0].width, h = tiles[0].height;
    std::vector<unsigned char> pixels(size_t(w) * 3 * h * 4);
    for (int i = 0; i < 3; ++i) {
        if (tiles[i].width != w || tiles[i].height != h)
            throw std::runtime_error("Logo tile dimensions differ");
        for (int y = 0; y < h; ++y)
            memcpy(pixels.data() + (size_t(y) * w * 3 + i * w) * 4, tiles[i].rgba.data() + size_t(y) * w * 4,
                   size_t(w) * 4);
    }
    return FrCreateTexture(w * 3, h, pixels.data(), false);
}

void FrTestPaletteTransparency() {
    const auto bitmap = load("levels/frontendh4/frontendh4g.bmp");
    bool fractionalBlack = false;
    for (size_t i = 0; i < bitmap.rgba.size(); i += 4)
        if (!(bitmap.rgba[i] | bitmap.rgba[i + 1] | bitmap.rgba[i + 2]) && bitmap.rgba[i + 3] > 0 &&
            bitmap.rgba[i + 3] < 255)
            fractionalBlack = true;
    if (!bitmap.explicitAlpha || !fractionalBlack)
        throw std::runtime_error("Paletted shadow PNG lost its native transparency");
}
