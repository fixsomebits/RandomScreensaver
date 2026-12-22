// SPDX-License-Identifier: GPL-3.0-or-later
// RandomScreensaver - Copyright (C) 2026 Markus Debus
//
// Common.cpp - Implementation of the shared helpers.

#include "Common.h"

#include <cstdarg>
#include <cstdio>
#include <cwchar>
#include <vector>

namespace fsbrs {

std::wstring ToLower(std::wstring text)
{
    if (!text.empty())
        CharLowerBuffW(text.data(), static_cast<DWORD>(text.size()));
    return text;
}

std::wstring FileNameOf(const std::wstring& path)
{
    const size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? path : path.substr(pos + 1);
}

std::wstring DirectoryOf(const std::wstring& path)
{
    const size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? std::wstring() : path.substr(0, pos);
}

std::wstring GetOwnModulePath()
{
    // The path may be longer than MAX_PATH, so grow the buffer until it fits.
    std::vector<wchar_t> buffer(MAX_PATH);
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0)
            return {};
        if (length < buffer.size())
            return std::wstring(buffer.data(), length);
        buffer.resize(buffer.size() * 2);
    }
}

std::wstring LoadResString(HINSTANCE module, UINT id)
{
    wchar_t buffer[512] = {};
    const int length = LoadStringW(module, id, buffer, static_cast<int>(sizeof(buffer) / sizeof(buffer[0])));
    return length > 0 ? std::wstring(buffer, static_cast<size_t>(length)) : std::wstring();
}

bool LaunchDetached(const std::wstring& path, const std::wstring& args)
{
    // CreateProcessW may modify the command line buffer, so it must be writable.
    std::wstring commandLine = L"\"" + path + L"\"";
    if (!args.empty())
        commandLine += L" " + args;

    const std::wstring workingDirectory = DirectoryOf(path);

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(path.c_str(), commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        workingDirectory.empty() ? nullptr : workingDirectory.c_str(), &startup, &process)) {
        DebugLog(L"LaunchDetached failed for %s (error %lu)", commandLine.c_str(), GetLastError());
        return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

void DebugLog(const wchar_t* format, ...)
{
    wchar_t message[1024];
    va_list args;
    va_start(args, format);
    _vsnwprintf_s(message, _countof(message), _TRUNCATE, format, args);
    va_end(args);

    std::wstring line = L"[RandomScreensaver] ";
    line += message;
    line += L"\n";
    OutputDebugStringW(line.c_str());

#ifdef FSBRS_FILE_LOG
    // Test builds only (-DCCRS_FILE_LOG): additionally append to a log file.
    wchar_t path[MAX_PATH];
    if (GetTempPathW(MAX_PATH, path)) {
        std::wstring file = std::wstring(path) + L"RandomScreensaver.log";
        if (FILE* log = _wfopen(file.c_str(), L"a")) {
            fwprintf(log, L"%lu %ls", GetTickCount(), line.c_str());
            fclose(log);
        }
    }
#endif
}

}  // namespace fsbrs
