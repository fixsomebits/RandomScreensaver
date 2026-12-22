// SPDX-License-Identifier: GPL-3.0-or-later
// RandomScreensaver - Copyright (C) 2026 Markus Debus
//
// SaverModes.cpp - Full screen mode and preview mode.
//
// How the full screen mode works
// ------------------------------
// Windows starts RandomScreensaver.scr /s. Windows regards *this* process
// as the running screensaver: as long as it runs, the screensaver is active,
// and when it ends, the screensaver is over (and, if "On resume, display
// logon screen" is set, Windows locks the session at that moment).
//
// So this process:
//   1. shows a black "cover" window over all monitors (hides the desktop,
//      also during the short gap when switching screensavers),
//   2. starts the randomly chosen screensaver as a child process with /s,
//   3. waits until the child ends, and then ends itself.
//
// Why did the child end? The answer decides what happens next:
//   - user input since the child started (GetLastInputInfo) -> the user
//     dismissed the screensaver -> end as well;
//   - no input, child ran less than kMinHealthyRunMs -> it does not work
//     (crash, missing dependency, ...) -> drop it and try another one;
//   - no input, child ran longer -> it ended on its own -> pick the next one.
// When nothing is left to show, the black cover acts as a blank screensaver
// and is dismissed by any input.

#include "SaverModes.h"
#include "ChildSaver.h"
#include "Common.h"
#include "ScreensaverList.h"
#include "Settings.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace fsbrs {
namespace {

constexpr DWORD kPollMs = 100;                // how often the main loop checks the state
constexpr ULONGLONG kMinHealthyRunMs = 3000;  // a child ending earlier counts as broken
constexpr DWORD kCloseGraceMs = 3000;         // time a child gets to close politely
constexpr ULONGLONG kPreviewSwitchMs = 10000; // switching interval in the small preview
constexpr DWORD kStartSettleMs = 500;         // ignore input this long after start
constexpr DWORD kGapSettleMs = 150;           // ... and after raising the cover again

// ---------------------------------------------------------------------------
// Random selection
// ---------------------------------------------------------------------------
class Picker {
public:
    Picker(std::vector<ScreensaverInfo> pool, bool avoidRepeat, std::wstring last)
        : pool_(std::move(pool)), avoidRepeat_(avoidRepeat), last_(std::move(last)), random_(Seed())
    {
    }

    size_t Size() const { return pool_.size(); }

    // Picks the next screensaver. With "avoid repeat", the previous one is
    // skipped as long as there is any alternative. "alsoAvoid" (the one that
    // is running right now) is always skipped if there is any alternative.
    std::optional<ScreensaverInfo> Next(const std::wstring& alsoAvoid = std::wstring())
    {
        if (pool_.empty())
            return std::nullopt;

        std::vector<size_t> choices;
        for (size_t i = 0; i < pool_.size(); ++i) {
            const bool isLast = avoidRepeat_ && pool_[i].key == last_;
            const bool isAvoided = !alsoAvoid.empty() && pool_[i].key == alsoAvoid;
            if (!(pool_.size() > 1 && (isLast || isAvoided)))
                choices.push_back(i);
        }
        if (choices.empty()) {
            for (size_t i = 0; i < pool_.size(); ++i)
                choices.push_back(i);
        }

        std::uniform_int_distribution<size_t> distribution(0, choices.size() - 1);
        const ScreensaverInfo& pick = pool_[choices[distribution(random_)]];
        previousLast_ = last_;
        last_ = pick.key;
        return pick;
    }

    // Removes a screensaver that does not work (for the rest of this run).
    // It never really showed, so "avoid repeat" refers to the one before it.
    void Remove(const std::wstring& key)
    {
        if (key == last_)
            last_ = previousLast_;
        pool_.erase(std::remove_if(pool_.begin(), pool_.end(),
                                   [&key](const ScreensaverInfo& info) { return info.key == key; }),
                    pool_.end());
    }

private:
    static std::mt19937::result_type Seed()
    {
        // random_device alone is deterministic with some older MinGW runtimes,
        // so mix in time and process ID.
        std::random_device device;
        return static_cast<std::mt19937::result_type>(device() ^ GetTickCount64() ^ GetCurrentProcessId());
    }

