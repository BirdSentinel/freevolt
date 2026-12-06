#pragma once
#pragma push_macro("bool")
#undef bool
void FrDrawCarPicture(long car, float x, float y, float width, float height, bool framed = true);
void FrDrawCarPreview(long car, float slideY = 0, bool interactive = true);
void FrDrawCarPreviewPanel(long car, float x, float y, float width, float height, bool interactive);
// Returns a clicked car, -2/-3 for skin arrows, or -1 for no action.
long FrDrawCarCarousel(const long* cars, int count, long selected, float y, bool interactive, bool skinMode,
                       long& confirmed);
void FrResetCarPreview();
void FrCarPreviewTestAction(const char* action);
long FrCarSelectorSkinMode();
#pragma pop_macro("bool")

void FrSwapLocalCarPreview(int player);
void FrRotateLocalCarPreview(int player);
void FrCheckLocalCarPreview(int player, long car, int skin);

long FrLocalCarSelectorActive();

void FrSetLocalCarouselWidth(float width);

void FrSetLocalCarouselViewport(float x, float y, float w, float h, float rx, float ry, float rw, float rh);
