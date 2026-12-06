#pragma once
// Desktop replay archive and transport. Playback never runs live race logic.
bool FrReplayPlaying();
bool FrReplaySimulatingEffects();
bool FrReplayResultsOpen();
float FrReplayResultsOffset();
bool FrReplayPrepareLaunch();
bool FrReplayFinishLaunch();
void FrReplayViewCurrent();
void FrReplayRaceLoaded();
void FrReplayUnload();
void FrReplayRecordFrame();
void FrReplayUpdate();
void FrReplayDraw();
bool FrReplayHudHidden();
bool FrReplayCanSave();
bool FrReplayRecordingAllowed();
void FrReplaySavePrompt();
void FrReplayOpenBrowser();
void FrReplayOpenResults(void (*continueRace)() = nullptr);
void FrReplaySound(unsigned effect, long frequency, long volume, float x, float y, float z, int owner, int spatial);
float FrReplayStarAge(int slot, long id, float velocity[3]);
bool FrReplayStunt();
unsigned long FrReplayVisualTime();
void FrReplayTestAction(const char* action);