    std::vector<ScreensaverInfo> pool_;
    bool avoidRepeat_;
    std::wstring last_;
    std::wstring previousLast_;
    std::mt19937 random_;
};

// All installed screensavers that are not excluded in the settings.
std::vector<ScreensaverInfo> CollectCandidates(const Settings& settings)
{
    std::vector<ScreensaverInfo> candidates;
    for (ScreensaverInfo& info : FindScreensavers()) {
        if (!settings.excluded.count(info.key))
            candidates.push_back(std::move(info));
    }
    DebugLog(L"%u candidate(s) after exclusions", static_cast<unsigned>(candidates.size()));
    return candidates;
}

// ---------------------------------------------------------------------------
// Input detection and message handling
// ---------------------------------------------------------------------------

// Tick count of the last keyboard/mouse input in this session.
DWORD LastInputTick()
{
    LASTINPUTINFO info{};
    info.cbSize = sizeof(info);
    return GetLastInputInfo(&info) ? info.dwTime : 0;
}

bool InputSince(DWORD baseline)
{
    return LastInputTick() != baseline;
}

// Dispatches pending messages. Returns false when WM_QUIT was received.
bool PumpMessages()
{
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        if (message.message == WM_QUIT)
            return false;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return true;
}

// Keeps the message loop running for a moment and then returns the input
// baseline. Showing or raising a window can produce synthetic mouse events
// (window under the cursor changes); those must not count as user input.
DWORD SettleAndGetInputBaseline(DWORD settleMs)
{
    const ULONGLONG end = GetTickCount64() + settleMs;
    while (GetTickCount64() < end) {
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 20, QS_ALLINPUT);
        if (!PumpMessages()) {
            PostQuitMessage(0);  // let the caller see WM_QUIT as well
            break;
        }
    }
    return LastInputTick();
}

// Waits up to timeoutMs for the process handle (if any) or a window message.
// Returns true if the process has ended.
bool WaitForProcessOrMessage(HANDLE process, DWORD timeoutMs)
{
    const DWORD count = process ? 1 : 0;
    const DWORD result = MsgWaitForMultipleObjects(count, process ? &process : nullptr, FALSE, timeoutMs, QS_ALLINPUT);
    return process && result == WAIT_OBJECT_0;
}

// ---------------------------------------------------------------------------
// Black cover window for the full screen mode
// ---------------------------------------------------------------------------
LRESULT CALLBACK CoverWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message) {
    case WM_SETCURSOR:
        SetCursor(nullptr);  // hide the mouse pointer over the cover
        return TRUE;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, wParam, lParam);
    }
}

class CoverWindow {
public:
    ~CoverWindow()
    {
        if (window_)
            DestroyWindow(window_);
    }

    // visible = false creates the cover without showing it (option "Hide
    // the desktop" off): screensavers that take a picture of the screen when
    // they start (e.g. Bubbles) then see the desktop, not a black screen.
    // It is shown only for the blank screen (see ShowBlack).
    bool Create(HINSTANCE instance, bool visible)
    {
        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = CoverWindowProc;
        windowClass.hInstance = instance;
        windowClass.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        windowClass.lpszClassName = L"RandomScreensaverCover";
        RegisterClassExW(&windowClass);

        // The virtual screen spans all monitors.
        const int x = GetSystemMetrics(SM_XVIRTUALSCREEN);
        const int y = GetSystemMetrics(SM_YVIRTUALSCREEN);
        const int width = GetSystemMetrics(SM_CXVIRTUALSCREEN);
        const int height = GetSystemMetrics(SM_CYVIRTUALSCREEN);

        window_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, windowClass.lpszClassName, kAppName, WS_POPUP,
                                  x, y, width, height, nullptr, nullptr, instance, nullptr);
        if (!window_)
            return false;

        // Let the screensaver started next take the foreground (keyboard
        // focus) - needed above all when the cover stays hidden.
        AllowSetForegroundWindow(ASFW_ANY);
        if (!visible)
            return true;

