#pragma once
class FrMenuHeader;
void FrLoadMenuHints();
void FrDrawMenuHints(FrMenuHeader* menu, long animatePause = 0);
void FrFreeMenuHints();

float FrDrawPhotoHints();

void FrDrawReplayBinding(int action, float x, float y);

void FrDrawEditorHints(int mode, bool hasVariants = false, bool hasAlternate = false);
