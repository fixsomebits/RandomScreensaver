// SPDX-License-Identifier: GPL-3.0-or-later
// RandomScreensaver - Copyright (C) 2026 Markus Debus
//
// ChildSaver.h - Runs another screensaver as a child process.
//
// The child is placed into a Windows job object with
// JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE. If RandomScreensaver ends for any
// reason (even if it is killed), Windows automatically ends the child as
// well, so no orphaned screensaver can keep running.

#pragma once

#include <windows.h>
#include <string>

namespace fsbrs {

class ChildSaver {
public:
    ChildSaver();
    ~ChildSaver();

    ChildSaver(const ChildSaver&) = delete;
    ChildSaver& operator=(const ChildSaver&) = delete;

    // Starts "path args". A child that is still running is killed first.
    bool Start(const std::wstring& path, const std::wstring& args);

    // Process handle (signaled when the child has ended), or nullptr.
    HANDLE Handle() const { return process_; }

    // Process ID of the running child, or 0.
    DWORD ProcessId() const { return processId_; }

    // True if the child owns a visible window. With parent == nullptr the
    // top-level windows are checked, otherwise the children of parent.
    bool HasVisibleWindow(HWND parent = nullptr) const;

    // The largest visible top-level window of the child (its screensaver
    // window), or nullptr if it has none (yet).
    HWND MainWindow() const;

    // Asks the child to end by posting WM_CLOSE to its windows (the polite
    // way, so it can clean up). If it is still running after graceMs
    // milliseconds, it is terminated.
    void Close(HWND parent, DWORD graceMs);

    // Terminates the child immediately.
    void Kill();

    // Forgets a child that has already ended (closes the handle).
    void Release();

private:
    HANDLE job_ = nullptr;
    HANDLE process_ = nullptr;
    DWORD processId_ = 0;
};

}  // namespace fsbrs