        ShowWindow(window_, SW_SHOW);
        UpdateWindow(window_);
        // Being the foreground process allows the child we start to take the
        // foreground (and the keyboard focus) for its own window.
        SetForegroundWindow(window_);
        return true;
    }

    // Tries to bring the cover to the very top. Note: Windows allows this
    // only while this process may set the foreground window - which is no
    // longer the case once a child screensaver has taken the foreground.
    // That is why the cover is never moved away from the top (see PlaceBelow).
    void Raise()
    {
        if (!window_)
            return;
        SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        SetForegroundWindow(window_);
    }

    // Places the cover directly behind the given screensaver window. The
    // cover can never hide that screensaver (even one whose window is not
    // "topmost"), but stays above all other windows - so when the screensaver
    // ends, the black cover is visible and not the desktop. Moving a window
    // *down* needs no foreground rights.
    void PlaceBelow(HWND top)
    {
        if (window_ && top)
            SetWindowPos(window_, top, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    // Shows a cover that was created hidden (see Create), e.g. for the blank screen.
    void ShowBlack()
    {
        if (window_ && !IsWindowVisible(window_))
            ShowWindow(window_, SW_SHOW);
    }

private:
    HWND window_ = nullptr;
};

// ---------------------------------------------------------------------------
// Keyboard watch for the full screen mode
// ---------------------------------------------------------------------------
// After switching, the new screensaver may not get the keyboard focus:
// Windows only lets a process take the foreground under certain conditions,
// and a screensaver started by a background process does not meet them.
// Such a screensaver would not notice a key press. A low-level keyboard hook
// (on its own thread, so it always answers quickly) notices every key press
// and ends the screensaver - just like any screensaver should.
class KeyboardWatch {
public:
    KeyboardWatch()
    {
        pressed_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        ready_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        instance_ = this;
        thread_ = CreateThread(nullptr, 0, ThreadProc, this, 0, &threadId_);
        if (thread_ && ready_)
            WaitForSingleObject(ready_, 2000);  // message queue and hook are set up
    }

    ~KeyboardWatch()
    {
        if (thread_) {
            PostThreadMessageW(threadId_, WM_QUIT, 0, 0);
            WaitForSingleObject(thread_, 2000);
            CloseHandle(thread_);
        }
        instance_ = nullptr;
        if (ready_)
            CloseHandle(ready_);
        if (pressed_)
            CloseHandle(pressed_);
    }

    KeyboardWatch(const KeyboardWatch&) = delete;
    KeyboardWatch& operator=(const KeyboardWatch&) = delete;

    bool KeyPressed() const { return pressed_ && WaitForSingleObject(pressed_, 0) == WAIT_OBJECT_0; }

private:
    static LRESULT CALLBACK HookProc(int code, WPARAM wParam, LPARAM lParam)
    {
        if (code == HC_ACTION && (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN) && instance_)
            SetEvent(instance_->pressed_);
        return CallNextHookEx(nullptr, code, wParam, lParam);
    }

    static DWORD WINAPI ThreadProc(LPVOID param)
    {
        auto* self = static_cast<KeyboardWatch*>(param);
        MSG message;
        PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE);  // creates the message queue
        HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, HookProc, GetModuleHandleW(nullptr), 0);
        if (!hook)
            DebugLog(L"Keyboard hook not available (error %lu)", GetLastError());
        SetEvent(self->ready_);
        while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        }
        if (hook)
            UnhookWindowsHookEx(hook);
        return 0;
    }

    static KeyboardWatch* instance_;
    HANDLE pressed_ = nullptr;
    HANDLE ready_ = nullptr;
    HANDLE thread_ = nullptr;
    DWORD threadId_ = 0;
};

KeyboardWatch* KeyboardWatch::instance_ = nullptr;

// Shows only the black cover until the user does something.
int RunBlankUntilInput(CoverWindow& cover, const KeyboardWatch& keyboard)
{
    DebugLog(L"Nothing (left) to show - blank screen");
    cover.ShowBlack();
    cover.Raise();
    const DWORD baseline = SettleAndGetInputBaseline(kGapSettleMs);
    for (;;) {
        WaitForProcessOrMessage(nullptr, kPollMs);
        if (!PumpMessages() || InputSince(baseline) || keyboard.KeyPressed())
            return 0;
    }
}

