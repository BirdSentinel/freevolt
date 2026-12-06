#pragma once
// Main-thread error logging; one notification per batch after loading/drawing.
void FrReportContentError(const char* context, const char* detail);
void FrShowPendingContentError();
