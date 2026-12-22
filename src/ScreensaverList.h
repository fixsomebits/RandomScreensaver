// SPDX-License-Identifier: GPL-3.0-or-later
// RandomScreensaver - Copyright (C) 2026 Markus Debus
//
// ScreensaverList.h - Finds the screensavers installed on the system.

#pragma once

#include <string>
#include <vector>

namespace fsbrs {

struct ScreensaverInfo {
    std::wstring path;         // full path, e.g. C:\Windows\System32\Bubbles.scr
    std::wstring key;          // lower-case file name, e.g. bubbles.scr (identifier)
    std::wstring displayName;  // name as shown by Windows, e.g. "Bubbles"
};

// Searches the folders Windows itself uses for screensavers:
//   1. the native system folder (System32, or Sysnative for a 32-bit build
//      running on 64-bit Windows),
//   2. SysWOW64 (32-bit screensavers on 64-bit Windows),
//   3. the Windows folder (legacy location).
// A file name found in several folders is listed only once (first wins).
// RandomScreensaver itself (and renamed copies of it) is never listed.
// The result is sorted by display name.
std::vector<ScreensaverInfo> FindScreensavers();

}  // namespace fsbrs