// ---------------------------------------------------------------------------
// Preview coordination
// ---------------------------------------------------------------------------
// The Windows dialog may end a preview in different ways: it terminates the
// preview process, closes the preview's window, or simply starts the next
// preview into the same window. In every case exactly one preview may draw
// into that window - two previews fighting over it cause heavy flicker.
// The helpers below make sure that
//   - only the newest RandomScreensaver preview instance per window lives,
//   - leftovers of earlier previews are removed when a preview starts,
//   - a preview ends as soon as another preview takes over the window,
//   - a preview ends when its screensaver was closed from outside (instead
//     of starting the next random one).

DWORD WindowProcessId(HWND window)
{
    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    return processId;
}

struct ChildWindowList {
    HWND parent = nullptr;
    std::vector<HWND> windows;
};

BOOL CALLBACK CollectDirectChild(HWND window, LPARAM param)
{
    auto* list = reinterpret_cast<ChildWindowList*>(param);
    if (GetAncestor(window, GA_PARENT) == list->parent)
        list->windows.push_back(window);
    return TRUE;
}

// Direct child windows of the preview window (from any process).
std::vector<HWND> DirectChildren(HWND parent)
{
    ChildWindowList list;
    list.parent = parent;
    EnumChildWindows(parent, CollectDirectChild, reinterpret_cast<LPARAM>(&list));
    return list.windows;
}

// True if the process runs a .scr file.
bool IsScreensaverProcess(DWORD processId)
{
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId);
    if (!process)
        return false;
    wchar_t path[MAX_PATH * 2] = {};
    DWORD length = static_cast<DWORD>(sizeof(path) / sizeof(path[0]));
    const bool ok = QueryFullProcessImageNameW(process, 0, path, &length) != FALSE;
    CloseHandle(process);
    const std::wstring name = ToLower(std::wstring(path, ok ? length : 0));
    return name.size() > 4 && name.compare(name.size() - 4, 4, L".scr") == 0;
}

// Makes sure only the newest preview instance per preview window runs.
//
// A named shared counter ("generation") is incremented by every new
// instance; an instance whose own number is no longer the current one has
// been superseded and ends. A named mutex is held while an instance runs,
// so the new instance can wait until the old one has really finished
// (and removed its screensaver) before it starts its own.
class PreviewInstanceGuard {
public:
    explicit PreviewInstanceGuard(HWND parent)
    {
        const std::wstring suffix = std::to_wstring(reinterpret_cast<UINT_PTR>(parent));
        const std::wstring mappingName = L"Local\\RandomScreensaver.PreviewGeneration." + suffix;
        const std::wstring mutexName = L"Local\\RandomScreensaver.PreviewOwner." + suffix;

        mapping_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(LONG),
                                      mappingName.c_str());
        if (mapping_)
            generation_ = static_cast<volatile LONG*>(MapViewOfFile(mapping_, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(LONG)));
        if (generation_)
            myGeneration_ = InterlockedIncrement(generation_);  // tells older instances to end

        mutex_ = CreateMutexW(nullptr, FALSE, mutexName.c_str());
        if (mutex_) {
            const DWORD result = WaitForSingleObject(mutex_, 5000);
            owned_ = result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
            if (!owned_)
                DebugLog(L"Previous preview instance did not end in time");
        }
    }

    ~PreviewInstanceGuard()
    {
        if (owned_)
            ReleaseMutex(mutex_);
        if (mutex_)
            CloseHandle(mutex_);
        if (generation_)
            UnmapViewOfFile(const_cast<LONG*>(generation_));
        if (mapping_)
            CloseHandle(mapping_);
    }

    PreviewInstanceGuard(const PreviewInstanceGuard&) = delete;
    PreviewInstanceGuard& operator=(const PreviewInstanceGuard&) = delete;

    // True once a newer preview instance was started for the same window.
    bool Superseded() const { return generation_ && *generation_ != myGeneration_; }

private:
    HANDLE mapping_ = nullptr;
    volatile LONG* generation_ = nullptr;
    LONG myGeneration_ = 0;
    HANDLE mutex_ = nullptr;
    bool owned_ = false;
};

