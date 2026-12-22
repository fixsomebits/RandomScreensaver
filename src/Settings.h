// SPDX-License-Identifier: GPL-3.0-or-later
// RandomScreensaver - Copyright (C) 2026 Markus Debus
//
// Settings.h - User settings, stored per user in the registry:
//   HKEY_CURRENT_USER\Software\fixsomebits\RandomScreensaver
//
//   Value            Type          Meaning
//   ---------------  ------------  ------------------------------------------
//   Excluded         REG_MULTI_SZ  Lower-case file names of excluded savers
//   RotateEnabled    REG_DWORD     1 = switch screensaver periodically
//   RotateMinutes    REG_DWORD     Interval for switching (1..1440 minutes)
//   AvoidRepeat      REG_DWORD     1 = never pick the previous one again
//   LivePreview      REG_DWORD     1 = live preview in the Windows dialog
//   HideDesktop      REG_DWORD     1 = black background behind the screensaver
//   LastScreensaver  REG_SZ        File name of the saver shown last
//   Language         REG_SZ        Language of the dialog ("auto" = Windows language)

#pragma once

#include <set>
#include <string>

namespace fsbrs {

struct Settings {
    static constexpr int kMinRotateMinutes = 1;
    static constexpr int kMaxRotateMinutes = 1440;  // one day

    // Screensavers are identified by their lower-case file name (e.g.
    // "bubbles.scr"). An exclusion list (instead of an inclusion list) means
    // that newly installed screensavers take part automatically.
    std::set<std::wstring> excluded;

    bool rotate = false;       // switch to another screensaver periodically
    int rotateMinutes = 10;    // switching interval
    bool avoidRepeat = true;   // do not show the same screensaver twice in a row
    bool livePreview = true;   // delegate the small preview to a random screensaver
    // Keep a black cover window directly behind the running screensaver: the
    // desktop is never visible, and screensavers that show the desktop (e.g.
    // Bubbles, which takes a picture of the screen when it starts) show black.
    // When off, the cover stays hidden and such screensavers show the desktop.
    bool hideDesktop = true;
    std::wstring lastSaver;    // file name of the screensaver shown last
    std::wstring language = L"auto";  // language of the settings dialog ("de", "en", ... or "auto")

    // Loads the settings; missing values get their defaults.
    static Settings Load();

    // Saves all settings except "LastScreensaver" (see SaveLastScreensaver).
    bool Save() const;

    // Remembers the screensaver that is shown now (for "avoid repeat").
    static void SaveLastScreensaver(const std::wstring& key);
};

}  // namespace fsbrs
