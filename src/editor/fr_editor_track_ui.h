#pragma once
class FrMenuHeader;
void FrOpenTrackEditor(FrMenuHeader* header);
long FrTrackEditorVisible();
long FrTrackEditorActive();
int FrTrackEditorTransition();
void FrFinishTrackEditorTransition();
void FrDrawTrackEditorScene();
void FrReleaseTrackEditorResources();
long FrTrackEditorTextActive();
void FrTrackEditorChar(unsigned c);
void FrTrackEditorKey(int key, int modifiers);
long FrTrackEditorAdjusting();

long FrTrackEditorCameraActive();
void FrTrackEditorMouse(float dx, float dy, float wheel, unsigned buttonsHeld);

void FrTrackEditorTestAction(const char* action);

long FrTrackEditorTestDriving();
void FrTrackEditorReturnFromDrive();
void FrTrackEditorCleanupDrive();