// Watches the child windows of the preview window.
class PreviewWindowWatch {
public:
    explicit PreviewWindowWatch(HWND parent) : parent_(parent), dialogProcessId_(WindowProcessId(parent)) {}

    // Removes windows that earlier previews left in the preview window
    // (e.g. a screensaver whose controlling process was killed). Windows of
    // the dialog itself are never touched.
    void RemoveLeftovers()
    {
        std::vector<HWND> leftovers;
        for (HWND window : DirectChildren(parent_)) {
            if (IsForeignProcess(WindowProcessId(window))) {
                leftovers.push_back(window);
                PostMessageW(window, WM_CLOSE, 0, 0);
            }
        }
        if (leftovers.empty())
            return;
        DebugLog(L"Closing %u leftover preview window(s)", static_cast<unsigned>(leftovers.size()));

        // Give them a moment; screensavers that do not react are terminated.
        const ULONGLONG end = GetTickCount64() + 1500;
        while (GetTickCount64() < end && AnyAlive(leftovers))
            Sleep(50);
        for (HWND window : leftovers) {
            if (!IsWindow(window))
                continue;
            const DWORD processId = WindowProcessId(window);
            if (!IsScreensaverProcess(processId))
                continue;
            if (HANDLE process = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, processId)) {
                DebugLog(L"Terminating leftover preview process %lu", processId);
                TerminateProcess(process, 0);
                WaitForSingleObject(process, 1000);
                CloseHandle(process);
            }
        }
    }

    // Remembers the windows that exist now; they are ignored later.
    void TakeBaseline()
    {
        const std::vector<HWND> windows = DirectChildren(parent_);
        baseline_.assign(windows.begin(), windows.end());
    }

    // Our own screensaver processes are of course not "foreign".
    void AddOwnProcess(DWORD processId) { ownProcesses_.push_back(processId); }

    // True if another process has started drawing into the preview window.
    bool ForeignPreviewAppeared() const
    {
        for (HWND window : DirectChildren(parent_)) {
            if (std::find(baseline_.begin(), baseline_.end(), window) != baseline_.end())
                continue;
            if (IsForeignProcess(WindowProcessId(window)))
                return true;
        }
        return false;
    }

private:
    bool IsForeignProcess(DWORD processId) const
    {
        return processId != 0 && processId != dialogProcessId_ && processId != GetCurrentProcessId() &&
               std::find(ownProcesses_.begin(), ownProcesses_.end(), processId) == ownProcesses_.end();
    }

    static bool AnyAlive(const std::vector<HWND>& windows)
    {
        for (HWND window : windows) {
            if (IsWindow(window))
                return true;
        }
        return false;
    }

    HWND parent_;
    DWORD dialogProcessId_;
    std::vector<HWND> baseline_;
    std::vector<DWORD> ownProcesses_;
};

// ---------------------------------------------------------------------------
// Static preview picture (used when no live preview is possible/wanted)
// ---------------------------------------------------------------------------
constexpr UINT_PTR kStopCheckTimer = 1;

// Set while the static preview runs: returns true when it must end.
std::function<bool()>* g_staticPreviewStop = nullptr;

LRESULT CALLBACK StaticPreviewProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message) {
    case WM_TIMER:
        if (wParam == kStopCheckTimer && g_staticPreviewStop && (*g_staticPreviewStop)())
            DestroyWindow(window);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(window, &paint);
        RECT client;
        GetClientRect(window, &client);
        FillRect(dc, &client, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));

        const int width = client.right - client.left;
        const int height = client.bottom - client.top;

        // A die showing five - the symbol for "random".
        const int size = std::max(12, std::min(width, height) / 2);
        const int left = (width - size) / 2;
        const int top = (height - size) / 2 - height / 10;
        HBRUSH faceBrush = CreateSolidBrush(RGB(30, 90, 168));
        HGDIOBJ oldBrush = SelectObject(dc, faceBrush);
        HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
        RoundRect(dc, left, top, left + size, top + size, size / 4, size / 4);

        SelectObject(dc, GetStockObject(WHITE_BRUSH));
        const int pip = std::max(2, size / 7);
        const int positions[5][2] = {{1, 1}, {3, 1}, {2, 2}, {1, 3}, {3, 3}};
        for (const auto& position : positions) {
            const int cx = left + size * position[0] / 4;
            const int cy = top + size * position[1] / 4;
            Ellipse(dc, cx - pip / 2, cy - pip / 2, cx + pip / 2 + 1, cy + pip / 2 + 1);
        }
        SelectObject(dc, oldPen);
        SelectObject(dc, oldBrush);
        DeleteObject(faceBrush);

        // Program name below the die.
        HFONT font = CreateFontW(-std::max(9, height / 10), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                 DEFAULT_PITCH, L"Segoe UI");
        HGDIOBJ oldFont = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(220, 220, 220));
        RECT textRect = {0, top + size + height / 20, width, height};
        DrawTextW(dc, L"Random", -1, &textRect, DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, oldFont);
        DeleteObject(font);

        EndPaint(window, &paint);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, wParam, lParam);
    }
}

