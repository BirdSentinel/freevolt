#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <richedit.h>
#include <algorithm>
#include <cwctype>
#include <deque>
#include <stdexcept>
#include <cstring>
#include <gdiplus.h>
#include <thread>
#include <mutex>
#include <atomic>
#include <fstream>
#include <filesystem>
#include <cstdio>
#include <memory>
#include <future>
#include <io.h>
#include <share.h>
#include <cstdlib>
#include <dwmapi.h>
#include <uxtheme.h>
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "uxtheme.lib")
#include "system/fr_system_debug_window.h"
#include "system/fr_system_debug_completion.h"
#define FV_WIDE_IMPL(x) L##x
#define FV_WIDE(x) FV_WIDE_IMPL(x)
namespace {
// Each debug session has a private, inherited mapping. The UI and game
// communicate without calling into one another's window/message thread.
struct DebugChannel {
    volatile LONG commandRead, commandWrite, carsReady, normalExit, windowReady;
    LONG showConsole;
    char logPath[260];
    char cars[65536];
    char commands[64][4096];
};
DebugChannel* channel = nullptr;
HANDLE channelHandle = nullptr, parentProcess = nullptr;
std::mutex mutex;
std::string debugLogPath = "logs/debug.log", crashLogPath = "logs/freevolt-crash.log";
bool gameStopped = false, carsReceived = false;
HWND crashWindow = nullptr;
HFONT crashHeadingFont = nullptr;
std::unique_ptr<Gdiplus::Image> crashIcon;
std::wstring fatalMessage;
int crashTextWidth = 420, crashTextHeight = 20, crashClientHeight = 230;

std::atomic<HWND> window{};
HWND logView, input, suggestions;
std::vector<std::string> carFolders;
std::vector<std::wstring> matches, history;
std::wstring completionPrefix, completionSuffix;
int historyPosition = -1;
bool editingInput = false, completionVisible = false;
bool followLog = true, scrollingLog = false;
void scrollLogToBottom();
constexpr UINT CarsChanged = WM_APP + 1;
HMODULE richEditModule = nullptr;
enum class LineKind { Normal, Warning, Error, Command };
struct LogLine {
    std::wstring stamp, text;
    LineKind kind;
};
std::deque<LogLine> logLines;
size_t logCharacters = 0;
COLORREF warningColor, errorColor, commandColor;
void refreshCompletion();
void layout(HWND w);
void renderLog();
std::wstring widen(const std::string& text) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
    std::wstring result(n, L' ');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), result.data(), n);
    return result;
}
std::wstring lower(std::wstring text) {
    for (auto& ch : text)
        ch = wchar_t(towlower(ch));
    return text;
}
std::wstring inputText() {
    wchar_t text[1024];
    GetWindowTextW(input, text, 1024);
    return text;
}
void setInput(const std::wstring& text) {
    editingInput = true;
    SetWindowTextW(input, text.c_str());
    SendMessage(input, EM_SETSEL, text.size(), text.size());
    editingInput = false;
}
void hideCompletion() {
    if (!completionVisible)
        return;
    completionVisible = false;
    ShowWindow(suggestions, SW_HIDE);
    layout(GetParent(input));
}
void moveControl(HWND control, int x, int y, int width, int height) {
    RECT current;
    GetWindowRect(control, &current);
    MapWindowPoints(nullptr, GetParent(control), reinterpret_cast<POINT*>(&current), 2);
    if (current.left == x && current.top == y && current.right - current.left == width &&
        current.bottom - current.top == height)
        return;
    SetWindowPos(control, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
}
void layout(HWND w) {
    RECT area;
    GetClientRect(w, &area);
    // Keep the popup area stable while filtering; typing must not resize
    // or invalidate the Rich Edit log above the command input.
    const int listHeight = completionVisible ? 6 * 20 + 4 : 0;
    const int inputY = area.bottom - 40 - (listHeight ? listHeight + 8 : 0);
    moveControl(logView, 12, 76, area.right - 24, inputY - 84);
    moveControl(input, 12, inputY, area.right - 24, 28);
    moveControl(suggestions, 12, inputY + 36, area.right - 24, listHeight);
    if (followLog)
        scrollLogToBottom();
}
void refreshCompletion() {
    if (historyPosition >= 0) {
        hideCompletion();
        return;
    }
    const auto text = inputText();
    DWORD caret = 0;
    SendMessage(input, EM_GETSEL, WPARAM(&caret), 0);
    std::vector<std::wstring> cars;
    {
        std::lock_guard<std::mutex> lock(mutex);
        for (const auto& folder : carFolders)
            cars.push_back(widen(folder));
    }
    auto completion = fr::debug::complete(text, caret, cars);
    matches = std::move(completion.values);
    completionPrefix = std::move(completion.prefix);
    completionSuffix = std::move(completion.suffix);
    const bool wasVisible = completionVisible;
    if (wasVisible)
        SendMessage(suggestions, WM_SETREDRAW, FALSE, 0);
    SendMessage(suggestions, LB_RESETCONTENT, 0, 0);
    for (const auto& match : matches)
        SendMessageW(suggestions, LB_ADDSTRING, 0, LPARAM(match.c_str()));
    completionVisible = !matches.empty();
    SendMessage(suggestions, LB_SETCURSEL, 0, 0);
    if (wasVisible)
        SendMessage(suggestions, WM_SETREDRAW, TRUE, 0);
    if (wasVisible != completionVisible) {
        layout(GetParent(input));
        ShowWindow(suggestions, completionVisible ? SW_SHOWNOACTIVATE : SW_HIDE);
    }
    if (completionVisible)
        InvalidateRect(suggestions, nullptr, FALSE);
}
void acceptCompletion() {
    const auto selected = SendMessage(suggestions, LB_GETCURSEL, 0, 0);
    if (selected >= 0 && size_t(selected) < matches.size()) {
        setInput(completionPrefix + matches[selected] + completionSuffix);
        const auto caret = completionPrefix.size() + matches[selected].size();
        SendMessage(input, EM_SETSEL, caret, caret);
    }
    hideCompletion();
    SetFocus(input);
}
void browseHistory(int direction) {
    if (history.empty() || (historyPosition < 0 && !inputText().empty()))
        return;
    if (historyPosition < 0) {
        if (direction > 0)
            return;
        historyPosition = int(history.size()) - 1;
    } else
        historyPosition = std::max(0, historyPosition + direction);
    if (historyPosition >= int(history.size())) {
        historyPosition = -1;
        setInput(L"");
    } else
        setInput(history[historyPosition]);
    hideCompletion();
}

HFONT font;
std::unique_ptr<Gdiplus::Image> logo;
std::ifstream logFile;
std::string pending;
HBRUSH backgroundBrush = nullptr, fieldBrush = nullptr;
COLORREF backgroundColor, fieldColor, textColor;
bool applyingTheme = false;
void themeCrashWindow() {
    if (!crashWindow)
        return;
    const BOOL dark = GetRValue(backgroundColor) < 128;
    if (FAILED(DwmSetWindowAttribute(crashWindow, 20, &dark, sizeof(dark))))
        DwmSetWindowAttribute(crashWindow, 19, &dark, sizeof(dark));
    DwmSetWindowAttribute(crashWindow, 35, &backgroundColor, sizeof(backgroundColor));
    DwmSetWindowAttribute(crashWindow, 36, &textColor, sizeof(textColor));
    SetWindowTheme(GetDlgItem(crashWindow, IDOK), dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
    SetWindowTheme(GetDlgItem(crashWindow, 102), dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
    RedrawWindow(crashWindow, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
}
LRESULT CALLBACK crashProc(HWND w, UINT message, WPARAM a, LPARAM b) {
    switch (message) {
        case WM_CREATE: {
            HWND heading = CreateWindowW(L"STATIC", L"Game crashed!", WS_CHILD | WS_VISIBLE, 174, 32,
                                         crashTextWidth, 42, w, HMENU(101), nullptr, nullptr);
            SendMessage(heading, WM_SETFONT, WPARAM(crashHeadingFont), TRUE);
            HWND detail = CreateWindowW(L"STATIC", fatalMessage.c_str(),
                                        WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX | SS_EDITCONTROL, 174,
                                        90, crashTextWidth, crashTextHeight, w, HMENU(102), nullptr, nullptr);
            SendMessage(detail, WM_SETFONT, WPARAM(font), TRUE);
            HWND ok = CreateWindowW(L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                    174 + crashTextWidth - 110, crashClientHeight - 58, 110, 34, w,
                                    HMENU(IDOK), nullptr, nullptr);
            SendMessage(ok, WM_SETFONT, WPARAM(font), TRUE);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(a) == IDOK || LOWORD(a) == IDCANCEL) {
                DestroyWindow(w);
                return 0;
            }
            break;
        case WM_DRAWITEM: {
            const auto* item = reinterpret_cast<DRAWITEMSTRUCT*>(b);
            if (item->CtlID != IDOK)
                break;
            FillRect(item->hDC, &item->rcItem, fieldBrush);
            FrameRect(item->hDC, &item->rcItem, GetSysColorBrush(COLOR_GRAYTEXT));
            SetBkMode(item->hDC, TRANSPARENT);
            SetTextColor(item->hDC, textColor);
            SelectObject(item->hDC, font);
            RECT label = item->rcItem;
            if (item->itemState & ODS_SELECTED)
                OffsetRect(&label, 1, 1);
            DrawTextW(item->hDC, L"OK", -1, &label, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            if (item->itemState & ODS_FOCUS) {
                RECT focus = item->rcItem;
                InflateRect(&focus, -4, -4);
                DrawFocusRect(item->hDC, &focus);
            }
            return TRUE;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
            SetTextColor(HDC(a), GetDlgCtrlID(HWND(b)) == 101 ? errorColor : textColor);
            SetBkColor(HDC(a), backgroundColor);
            return LRESULT(backgroundBrush);
        case WM_ERASEBKGND: {
            RECT area;
            GetClientRect(w, &area);
            FillRect(HDC(a), &area, backgroundBrush);
            return 1;
        }
        case WM_PAINT: {
            PAINTSTRUCT paint;
            HDC dc = BeginPaint(w, &paint);
            if (crashIcon && crashIcon->GetLastStatus() == Gdiplus::Ok && crashIcon->GetWidth() &&
                crashIcon->GetHeight()) {
                Gdiplus::Graphics graphics(dc);
                graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                const float scale = std::min(136.f / crashIcon->GetWidth(), 136.f / crashIcon->GetHeight());
                const float width = scale * crashIcon->GetWidth(), height = scale * crashIcon->GetHeight();
                graphics.DrawImage(crashIcon.get(), Gdiplus::RectF(20 + (136 - width) / 2,
                                                                   32 + (136 - height) / 2, width, height));
            }
            EndPaint(w, &paint);
            return 0;
        }
        case WM_CLOSE:
            DestroyWindow(w);
            return 0;
        case WM_DESTROY:
            crashWindow = nullptr;
            if (channel && !channel->showConsole)
                PostMessage(window.load(), WM_CLOSE, 0, 0);
            return 0;
    }
    return DefWindowProcW(w, message, a, b);
}
void showCrashWindow(DWORD code) {
    if (fatalMessage.empty()) {
        wchar_t message[160];
        swprintf_s(message, L"ERROR: The game stopped unexpectedly (exit code 0x%08lX).", code);
        fatalMessage = message;
    }
    WNDCLASSW cls{};
    cls.lpfnWndProc = crashProc;
    cls.hInstance = GetModuleHandle(nullptr);
    cls.lpszClassName = L"FreeVoltCrash";
    cls.hCursor = LoadCursor(nullptr, IDC_ARROW);
    cls.hIcon = LoadIcon(cls.hInstance, MAKEINTRESOURCE(101));
    RegisterClassW(&cls);
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    // Measure with the same font and wrapping rules as the static label. The
    // message is fully visible; neither the label nor the dialog scrolls.
    HDC dc = GetDC(nullptr);
    HGDIOBJ oldFont = SelectObject(dc, font);
    RECT measured{};
    DrawTextW(dc, fatalMessage.c_str(), -1, &measured, DT_CALCRECT | DT_NOPREFIX);
    const int maxTextWidth = std::max(300, std::min(720, int(work.right - work.left) - 240));
    crashTextWidth = std::clamp(int(measured.right) + 8, 300, maxTextWidth);
    measured = {0, 0, crashTextWidth, 0};
    DrawTextW(dc, fatalMessage.c_str(), -1, &measured,
              DT_CALCRECT | DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX);
    SelectObject(dc, oldFont);
    ReleaseDC(nullptr, dc);
    crashTextHeight = measured.bottom + 4;
    crashClientHeight = std::max(168, 90 + crashTextHeight) + 82;
    RECT area{0, 0, 174 + crashTextWidth + 26, crashClientHeight};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    AdjustWindowRectEx(&area, style, FALSE, WS_EX_DLGMODALFRAME);
    int width = area.right - area.left, height = area.bottom - area.top;
    crashWindow = CreateWindowExW(
        WS_EX_DLGMODALFRAME, cls.lpszClassName, L"Free-Volt - Game crashed", style,
        work.left + (work.right - work.left - width) / 2, work.top + (work.bottom - work.top - height) / 2,
        width, height, channel->showConsole ? window.load() : nullptr, nullptr, cls.hInstance, nullptr);
    if (crashWindow) {
        themeCrashWindow();
        ShowWindow(crashWindow, SW_SHOW);
        SetForegroundWindow(crashWindow);
        SetFocus(GetDlgItem(crashWindow, IDOK));
    } else {
        MessageBoxW(nullptr, fatalMessage.c_str(), L"Free-Volt - Game crashed", MB_OK | MB_ICONERROR);
        if (!channel->showConsole)
            PostMessage(window.load(), WM_CLOSE, 0, 0);
    }
}
void updateTheme(HWND w) {
    if (applyingTheme)
        return;
    applyingTheme = true;
    DWORD light = 1, size = sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    // Render tests run under an isolated account without Windows preferences.
    if (const char* test = std::getenv("FREEVOLT_TEST_DEBUG_THEME")) {
        if (std::string(test) == "dark")
            light = 0;
        else if (std::string(test) == "light")
            light = 1;
    }
    HIGHCONTRASTW contrast{sizeof(contrast)};
    SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0);
    const bool highContrast = (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
    const BOOL dark = !highContrast && !light;
    backgroundColor = highContrast ? GetSysColor(COLOR_WINDOW) : dark ? RGB(24, 24, 24) : RGB(255, 255, 255);
    fieldColor = highContrast ? GetSysColor(COLOR_WINDOW) : dark ? RGB(32, 32, 32) : RGB(250, 250, 250);
    textColor = highContrast ? GetSysColor(COLOR_WINDOWTEXT) : dark ? RGB(230, 230, 230) : RGB(25, 25, 25);
    warningColor = dark ? RGB(255, 170, 65) : RGB(170, 85, 0);
    errorColor = dark ? RGB(255, 100, 100) : RGB(195, 25, 35);
    commandColor = dark ? RGB(65, 215, 220) : RGB(0, 115, 125);
    if (highContrast)
        warningColor = errorColor = commandColor = textColor;
    if (backgroundBrush)
        DeleteObject(backgroundBrush);
    if (fieldBrush)
        DeleteObject(fieldBrush);
    backgroundBrush = CreateSolidBrush(backgroundColor);
    fieldBrush = CreateSolidBrush(fieldColor);
    // Older Windows 10 builds use attribute 19 instead of 20.
    if (FAILED(DwmSetWindowAttribute(w, 20, &dark, sizeof(dark))))
        DwmSetWindowAttribute(w, 19, &dark, sizeof(dark));
    COLORREF caption = highContrast ? DWMWA_COLOR_DEFAULT : backgroundColor;
    COLORREF captionText = highContrast ? DWMWA_COLOR_DEFAULT : textColor;
    DwmSetWindowAttribute(w, 35, &caption, sizeof(caption));
    DwmSetWindowAttribute(w, 36, &captionText, sizeof(captionText));
    SetWindowTheme(logView, highContrast ? nullptr : dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
    SetWindowTheme(input, highContrast ? nullptr : dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
    SetWindowTheme(suggestions, highContrast ? nullptr : dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
    SendMessage(logView, EM_SETBKGNDCOLOR, 0, fieldColor);
    renderLog();
    RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
    applyingTheme = false;
    themeCrashWindow();
}
LineKind classify(const std::wstring& line) {
    const auto text = lower(line);
    // Older engine diagnostics are plain text; match whole severity words.
    auto word = [&](const wchar_t* token) {
        const std::wstring key = token;
        size_t at = 0;
        while ((at = text.find(key, at)) != std::wstring::npos) {
            const size_t end = at + key.size();
            if ((!at || !iswalnum(text[at - 1])) && (end == text.size() || !iswalnum(text[end])))
                return true;
            at = end;
        }
        return false;
    };
    if (word(L"error") || word(L"fatal") || word(L"fail") || word(L"failed") || word(L"exception") ||
        word(L"cannot"))
        return LineKind::Error;
    if (word(L"warn") || word(L"warning") || word(L"unsupported") || word(L"missing") || word(L"fallback") ||
        word(L"invalid"))
        return LineKind::Warning;
    return LineKind::Normal;
}
void writeRun(const std::wstring& text, COLORREF color, bool bold) {
    CHARFORMAT2W format{};
    format.cbSize = sizeof(format);
    format.dwMask = CFM_COLOR | CFM_BOLD;
    format.dwEffects = bold ? CFE_BOLD : 0;
    format.crTextColor = color;
    SendMessageW(logView, EM_SETCHARFORMAT, SCF_SELECTION, LPARAM(&format));
    SendMessageW(logView, EM_REPLACESEL, FALSE, LPARAM(text.c_str()));
}
void writeLine(const LogLine& line) {
    const COLORREF color = line.kind == LineKind::Warning   ? warningColor
                           : line.kind == LineKind::Error   ? errorColor
                           : line.kind == LineKind::Command ? commandColor
                                                            : textColor;
    writeRun(line.stamp, color, true);
    writeRun(line.text + L"\r\n", color, false);
}
bool logAtBottom() {
    SCROLLINFO info{sizeof(info), SIF_RANGE | SIF_PAGE | SIF_POS};
    if (!GetScrollInfo(logView, SB_VERT, &info))
        return true;
    // Rich Edit can stop one pixel short of the advertised scrollbar range.
    return info.nPos + 1 >= info.nMax - int(info.nPage) + 1;
}
void scrollLogToBottom() {
    if (!logView)
        return;
    scrollingLog = true;
    // Scroll the view independently of focus and the text caret.
    SendMessage(logView, WM_VSCROLL, SB_BOTTOM, 0);
    scrollingLog = false;
}
LRESULT CALLBACK logProc(HWND w, UINT m, WPARAM a, LPARAM b, UINT_PTR, DWORD_PTR) {
    if (m == WM_SETFOCUS) {
        // Rich Edit reveals its old caret on focus, even when the viewport
        // has since followed new output. Activation is not a scroll request.
        POINT scroll{};
        SendMessage(w, EM_GETSCROLLPOS, 0, LPARAM(&scroll));
        const bool following = followLog;
        SendMessage(w, WM_SETREDRAW, FALSE, 0);
        const auto result = DefSubclassProc(w, m, a, b);
        SendMessage(w, WM_SETREDRAW, TRUE, 0);
        if (following)
            scrollLogToBottom();
        else
            SendMessage(w, EM_SETSCROLLPOS, 0, LPARAM(&scroll));
        InvalidateRect(w, nullptr, FALSE);
        return result;
    }
    const bool userScroll =
        !scrollingLog && (m == WM_VSCROLL || m == WM_MOUSEWHEEL ||
                          (m == WM_KEYDOWN && (a == VK_UP || a == VK_DOWN || a == VK_PRIOR || a == VK_NEXT ||
                                               a == VK_HOME || a == VK_END)) ||
                          m == WM_LBUTTONUP || (m == WM_MOUSEMOVE && (a & MK_LBUTTON)));
    const auto result = DefSubclassProc(w, m, a, b);
    if (userScroll)
        followLog = logAtBottom();
    return result;
}
void renderLog() {
    if (!logView)
        return;
    CHARRANGE selected;
    POINT scroll{};
    SendMessage(logView, EM_EXGETSEL, 0, LPARAM(&selected));
    SendMessage(logView, EM_GETSCROLLPOS, 0, LPARAM(&scroll));
    SendMessage(logView, WM_SETREDRAW, FALSE, 0);
    SetWindowTextW(logView, L"");
    for (const auto& line : logLines)
        writeLine(line);
    SendMessage(logView, EM_EXSETSEL, 0, LPARAM(&selected));
    SendMessage(logView, EM_SETSCROLLPOS, 0, LPARAM(&scroll));
    SendMessage(logView, WM_SETREDRAW, TRUE, 0);
    if (followLog)
        scrollLogToBottom();
    else
        SendMessage(logView, EM_SETSCROLLPOS, 0, LPARAM(&scroll));
    InvalidateRect(logView, nullptr, FALSE);
}
void append(const std::string& line, LineKind kind = LineKind::Normal, bool explicitKind = false) {
    if (!explicitKind && (line.rfind("ERROR:", 0) == 0 || line.rfind("FATAL:", 0) == 0 ||
                          line.rfind("[ERROR] Exception", 0) == 0))
        fatalMessage = widen(line);
    SYSTEMTIME time;
    GetLocalTime(&time);
    wchar_t stamp[32];
    swprintf_s(stamp, L"[%02u:%02u:%02u.%03u] ", time.wHour, time.wMinute, time.wSecond, time.wMilliseconds);
    LogLine entry{stamp, widen(line), kind};
    if (!explicitKind)
        entry.kind = classify(entry.text);
    const bool bottom = followLog;
    CHARRANGE selected;
    POINT scroll{};
    SendMessage(logView, EM_EXGETSEL, 0, LPARAM(&selected));
    SendMessage(logView, EM_GETSCROLLPOS, 0, LPARAM(&scroll));
    logCharacters += entry.stamp.size() + entry.text.size() + 2;
    logLines.push_back(entry);
    const bool trimmed = logCharacters > 1000000;
    // Trim in batches so a full console does not rebuild a million characters
    // on every subsequent line.
    while (trimmed && logCharacters > 800000 && logLines.size() > 1) {
        logCharacters -= logLines.front().stamp.size() + logLines.front().text.size() + 2;
        logLines.pop_front();
    }
    if (trimmed)
        renderLog();
    SendMessage(logView, WM_SETREDRAW, FALSE, 0);
    if (!trimmed) {
        const LONG length = GetWindowTextLengthW(logView);
        CHARRANGE end{length, length};
        SendMessage(logView, EM_EXSETSEL, 0, LPARAM(&end));
        writeLine(entry);
    }
    SendMessage(logView, EM_EXSETSEL, 0, LPARAM(&selected));
    SendMessage(logView, WM_SETREDRAW, TRUE, 0);
    if (bottom)
        scrollLogToBottom();
    else
        SendMessage(logView, EM_SETSCROLLPOS, 0, LPARAM(&scroll));
    InvalidateRect(logView, nullptr, FALSE);
}
void submit() {
    const auto text = inputText();
    if (text.find_first_not_of(L" \t") == std::wstring::npos)
        return;
    char utf8[4096];
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, utf8, sizeof(utf8), nullptr, nullptr);
    if (history.empty() || history.back() != text)
        history.push_back(text);
    if (history.size() > 100)
        history.erase(history.begin());
    historyPosition = -1;
    followLog = true;
    setInput(L"");
    hideCompletion();
    if (std::string(utf8) == "/clear") {
        logLines.clear();
        logCharacters = 0;
        followLog = true;
        SetWindowTextW(logView, L"");
    }
    append(std::string("> ") + utf8, LineKind::Command, true);
    if (std::string(utf8) == "/clear")
        return;
    if (gameStopped || !channel)
        return;
    const LONG write = InterlockedCompareExchange(&channel->commandWrite, 0, 0);
    const LONG next = (write + 1) % 64;
    if (next == InterlockedCompareExchange(&channel->commandRead, 0, 0)) {
        append("[WARNING] Command queue is full; wait for the game to respond.");
        return;
    }
    strcpy_s(channel->commands[write], utf8);
    InterlockedExchange(&channel->commandWrite, next);
}
LRESULT CALLBACK editProc(HWND w, UINT m, WPARAM a, LPARAM b, UINT_PTR, DWORD_PTR) {
    if (m == WM_KEYDOWN) {
        if (a == VK_RETURN) {
            if (completionVisible)
                acceptCompletion();
            else
                submit();
            return 0;
        }
        if (a == VK_TAB && completionVisible) {
            acceptCompletion();
            return 0;
        }
        if (a == VK_ESCAPE) {
            hideCompletion();
            return 0;
        }
        if (a == VK_UP || a == VK_DOWN) {
            if (completionVisible) {
                int selected = int(SendMessage(suggestions, LB_GETCURSEL, 0, 0));
                selected = std::clamp(selected + (a == VK_UP ? -1 : 1), 0, int(matches.size()) - 1);
                SendMessage(suggestions, LB_SETCURSEL, selected, 0);
            } else
                browseHistory(a == VK_UP ? -1 : 1);
            return 0;
        }
    }
    if (m == WM_CHAR && (a == VK_RETURN || a == VK_TAB || a == VK_ESCAPE))
        return 0;
    return DefSubclassProc(w, m, a, b);
}
LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
        case WM_CREATE:
            followLog = true;
            font = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0,
                               CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");
            logView = CreateWindowExW(WS_EX_CLIENTEDGE, MSFTEDIT_CLASS, L"",
                                      WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY |
                                          ES_AUTOVSCROLL,
                                      0, 0, 0, 0, w, nullptr, nullptr, nullptr);
            input = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 0, 0, w,
                                    nullptr, nullptr, nullptr);
            suggestions = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                                          WS_CHILD | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, 0, 0,
                                          0, w, nullptr, nullptr, nullptr);
            SendMessage(suggestions, WM_SETFONT, WPARAM(font), TRUE);
            SendMessage(suggestions, LB_SETITEMHEIGHT, 0, 20);
            SendMessage(logView, EM_EXLIMITTEXT, 0, 2000000);
            SendMessage(input, EM_SETLIMITTEXT, 1023, 0);
            SendMessage(logView, WM_SETFONT, WPARAM(font), TRUE);
            SendMessage(input, WM_SETFONT, WPARAM(font), TRUE);
            SendMessageW(input, EM_SETCUEBANNER, 0, LPARAM(L"/help  |  /pickup fireworks 99"));
            SetWindowSubclass(input, editProc, 1, 0);
            SetWindowSubclass(suggestions, editProc, 1, 0);
            SetWindowSubclass(logView, logProc, 1, 0);
            updateTheme(w);
            logFile.open(debugLogPath, std::ios::binary);
            SetTimer(w, 1, 100, nullptr);
            return 0;
        case WM_SETTINGCHANGE:
        case WM_THEMECHANGED:
        case WM_SYSCOLORCHANGE:
            updateTheme(w);
            return 0;
        case CarsChanged:
            refreshCompletion();
            return 0;
        case WM_COMMAND:
            if (HWND(b) == input && HIWORD(a) == EN_CHANGE && !editingInput) {
                historyPosition = -1;
                refreshCompletion();
            }
            if (HWND(b) == suggestions && HIWORD(a) == LBN_DBLCLK)
                acceptCompletion();
            return 0;
        case WM_CTLCOLORLISTBOX:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
            SetTextColor(HDC(a), textColor);
            SetBkColor(HDC(a), fieldColor);
            return LRESULT(fieldBrush);
        case WM_ERASEBKGND: {
            RECT area;
            GetClientRect(w, &area);
            FillRect(HDC(a), &area, backgroundBrush);
            return 1;
        }
        case WM_SIZE:
            layout(w);
            return 0;
        case WM_GETMINMAXINFO:
            reinterpret_cast<MINMAXINFO*>(b)->ptMinTrackSize = {640, 620};
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT paint;
            HDC dc = BeginPaint(w, &paint);
            if (logo && logo->GetLastStatus() == Gdiplus::Ok) {
                Gdiplus::Graphics graphics(dc);
                graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                graphics.DrawImage(logo.get(), 12, 10, 150, 50);
            }
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, textColor);
            SelectObject(dc, font);
            RECT area{178, 24, 870, 65};
            DrawTextW(
                dc, L"Free-Volt " FV_WIDE(FV_BUILD_VERSION) L"  |  " FV_WIDE(__DATE__) L" " FV_WIDE(__TIME__),
                -1, &area, DT_LEFT | DT_SINGLELINE);
            EndPaint(w, &paint);
            return 0;
        }
        case WM_TIMER: {
            logFile.clear();
            char data[8192];
            int budget = 32;
            while (budget-- && logFile.read(data, sizeof(data)).gcount()) {
                pending.append(data, size_t(logFile.gcount()));
            }
            size_t end;
            while ((end = pending.find('\n')) != std::string::npos) {
                auto line = pending.substr(0, end);
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
                append(line);
                pending.erase(0, end + 1);
            }
            if (pending.size() > 16384) {
                append(pending);
                pending.clear();
            }
            if (channel && !carsReceived && InterlockedCompareExchange(&channel->carsReady, 0, 0)) {
                const std::string names = channel->cars;
                size_t start = 0, end;
                while ((end = names.find('\n', start)) != std::string::npos) {
                    carFolders.push_back(names.substr(start, end - start));
                    start = end + 1;
                }
                carsReceived = true;
                refreshCompletion();
            }
            if (parentProcess && !gameStopped && WaitForSingleObject(parentProcess, 0) == WAIT_OBJECT_0) {
                // Drain through EOF before displaying the terminal status, even if
                // the game wrote more than one timer's byte budget before exiting.
                if (budget < 0)
                    return 0;
                if (!pending.empty()) {
                    append(pending);
                    pending.clear();
                }
                DWORD code = 0;
                GetExitCodeProcess(parentProcess, &code);
                if (code == 0 && channel && InterlockedCompareExchange(&channel->normalExit, 0, 0)) {
                    DestroyWindow(w);
                    return 0;
                }
                gameStopped = true;
                hideCompletion();
                EnableWindow(input, FALSE);
                SetWindowTextW(w, L"Free-Volt Debug [GAME STOPPED]");
                char message[512];
                sprintf_s(message,
                          "[ERROR] Game process stopped (exit code 0x%08lX). Log: %s. The console remains "
                          "open for inspection.",
                          code, debugLogPath.c_str());
                followLog = true;
                append(message);
                showCrashWindow(code);
            }
            return 0;
        }
        case WM_CLOSE:
            DestroyWindow(w);
            return 0;
        case WM_DESTROY:
            KillTimer(w, 1);
            window = nullptr;
            DeleteObject(font);
            DeleteObject(backgroundBrush);
            DeleteObject(fieldBrush);
            backgroundBrush = fieldBrush = nullptr;
            logFile.close();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(w, m, a, b);
}
} // namespace
void FrRedirectLog(const char* path) {
    FILE* file;
    {
        std::ofstream truncate(path, std::ios::trunc);
    }
    // freopen_s opens files exclusively on MSVC. Use a shared descriptor so
    // the log viewer can read while both stdout and stderr keep appending.
    freopen_s(&file, "NUL", "w", stdout);
    freopen_s(&file, "NUL", "w", stderr);
    if (auto* shared = _fsopen(path, "a", _SH_DENYNO)) {
        _dup2(_fileno(shared), _fileno(stdout));
        _dup2(_fileno(shared), _fileno(stderr));
        fclose(shared);
    }
    setvbuf(stdout, nullptr, _IONBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);
}
void FrDebugStart(bool showConsole) {
    std::filesystem::create_directories("logs");
    debugLogPath = "logs/debug-" + std::to_string(GetCurrentProcessId()) + ".log";
    crashLogPath = "logs/freevolt-crash-" + std::to_string(GetCurrentProcessId()) + ".log";
    FrRedirectLog(debugLogPath.c_str());
    SECURITY_ATTRIBUTES security{sizeof(security), nullptr, TRUE};
    channelHandle =
        CreateFileMappingW(INVALID_HANDLE_VALUE, &security, PAGE_READWRITE, 0, sizeof(DebugChannel), nullptr);
    if (!channelHandle)
        throw std::runtime_error("Cannot create debug console channel");
    channel = static_cast<DebugChannel*>(
        MapViewOfFile(channelHandle, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(DebugChannel)));
    if (!channel)
        throw std::runtime_error("Cannot map debug console channel");
    strcpy_s(channel->logPath, debugLogPath.c_str());
    channel->showConsole = showConsole;
    HANDLE processHandle = nullptr;
    DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(), &processHandle,
                    SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, TRUE, 0);
    HANDLE ready = CreateEventW(&security, TRUE, FALSE, nullptr);
    if (!processHandle || !ready) {
        if (processHandle)
            CloseHandle(processHandle);
        if (ready)
            CloseHandle(ready);
        throw std::runtime_error("Cannot prepare debug console process");
    }
    wchar_t executable[32768];
    GetModuleFileNameW(nullptr, executable, 32768);
    std::wstring command = L"\"" + std::wstring(executable) + L"\" --debug-console " +
                           std::to_wstring(reinterpret_cast<UINT_PTR>(channelHandle)) + L" " +
                           std::to_wstring(reinterpret_cast<UINT_PTR>(processHandle)) + L" " +
                           std::to_wstring(reinterpret_cast<UINT_PTR>(ready));
    // Inherit only these three handles, not the game's log or graphics handles.
    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
    std::vector<unsigned char> storage(bytes);
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    // Both windows are created hidden and shown explicitly. STARTF_USESHOWWINDOW
    // with SW_HIDE would swallow the crash popup's first ShowWindow call.
    startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    const bool initialized =
        InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &bytes) != FALSE;
    HANDLE handles[]{channelHandle, processHandle, ready};
    PROCESS_INFORMATION child{};
    const bool launched =
        initialized &&
        UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles,
                                  sizeof(handles), nullptr, nullptr) &&
        CreateProcessW(executable, command.data(), nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT,
                       nullptr, nullptr, &startup.StartupInfo, &child);
    if (initialized)
        DeleteProcThreadAttributeList(startup.lpAttributeList);
    if (launched) {
        HANDLE waits[]{ready, child.hProcess};
        WaitForMultipleObjects(2, waits, FALSE, 10000);
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
    }
    CloseHandle(processHandle);
    CloseHandle(ready);
    if (!launched || !InterlockedCompareExchange(&channel->windowReady, 0, 0))
        throw std::runtime_error("Cannot start debug console window");
    if (showConsole)
        puts("Debug console ready. Commands: /help, /vehicles, /switchvehicle <folder>, /pickup <name> <1..99>, "
             "/pickups, /botdebug on, /clear");
}
int FrDebugConsoleMain(int argc, char** argv) {
    if (argc != 5)
        return 2;
    channelHandle = reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(_strtoui64(argv[2], nullptr, 10)));
    parentProcess = reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(_strtoui64(argv[3], nullptr, 10)));
    HANDLE ready = reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(_strtoui64(argv[4], nullptr, 10)));
    channel = static_cast<DebugChannel*>(
        MapViewOfFile(channelHandle, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(DebugChannel)));
    if (!channel) {
        SetEvent(ready);
        return 2;
    }
    debugLogPath = channel->logPath;
    Gdiplus::GdiplusStartupInput startup;
    ULONG_PTR token;
    Gdiplus::GdiplusStartup(&token, &startup, nullptr);
    richEditModule = LoadLibraryW(L"Msftedit.dll");
    logo = std::make_unique<Gdiplus::Image>(L"gfx/free-volt-logo.png");
    crashIcon = std::make_unique<Gdiplus::Image>(L"gfx/errorbolt.png");
    crashHeadingFont = CreateFontW(-30, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0,
                                   CLEARTYPE_QUALITY, 0, L"Segoe UI");
    WNDCLASSEXW cls{};
    cls.cbSize = sizeof(cls);
    cls.lpfnWndProc = proc;
    cls.hInstance = GetModuleHandle(nullptr);
    cls.lpszClassName = L"FreeVoltDebug";
    cls.hCursor = LoadCursor(nullptr, IDC_ARROW);
    cls.hIcon = LoadIconW(cls.hInstance, MAKEINTRESOURCEW(101));
    cls.hIconSm = static_cast<HICON>(LoadImageW(cls.hInstance, MAKEINTRESOURCEW(101), IMAGE_ICON,
                                                GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                                LR_SHARED));
    RegisterClassExW(&cls);
    window =
        CreateWindowExW(0, cls.lpszClassName, L"Free-Volt Debug", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                        CW_USEDEFAULT, CW_USEDEFAULT, 900, 680, nullptr, nullptr, cls.hInstance, nullptr);
    if (auto w = window.load()) {
        if (channel->showConsole) {
            ShowWindow(w, SW_SHOWNOACTIVATE);
            UpdateWindow(w);
        }
        InterlockedExchange(&channel->windowReady, 1);
    }
    SetEvent(ready);
    CloseHandle(ready);
    if (window) {
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (crashWindow && IsDialogMessageW(crashWindow, &msg))
                continue;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    crashIcon.reset();
    DeleteObject(crashHeadingFont);
    logo.reset();
    Gdiplus::GdiplusShutdown(token);
    if (richEditModule)
        FreeLibrary(richEditModule);
    UnmapViewOfFile(channel);
    channel = nullptr;
    CloseHandle(channelHandle);
    CloseHandle(parentProcess);
    return 0;
}
void FrDebugStop() {
    if (channel) {
        InterlockedExchange(&channel->normalExit, 1);
        UnmapViewOfFile(channel);
        channel = nullptr;
    }
    if (channelHandle) {
        CloseHandle(channelHandle);
        channelHandle = nullptr;
    }
}
std::vector<std::string> FrDebugCommands() {
    std::vector<std::string> result;
    if (!channel)
        return result;
    LONG read = InterlockedCompareExchange(&channel->commandRead, 0, 0);
    const LONG write = InterlockedCompareExchange(&channel->commandWrite, 0, 0);
    while (read != write) {
        result.emplace_back(channel->commands[read]);
        read = (read + 1) % 64;
    }
    InterlockedExchange(&channel->commandRead, read);
    return result;
}
void FrDebugSetCars(std::vector<std::string> folders) {
    if (!channel || InterlockedCompareExchange(&channel->carsReady, 0, 0))
        return;
    std::sort(folders.begin(), folders.end(),
              [](const auto& a, const auto& b) { return _stricmp(a.c_str(), b.c_str()) < 0; });
    std::string names;
    for (const auto& folder : folders)
        names += folder + "\n";
    if (names.size() >= sizeof(channel->cars)) {
        puts("[WARNING] Vehicle list is too large for console completion.");
        return;
    }
    memcpy(channel->cars, names.c_str(), names.size() + 1);
    InterlockedExchange(&channel->carsReady, 1);
}
const char* FrDebugCrashLogPath() {
    return crashLogPath.c_str();
}
