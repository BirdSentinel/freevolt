#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"
#include <stdexcept>
#include <algorithm>
#include <utility>
#include "system/fr_system_engine_headers.h"
void FrTestFades(fr::VulkanRenderer& renderer) {
    const auto savedStep = TimeStep;
    TimeStep = 1.f / 60;
    auto frame = [&]() {
        FrBeginGraphics(renderer);
        FrSetBackgroundColor(0xffffff);
        DrawFadeShit();
        FrFlushGraphics();
        return int(renderer.readback()[(240 * 640 + 320) * 4]);
    };
    SetFadeEffect(FADE_DOWN);
    int previous = 255;
    for (int i = 0; i < 23; ++i) {
        int value = frame();
        if (value > previous)
            throw std::runtime_error("Fade-out brightened or flashed at completion");
        previous = value;
    }
    if (previous != 0 || GetFadeEffect() != FADE_DOWN_DONE)
        throw std::runtime_error("Fade-out did not hold black");
    SetFadeEffect(FADE_UP);
    previous = 0;
    for (int i = 0; i < 23; ++i) {
        int value = frame();
        if (value < previous)
            throw std::runtime_error("Fade-in darkened");
        previous = value;
    }
    if (previous != 255 || GetFadeEffect() != FADE_UP_DONE)
        throw std::runtime_error("Fade-in did not finish");
    SetFadeEffect(FADE_DOWN_STAY);
    for (int i = 0; i < 30; ++i)
        previous = frame();
    if (previous != 0 || GetFadeEffect() != FADE_DOWN_STAY)
        throw std::runtime_error("Reposition fade did not stay black");
    SetFadeEffect(FADE_UP);
    for (int i = 0; i < 23; ++i)
        previous = frame();
    if (previous != 255)
        throw std::runtime_error("Reposition fade-in failed");
    int minBlue = 255, maxBlue = 0;
    for (int i = 1; i <= 30; ++i) {
        GlobalPickupFlash = float(i) / 60;
        FrBeginGraphics(renderer);
        FrSetBackgroundColor(0x203040);
        RenderGlobalPickupFlash();
        FrFlushGraphics();
        auto pixels = renderer.readback();
        const auto n = (240 * 640 + 320) * 4;
        if (pixels[n] != 32 || pixels[n + 1] != 48 || pixels[n + 2] < 64)
            throw std::runtime_error("Star flash must add only blue");
        minBlue = (std::min)(minBlue, int(pixels[n + 2]));
        maxBlue = (std::max)(maxBlue, int(pixels[n + 2]));
    }
    if (maxBlue - minBlue < 100)
        throw std::runtime_error("Star flash did not oscillate");
    GlobalPickupFlash = 0;
    // Check every pixel, including the edges, at native and scaled sizes.
    // A centre-only check misses the legacy half-pixel gap at the top/left.
    const auto savedWidth = renderer.width(), savedHeight = renderer.height();
    for (const auto& size : {std::pair<unsigned, unsigned>{640, 480}, {970, 610}, {1920, 1080}, {601, 801}}) {
        renderer.resize(size.first, size.second);
        FrSetDisplayAspect(float(size.first) / size.second);
        for (int ui = 0; ui < 2; ++ui) {
            FrSetUiRendering(ui);
            for (int alpha : {128, 255}) {
                SetFadeEffect(FADE_DOWN_STAY);
                extern REAL FadeTime;
                FadeTime = 1.f - float(alpha) / 255.f;
                TimeStep = 0;
                FrBeginGraphics(renderer);
                FrSetBackgroundColor(0xffffff);
                DrawFadeShit();
                FrFlushGraphics();
                auto pixels = renderer.readback();
                const auto centre = (size_t(size.second / 2) * size.first + size.first / 2) * 4;
                for (size_t p = 0; p < pixels.size(); p += 4)
                    for (int channel = 0; channel < 3; ++channel)
                        if (pixels[p + channel] != pixels[centre + channel])
                            throw std::runtime_error("Fade does not uniformly cover the entire viewport");
                if (alpha == 255 && pixels[centre] != 0)
                    throw std::runtime_error("Full fade is not black");
            }
        }
    }
    renderer.resize(savedWidth, savedHeight);
    FrSetDisplayAspect(float(savedWidth) / savedHeight);
    FrSetUiRendering(1);
    SetFadeEffect(FADE_UP_DONE);
    TimeStep = savedStep;
    printf("PASS original fades and oscillating blue global-pickup GPU pixels\n");
}