int RunStaticPreview(HINSTANCE instance, HWND parent, std::function<bool()> mustStop)
{
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = StaticPreviewProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = L"RandomScreensaverPreview";
    RegisterClassExW(&windowClass);

    RECT rect;
    GetClientRect(parent, &rect);
    HWND window = CreateWindowExW(0, windowClass.lpszClassName, kAppName, WS_CHILD | WS_VISIBLE, 0, 0,
                                  rect.right - rect.left, rect.bottom - rect.top, parent, nullptr, instance, nullptr);
    if (!window)
        return 1;

    // The window ends when the dialog closes it, when the dialog itself is
    // destroyed, or when the timer finds that another preview took over.
    g_staticPreviewStop = &mustStop;
    SetTimer(window, kStopCheckTimer, kPollMs * 2, nullptr);

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    g_staticPreviewStop = nullptr;
    return 0;
}

}  // namespace

// ---------------------------------------------------------------------------
// /s
// ---------------------------------------------------------------------------
int RunFullScreen(HINSTANCE instance)
{
    const Settings settings = Settings::Load();
    Picker picker(CollectCandidates(settings), settings.avoidRepeat, settings.lastSaver);
    const ULONGLONG switchMs = settings.rotate ? static_cast<ULONGLONG>(settings.rotateMinutes) * 60 * 1000 : 0;

    // "Hide the desktop" on:  black cover, always directly behind the running
    //                         screensaver - so between two screensavers the
    //                         screen is black, and screensavers that take a
    //                         picture of the screen (e.g. Bubbles) see black.
    // "Hide the desktop" off: the cover stays hidden; such screensavers see
    //                         the desktop, as when Windows starts them.
    // Switching always closes the current screensaver first and then starts
    // the next one, so the next one never "sees" its predecessor.
    const bool hideDesktop = settings.hideDesktop;

    CoverWindow cover;
    cover.Create(instance, hideDesktop);
    KeyboardWatch keyboard;
    auto current = std::make_unique<ChildSaver>();
    std::wstring currentKey;
    std::wstring avoidKey;  // screensaver that was just switched away from

    DWORD gapInput = SettleAndGetInputBaseline(kStartSettleMs);
    for (;;) {
        // Input while no screensaver was visible ends everything.
        if (!PumpMessages() || InputSince(gapInput) || keyboard.KeyPressed())
            return 0;

        const std::optional<ScreensaverInfo> next = picker.Next(avoidKey);
        avoidKey.clear();
        if (!next)
            return RunBlankUntilInput(cover, keyboard);

        if (!current->Start(next->path, L"/s")) {
            picker.Remove(next->key);
            continue;
        }
        currentKey = next->key;

        DWORD launchInput = LastInputTick();
        ULONGLONG started = GetTickCount64();
        HWND coveredWindow = nullptr;  // screensaver window the cover sits behind
        bool remembered = false;       // stored as "last" only once it proved to work

        for (;;) {
            const bool ended = WaitForProcessOrMessage(current->Handle(), kPollMs);
            if (!PumpMessages())
                return 0;  // destructors end the screensaver
            if (keyboard.KeyPressed()) {
                DebugLog(L"Key pressed - exiting");
                return 0;
            }
            const ULONGLONG elapsed = GetTickCount64() - started;

            if (ended) {
                current->Release();
                if (InputSince(launchInput)) {
                    DebugLog(L"%s ended after user input - exiting", currentKey.c_str());
                    return 0;
                }
                if (elapsed < kMinHealthyRunMs) {
                    DebugLog(L"%s ended after %llu ms without input - skipping it", currentKey.c_str(), elapsed);
                    picker.Remove(currentKey);
                }
                break;  // with "Hide the desktop" the black cover is visible now
            }

            // Keep the black cover directly behind the screensaver's window.
            if (hideDesktop) {
                const HWND mainWindow = current->MainWindow();
                if (mainWindow && mainWindow != coveredWindow) {
                    cover.PlaceBelow(mainWindow);
                    coveredWindow = mainWindow;
                }
            }

            if (!remembered && elapsed >= kMinHealthyRunMs) {
                Settings::SaveLastScreensaver(currentKey);
                remembered = true;
            }

            // Time to switch? Close the current one; the outer loop starts
            // another one (not the same again, if there is any alternative).
            if (switchMs && elapsed >= switchMs) {
                DebugLog(L"Switching after %llu ms", elapsed);
                current->Close(nullptr, kCloseGraceMs);
                avoidKey = currentKey;
                break;
            }
        }
        gapInput = SettleAndGetInputBaseline(kGapSettleMs);
    }
}

