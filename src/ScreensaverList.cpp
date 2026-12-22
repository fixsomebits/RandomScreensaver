// SPDX-License-Identifier: GPL-3.0-or-later
// RandomScreensaver - Copyright (C) 2026 Markus Debus
//
// ScreensaverList.cpp - Enumeration of installed screensavers.

#include "ScreensaverList.h"
#include "Common.h"
#include "resource.h"

#include <algorithm>
#include <set>

namespace fsbrs {
namespace {

// Folders to search, in order of priority.
std::vector<std::wstring> SearchFolders()
{
    std::vector<std::wstring> folders;
    wchar_t buffer[MAX_PATH] = {};

    const UINT windowsLength = GetWindowsDirectoryW(buffer, MAX_PATH);
    const std::wstring windowsFolder(buffer, windowsLength);

    // A 32-bit process on 64-bit Windows sees SysWOW64 when it opens
    // "System32" (file system redirection). The virtual folder "Sysnative"
    // gives access to the real 64-bit System32.
    BOOL isWow64 = FALSE;
    if (IsWow64Process(GetCurrentProcess(), &isWow64) && isWow64 && !windowsFolder.empty())
        folders.push_back(windowsFolder + L"\\Sysnative");

    if (const UINT length = GetSystemDirectoryW(buffer, MAX_PATH))
        folders.emplace_back(buffer, length);

    // Fails on 32-bit Windows, where there is no SysWOW64 folder.
    if (const UINT length = GetSystemWow64DirectoryW(buffer, MAX_PATH))
        folders.emplace_back(buffer, length);

    if (!windowsFolder.empty())
        folders.push_back(windowsFolder);

    return folders;
}

// Reads the screensaver name (string resource ID 1) from a .scr file without
// executing it. Works for 32-bit and 64-bit files alike, and the resource
// loader also consults the language-specific .mui file of Windows' own
// screensavers.
std::wstring ReadScreensaverName(const std::wstring& path)
{
    HMODULE module =
        LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!module)
        return {};

    std::wstring name = LoadResString(module, IDS_DESCRIPTION);
    FreeLibrary(module);

    // Trim surrounding white space; some old screensavers pad the name.
    const size_t first = name.find_first_not_of(L" \t\r\n");
    const size_t last = name.find_last_not_of(L" \t\r\n");
    return first == std::wstring::npos ? std::wstring() : name.substr(first, last - first + 1);
}

// Fallback name: file name without the ".scr" extension.
std::wstring NameFromFile(const std::wstring& fileName)
{
    const size_t dot = fileName.find_last_of(L'.');
    return dot == std::wstring::npos ? fileName : fileName.substr(0, dot);
}

bool HasScrExtension(const std::wstring& lowerFileName)
{
    // FindFirstFile("*.scr") may also match longer extensions via 8.3 short
    // names (e.g. "x.scrx"), so check the extension explicitly.
    return lowerFileName.size() > 4 && lowerFileName.compare(lowerFileName.size() - 4, 4, L".scr") == 0;
}

}  // namespace

std::vector<ScreensaverInfo> FindScreensavers()
{
    std::vector<ScreensaverInfo> result;
    std::set<std::wstring> seenKeys;

    // Never list ourselves: neither by file name nor by name (renamed copy).
    const std::wstring ownKey = ToLower(FileNameOf(GetOwnModulePath()));
    const std::wstring ownName = ToLower(LoadResString(GetModuleHandleW(nullptr), IDS_DESCRIPTION));

    for (const std::wstring& folder : SearchFolders()) {
        const std::wstring pattern = folder + L"\\*.scr";
        WIN32_FIND_DATAW data{};
        HANDLE find = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, 0);
        if (find == INVALID_HANDLE_VALUE)
            continue;

        do {
            if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                continue;

            const std::wstring fileName = data.cFileName;
            const std::wstring key = ToLower(fileName);
            if (!HasScrExtension(key) || key == ownKey || seenKeys.count(key))
                continue;

            ScreensaverInfo info;
            info.path = folder + L"\\" + fileName;
            info.key = key;
            info.displayName = ReadScreensaverName(info.path);
            if (!ownName.empty() && ToLower(info.displayName) == ownName)
                continue;  // a renamed copy of RandomScreensaver - would start itself
            if (info.displayName.empty())
                info.displayName = NameFromFile(fileName);

            seenKeys.insert(key);
            result.push_back(std::move(info));
        } while (FindNextFileW(find, &data));

        FindClose(find);
    }

    std::sort(result.begin(), result.end(), [](const ScreensaverInfo& a, const ScreensaverInfo& b) {
        return CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE, a.displayName.c_str(), -1,
                               b.displayName.c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN;
    });

    DebugLog(L"Found %u screensaver(s)", static_cast<unsigned>(result.size()));
    return result;
}

}  // namespace fsbrs
