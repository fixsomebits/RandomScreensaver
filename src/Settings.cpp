// SPDX-License-Identifier: GPL-3.0-or-later
// RandomScreensaver - Copyright (C) 2026 Markus Debus
//
// Settings.cpp - Reading and writing the settings in the registry.

#include "Settings.h"
#include "Common.h"

#include <algorithm>
#include <vector>

namespace fsbrs {
namespace {

constexpr wchar_t kValueExcluded[] = L"Excluded";
constexpr wchar_t kValueRotateEnabled[] = L"RotateEnabled";
constexpr wchar_t kValueRotateMinutes[] = L"RotateMinutes";
constexpr wchar_t kValueAvoidRepeat[] = L"AvoidRepeat";
constexpr wchar_t kValueLivePreview[] = L"LivePreview";
constexpr wchar_t kValueHideDesktop[] = L"HideDesktop";
constexpr wchar_t kValueLastScreensaver[] = L"LastScreensaver";
constexpr wchar_t kValueLanguage[] = L"Language";

DWORD ReadDword(HKEY key, const wchar_t* name, DWORD defaultValue)
{
    DWORD value = 0;
    DWORD size = sizeof(value);
    DWORD type = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&value), &size) != ERROR_SUCCESS ||
        type != REG_DWORD)
        return defaultValue;
    return value;
}

// Reads REG_SZ or REG_MULTI_SZ data as raw wide characters (always terminated).
std::vector<wchar_t> ReadRaw(HKEY key, const wchar_t* name, DWORD expectedType)
{
    DWORD type = 0;
    DWORD size = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, nullptr, &size) != ERROR_SUCCESS || type != expectedType)
        return {};

    // Two extra characters guarantee a double terminator even if the stored
    // data is not properly terminated.
    std::vector<wchar_t> buffer(size / sizeof(wchar_t) + 2, L'\0');
    if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(buffer.data()), &size) != ERROR_SUCCESS)
        return {};
    return buffer;
}

std::wstring ReadString(HKEY key, const wchar_t* name)
{
    const std::vector<wchar_t> raw = ReadRaw(key, name, REG_SZ);
    return raw.empty() ? std::wstring() : std::wstring(raw.data());
}

std::set<std::wstring> ReadMultiString(HKEY key, const wchar_t* name)
{
    std::set<std::wstring> result;
    const std::vector<wchar_t> raw = ReadRaw(key, name, REG_MULTI_SZ);
    for (const wchar_t* entry = raw.data(); !raw.empty() && *entry; entry += wcslen(entry) + 1)
        result.insert(ToLower(entry));
    return result;
}

bool WriteDword(HKEY key, const wchar_t* name, DWORD value)
{
    return RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value)) ==
           ERROR_SUCCESS;
}

bool WriteString(HKEY key, const wchar_t* name, const std::wstring& value)
{
    const DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    return RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), bytes) ==
           ERROR_SUCCESS;
}

bool WriteMultiString(HKEY key, const wchar_t* name, const std::set<std::wstring>& values)
{
    // REG_MULTI_SZ layout: "one\0two\0\0". An empty list is stored as "\0\0".
    std::wstring data;
    for (const std::wstring& value : values) {
        data += value;
        data.push_back(L'\0');
    }
    if (data.empty())
        data.push_back(L'\0');
    data.push_back(L'\0');

    const DWORD bytes = static_cast<DWORD>(data.size() * sizeof(wchar_t));
    return RegSetValueExW(key, name, 0, REG_MULTI_SZ, reinterpret_cast<const BYTE*>(data.data()), bytes) ==
           ERROR_SUCCESS;
}

HKEY OpenForWriting()
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRegistryKey, 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE,
                        nullptr, &key, nullptr) != ERROR_SUCCESS)
        return nullptr;
    return key;
}

}  // namespace

Settings Settings::Load()
{
    Settings settings;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegistryKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return settings;  // nothing stored yet: defaults

    settings.excluded = ReadMultiString(key, kValueExcluded);
    settings.rotate = ReadDword(key, kValueRotateEnabled, settings.rotate ? 1 : 0) != 0;
    settings.rotateMinutes = std::clamp(static_cast<int>(ReadDword(key, kValueRotateMinutes, settings.rotateMinutes)),
                                        kMinRotateMinutes, kMaxRotateMinutes);
    settings.avoidRepeat = ReadDword(key, kValueAvoidRepeat, settings.avoidRepeat ? 1 : 0) != 0;
    settings.livePreview = ReadDword(key, kValueLivePreview, settings.livePreview ? 1 : 0) != 0;
    settings.hideDesktop = ReadDword(key, kValueHideDesktop, settings.hideDesktop ? 1 : 0) != 0;
    settings.lastSaver = ToLower(ReadString(key, kValueLastScreensaver));
    const std::wstring language = ToLower(ReadString(key, kValueLanguage));
    if (!language.empty())
        settings.language = language;

    RegCloseKey(key);
    return settings;
}

bool Settings::Save() const
{
    HKEY key = OpenForWriting();
    if (!key)
        return false;

    bool ok = WriteMultiString(key, kValueExcluded, excluded);
    ok &= WriteDword(key, kValueRotateEnabled, rotate ? 1 : 0);
    ok &= WriteDword(key, kValueRotateMinutes,
                     static_cast<DWORD>(std::clamp(rotateMinutes, kMinRotateMinutes, kMaxRotateMinutes)));
    ok &= WriteDword(key, kValueAvoidRepeat, avoidRepeat ? 1 : 0);
    ok &= WriteDword(key, kValueLivePreview, livePreview ? 1 : 0);
    ok &= WriteDword(key, kValueHideDesktop, hideDesktop ? 1 : 0);
    ok &= WriteString(key, kValueLanguage, language);

    RegCloseKey(key);
    return ok;
}

void Settings::SaveLastScreensaver(const std::wstring& saverKey)
{
    if (HKEY key = OpenForWriting()) {
        WriteString(key, kValueLastScreensaver, saverKey);
        RegCloseKey(key);
    }
}

}  // namespace fsbrs