// ---------------------------------------------------------------------------
// /p <hwnd>
// ---------------------------------------------------------------------------
int RunPreview(HINSTANCE instance, HWND parent)
{
    if (!IsWindow(parent))
        return 1;

    // Only the newest preview instance for this window may run.
    PreviewInstanceGuard guard(parent);
    if (guard.Superseded())
        return 0;

    PreviewWindowWatch watch(parent);
    watch.RemoveLeftovers();
    watch.TakeBaseline();

    // Conditions that end the preview immediately.
    std::function<bool()> mustStop = [&]() {
        if (!IsWindow(parent))
            return true;  // the dialog has closed
        if (guard.Superseded()) {
            DebugLog(L"Preview superseded by a newer instance");
            return true;
        }
        if (watch.ForeignPreviewAppeared()) {
            DebugLog(L"Another preview took over the window");
            return true;
        }
        return false;
    };

    const Settings settings = Settings::Load();
    if (!settings.livePreview)
        return RunStaticPreview(instance, parent, mustStop);

    Picker picker(CollectCandidates(settings), settings.avoidRepeat, settings.lastSaver);
    ChildSaver child;
    const std::wstring args = L"/p " + std::to_wstring(reinterpret_cast<UINT_PTR>(parent));

    for (;;) {
        if (mustStop())
            return 0;

        const std::optional<ScreensaverInfo> next = picker.Next();
        if (!next)
            return RunStaticPreview(instance, parent, mustStop);

        if (!child.Start(next->path, args)) {
            picker.Remove(next->key);
            continue;
        }
        watch.AddOwnProcess(child.ProcessId());
        const ULONGLONG started = GetTickCount64();
        bool showedWindow = false;

        for (;;) {
            const bool ended = WaitForProcessOrMessage(child.Handle(), kPollMs);
            if (!PumpMessages() || mustStop()) {
                child.Kill();
                return 0;
            }
            const ULONGLONG elapsed = GetTickCount64() - started;

            if (ended) {
                child.Release();
                if (showedWindow || elapsed >= kMinHealthyRunMs) {
                    // It worked and was then closed by the dialog (the
                    // dialog switched to another screensaver): end too,
                    // instead of starting the next random one.
                    DebugLog(L"%s preview was closed from outside - ending", next->key.c_str());
                    return 0;
                }
                DebugLog(L"%s does not support the preview - skipping it", next->key.c_str());
                picker.Remove(next->key);
                break;
            }

            if (!showedWindow && child.HasVisibleWindow(parent))
                showedWindow = true;

            // With switching enabled, the preview demonstrates it as well.
            if (settings.rotate && picker.Size() > 1 && elapsed >= kPreviewSwitchMs) {
                child.Close(parent, kCloseGraceMs);
                break;
            }
        }
    }
}

}  // namespace fsbrs
