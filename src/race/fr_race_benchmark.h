#pragma once
// Explicit test-only launch of normalized, validated reference benchmark events.
void FrBenchmarkReplayConfigure(const char* path);
bool FrBenchmarkReplayActive();
bool FrBenchmarkReplayPrepare();
void FrBenchmarkReplayInstall();
bool FrBenchmarkReplayFrame();
bool FrBenchmarkReplayCompleted();
void FrBenchmarkReplayRecordEvent(unsigned long stamp, unsigned long kind);
