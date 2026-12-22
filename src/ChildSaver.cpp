// SPDX-License-Identifier: GPL-3.0-or-later
// RandomScreensaver - Copyright (C) 2026 Markus Debus
//
// ChildSaver.cpp - Child process handling.

#include "ChildSaver.h"
#include "Common.h"

#include <vector>

namespace fsbrs {
namespace {

// Collects the windows of one process (top-level, or direct children of a parent).
struct WindowSearch {
    DWORD processId = 0;
    HWND parent = nullptr;
    bool visibleOnly = false;
    std::vector<HWND> windows;
};

BOOL CALLBACK CollectWindow(HWND window, LPARAM param)
{
    auto* search = reinterpret_cast<WindowSearch*>(param);
    DWORD owner = 0;
    GetWindowThreadProcessId(window, &owner);
    if (owner != search->processId)
        return TRUE;
    // EnumChildWindows also returns grandchildren; only direct children count.
    if (search->parent && GetAncestor(window, GA_PARENT) != search->parent)
        return TRUE;
    if (search->visibleOnly && !IsWindowVisible(window))
        return TRUE;
    search->windows.push_back(window);
    return TRUE;
}

std::vector<HWND> FindProcessWindows(DWORD processId, HWND parent, bool visibleOnly)
{
    WindowSearch search;
    search.processId = processId;
    search.parent = parent;
    search.visibleOnly = visibleOnly;
    if (parent)
        EnumChildWindows(parent, CollectWindow, reinterpret_cast<LPARAM>(&search));
    else
        EnumWindows(CollectWindow, reinterpret_cast<LPARAM>(&search));
    return search.windows;
}

}  // namespace

ChildSaver::ChildSaver()
{
    job_ = CreateJobObjectW(nullptr, nullptr);
    if (job_) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!SetInformationJobObject(job_, JobObjectExtendedLimitInformation, &limits, sizeof(limits))) {
            CloseHandle(job_);
            job_ = nullptr;
        }
    }
    if (!job_)
        DebugLog(L"Job object not available (error %lu) - continuing without", GetLastError());
}

ChildSaver::~ChildSaver()
{
    Kill();
    if (job_)
        CloseHandle(job_);  // would also kill any remaining process in the job
}

bool ChildSaver::Start(const std::wstring& path, const std::wstring& args)
{
    Kill();

    std::wstring commandLine = L"\"" + path + L"\" " + args;
    const std::wstring workingDirectory = DirectoryOf(path);

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION info{};

    // Start suspended, so the process is inside the job before it can run
    // (and before it could start further processes of its own).
    if (!CreateProcessW(path.c_str(), commandLine.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr,
                        workingDirectory.empty() ? nullptr : workingDirectory.c_str(), &startup, &info)) {
        DebugLog(L"Cannot start %s (error %lu)", commandLine.c_str(), GetLastError());
        return false;
    }

    if (job_ && !AssignProcessToJobObject(job_, info.hProcess))
        DebugLog(L"AssignProcessToJobObject failed (error %lu)", GetLastError());

    ResumeThread(info.hThread);
    CloseHandle(info.hThread);

    process_ = info.hProcess;
    processId_ = info.dwProcessId;
    DebugLog(L"Started %s (PID %lu)", commandLine.c_str(), processId_);
    return true;
}

bool ChildSaver::HasVisibleWindow(HWND parent) const
{
    return process_ && !FindProcessWindows(processId_, parent, true).empty();
}

HWND ChildSaver::MainWindow() const
{
    if (!process_)
        return nullptr;
    HWND best = nullptr;
    long long bestArea = 0;
    for (HWND window : FindProcessWindows(processId_, nullptr, true)) {
        RECT rect;
        if (!GetWindowRect(window, &rect))
            continue;
        const long long area =
            static_cast<long long>(rect.right - rect.left) * static_cast<long long>(rect.bottom - rect.top);
        if (area > bestArea) {
            bestArea = area;
            best = window;
        }
    }
    return best;
}

void ChildSaver::Close(HWND parent, DWORD graceMs)
{
    if (!process_)
        return;

    for (HWND window : FindProcessWindows(processId_, parent, false))
        PostMessageW(window, WM_CLOSE, 0, 0);

    if (WaitForSingleObject(process_, graceMs) != WAIT_OBJECT_0) {
        DebugLog(L"PID %lu did not close in time - terminating", processId_);
        Kill();
        return;
    }
    Release();
}

void ChildSaver::Kill()
{
    if (!process_)
        return;

    // TerminateJobObject also ends helper processes the screensaver started.
    if (!job_ || !TerminateJobObject(job_, 0))
        TerminateProcess(process_, 0);
    WaitForSingleObject(process_, 2000);
    Release();
}

void ChildSaver::Release()
{
    if (process_)
        CloseHandle(process_);
    process_ = nullptr;
    processId_ = 0;
}

}  // namespace fsbrs
