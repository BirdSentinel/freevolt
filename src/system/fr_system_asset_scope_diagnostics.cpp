#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>
#include "system/fr_system_asset_scope.h"
#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"
#include "sound/fr_sound_audio.h"
#include "system/fr_system_engine_headers.h"
#undef bool
void FrTestAssetScope(fr::VulkanRenderer& renderer) {
    namespace fs = std::filesystem;
    const fs::path root = "build/asset-scope-fixture";
    const auto a = root / "a", b = root / "b";
    fs::create_directories(a / "custom/reversed");
    fs::create_directories(b / "custom");
    auto copy = [](const fs::path& src, const fs::path& dst) {
        fs::copy_file(src, dst, fs::copy_options::overwrite_existing);
    };
    copy("gfx/fxpage2.bmp", a / "custom/fxpage1.bmp");
    copy("gfx/fxpage3.bmp", a / "custom/reversed/fxpage1.bmp");
    copy("models/ball.m", a / "custom/barrel.m");
    copy("wavs/countdown.wav", a / "custom/countdown.wav");
    // A distinct rate proves that the common sound bank is reloaded, not just
    // that the path lookup succeeds. The audio device remains muted throughout.
    {
        std::fstream f(a / "custom/countdown.wav", std::ios::binary | std::ios::in | std::ios::out);
        unsigned rate = 12345;
        f.seekp(24);
        f.write(reinterpret_cast<char*>(&rate), 4);
    }
    auto require = [](bool ok, const char* message) {
        if (!ok)
            throw std::runtime_error(message);
    };
    auto pixels = [&](FrTexture* texture) {
        std::vector<fr::VulkanVertex> v = {
            {0, 0, .5f, 1, 0xffffffff, 0, 0},     {640, 0, .5f, 1, 0xffffffff, 1, 0},
            {640, 480, .5f, 1, 0xffffffff, 1, 1}, {0, 0, .5f, 1, 0xffffffff, 0, 0},
            {640, 480, .5f, 1, 0xffffffff, 1, 1}, {0, 480, .5f, 1, 0xffffffff, 0, 1}};
        fr::VulkanBatch batch{};
        batch.count = 6;
        batch.texture = texture->id;
        renderer.render(v, {batch});
        return renderer.readback();
    };
    FrClearAssetScope();
    auto* switched=FrLoadBitmapTexture("gfx/fxpage2.bmp",nullptr,false);
    require(switched->width==1024,"Upscaled gfx texture was not loaded from Assets");
    const auto hdPixels=pixels(switched);
    copy("gfx/fxpage3.bmp",a / "custom/fxpage2.bmp");
    copy("gfx/fxpage1.bmp",a / "custom/reversed/fxpage2.bmp");
    {
        FrSetAssetScope(a.string().c_str(),0); FrRefreshAssetTextures();
        require(FrResolveAsset("gfx/fxpage2.bmp")== (a / "custom/fxpage2.bmp").generic_string(),"Track override lost to upscaled textures");
        const auto normal=pixels(switched);
        FrSetAssetScope(a.string().c_str(),1); FrRefreshAssetTextures();
        require(FrResolveAsset("gfx/fxpage2.bmp")== (a / "custom/reversed/fxpage2.bmp").generic_string() && pixels(switched)!=normal,"Reversed track override failed");
    }
    FrClearAssetScope(); FrRefreshAssetTextures();
    require(switched->width==1024 && pixels(switched)==hdPixels,"HD texture was not restored after leaving the track");
    switched->Release();
    puts("PASS always-on HD textures, track/reversed priority and HD restoration");
    auto* texture = FrLoadBitmapTexture("gfx/fxpage1.bmp", nullptr, false);
    const auto original = pixels(texture);
    const auto originalRate = g_DesktopAudio->effectRate(7);
    MODEL baseline{};
    LoadModel("models/barrel.m", &baseline, 0, 1, 0, 100);
    const auto vertices = baseline.VertNum;
    FreeModel(&baseline, 1);
    for (int pass = 0; pass < 3; ++pass) {
        FrSetAssetScope(a.string().c_str(), 0);
        FrRefreshAssetTextures();
        g_DesktopAudio->loadLevelEffects("");
        require(pixels(texture) != original, "Custom texture did not replace the existing GPU texture");
        require(g_DesktopAudio->effectRate(7) == 12345, "Common sound override not loaded");
        require(FrResolveAsset("D:\\gfx\\FXPAGE1.BMP") == (a / "custom/fxpage1.bmp").generic_string(),
                "Case-insensitive custom lookup failed");
        require(FrResolveAsset("build/test-profile/countdown.wav") == "build/test-profile/countdown.wav",
                "Custom lookup intercepted saves");
        MODEL model{};
        LoadModel("models/barrel.m", &model, 0, 1, 0, 100);
        require(model.VertNum != vertices, "Model override bypassed by PC reader");
        FreeModel(&model, 1);
        const auto forward = pixels(texture);
        FrSetAssetScope(a.string().c_str(), 1);
        FrRefreshAssetTextures();
        require(pixels(texture) != forward, "Reverse custom asset did not take priority");
        require(FrResolveAsset("models/barrel.m") == (a / "custom/barrel.m").generic_string(),
                "Reverse fallback missing");
        FrSetAssetScope(b.string().c_str(), 0);
        FrRefreshAssetTextures();
        g_DesktopAudio->loadLevelEffects("");
        require(pixels(texture) == original, "Previous track texture leaked into next track");
        require(g_DesktopAudio->effectRate(7) == originalRate, "Previous track sound leaked into next track");
        LoadModel("models/barrel.m", &model, 0, 1, 0, 100);
        require(model.VertNum == vertices, "Model override leaked");
        FreeModel(&model, 1);
    }
    FrSetAssetScope(a.string().c_str(), 0);
    FrRefreshAssetTextures();
    FrClearAssetScope();
    FrRefreshAssetTextures();
    g_DesktopAudio->loadLevelEffects("");
    require(pixels(texture) == original, "Frontend asset restoration failed");
    texture->Release();
    puts("PASS custom assets: texture pixels, model geometry, common audio, reverse priority, fallback, "
         "three track switches and frontend restore");
}

void FrTestMissingAssets() {
    MODEL expected{}, missing[3]{};
    LoadModel("models/error.mdl", &expected, 0, 1, 0, 100);
    const long count = LoadModel("models/__missing_asset_test__.m", missing, 0, 3, 0, 100);
    if (count != 1 || !expected.VertNum || missing[0].VertNum != expected.VertNum ||
        missing[0].PolyNum != expected.PolyNum || missing[1].AllocPtr || missing[2].AllocPtr)
        throw std::runtime_error("Missing model did not use the placeholder safely across LODs");
    FreeModel(&expected, 1); FreeModel(missing, 3);
    auto* texture = FrLoadBitmapTexture("gfx/__missing_asset_test__.bmp", nullptr, false);
    auto* reference = FrLoadBitmapTexture("gfx/error.bmp", nullptr, false);
    if (texture->width != reference->width || texture->height != reference->height)
        throw std::runtime_error("Missing texture did not use error.bmp");
    texture->Release(); reference->Release();
    const auto sound = g_DesktopAudio->loadCustomEffect("wavs/__missing_asset_test__.wav", 0);
    if (g_DesktopAudio->playEffect(sound, false, 1, 0))
        throw std::runtime_error("Missing sound was not skipped");
    puts("PASS missing model/texture placeholders and silent missing sound");
}
