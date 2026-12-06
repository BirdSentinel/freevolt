#include "system/fr_system_debug_window.h"
#include <windows.h>
#include <dbghelp.h>
#include <cstdio>
static LONG CALLBACK capture(EXCEPTION_POINTERS* error) {
    if (error->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION &&
        error->ExceptionRecord->ExceptionCode != EXCEPTION_INT_DIVIDE_BY_ZERO)
        return EXCEPTION_CONTINUE_SEARCH;
    fprintf(stderr, "[ERROR] Exception %08lx at %p. Crash report: %s\n",
            error->ExceptionRecord->ExceptionCode, error->ExceptionRecord->ExceptionAddress,
            FrDebugCrashLogPath());
    FILE* f = nullptr;
    fopen_s(&f, FrDebugCrashLogPath(), "w");
    if (!f)
        return EXCEPTION_CONTINUE_SEARCH;
    HANDLE process = GetCurrentProcess();
    SymInitialize(process, nullptr, TRUE);
    fprintf(f, "Exception %08lx at %p\n", error->ExceptionRecord->ExceptionCode,
            error->ExceptionRecord->ExceptionAddress);
    CONTEXT ctx = *error->ContextRecord;
    STACKFRAME64 frame{};
#ifdef _WIN64
    constexpr DWORD machine = IMAGE_FILE_MACHINE_AMD64;
    frame.AddrPC.Offset = ctx.Rip;
    frame.AddrFrame.Offset = ctx.Rbp;
    frame.AddrStack.Offset = ctx.Rsp;
#else
    constexpr DWORD machine = IMAGE_FILE_MACHINE_I386;
    frame.AddrPC.Offset = ctx.Eip;
    frame.AddrFrame.Offset = ctx.Ebp;
    frame.AddrStack.Offset = ctx.Esp;
#endif
    frame.AddrPC.Mode = frame.AddrFrame.Mode = frame.AddrStack.Mode = AddrModeFlat;
    for (int i = 0; i < 40 && StackWalk64(machine, process, GetCurrentThread(), &frame, &ctx,
                                          nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr);
         ++i) {
        char storage[sizeof(SYMBOL_INFO) + 512]{};
        auto* info = reinterpret_cast<SYMBOL_INFO*>(storage);
        info->SizeOfStruct = sizeof(SYMBOL_INFO);
        info->MaxNameLen = 511;
        DWORD64 offset = 0;
        IMAGEHLP_LINE64 line{};
        line.SizeOfStruct = sizeof(line);
        DWORD displacement = 0;
        if (SymFromAddr(process, frame.AddrPC.Offset, &offset, info))
            fprintf(f, "%s + %llu", info->Name, offset);
        else
            fprintf(f, "%llx", frame.AddrPC.Offset);
        if (SymGetLineFromAddr64(process, frame.AddrPC.Offset, &displacement, &line))
            fprintf(f, " %s:%lu", line.FileName, line.LineNumber);
        fputc('\n', f);
    }
    fclose(f);
    return EXCEPTION_CONTINUE_SEARCH;
}
void FrInstallCrashDiagnostics() {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    AddVectoredExceptionHandler(1, capture);
    setvbuf(stdout, nullptr, _IONBF, 0);
}
