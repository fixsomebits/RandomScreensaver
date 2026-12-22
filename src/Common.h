// SPDX-License-Identifier: GPL-3.0-or-later
// RandomScreensaver - Copyright (C) 2026 Markus Debus
//
// Common.h - Small helpers shared by all modules.

#pragma once

#include <windows.h>
#include <string>

namespace fsbrs {

// Program name, used for window classes, messages and logging.
inline constexpr wchar_t kAppName[] = L"RandomScreensaver";

// Registry key (below HKEY_CURRENT_USER) that holds the settings.
inline constexpr wchar_t kRegistryKey[] = L"Software\\fixsomebits\\RandomScreensaver";

// Returns a lower-case copy of the string (locale independent, via CharLowerBuffW).
std::wstring ToLower(std::wstring text);

// Returns the file name part of a path ("C:\\x\\y.scr" -> "y.scr").
std::wstring FileNameOf(const std::wstring& path);

// Returns the directory part of a path without trailing backslash.
std::wstring DirectoryOf(const std::wstring& path);

// Full path of the running .scr file.
std::wstring GetOwnModulePath();

// Loads a string from the string table of the given module.
std::wstring LoadResString(HINSTANCE module, UINT id);

// Starts "path args" as an independent process (used by the settings dialog
// for "Preview", "Settings..." and "Test random"). Returns false on error.
bool LaunchDetached(const std::wstring& path, const std::wstring& args);

// Writes a line to the debugger output (visible with e.g. Sysinternals DebugView).
void DebugLog(const wchar_t* format, ...);

}  // namespace fsbrs
