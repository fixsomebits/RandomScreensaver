// SPDX-License-Identifier: GPL-3.0-or-later
// RandomScreensaver - Copyright (C) 2026 Markus Debus
//
// Lang.h - Texts of the settings dialog in 16 European languages.

#pragma once

namespace fsbrs {

enum StringId {
    S_CAPTION, S_VERSION, S_NO_WARRANTY, S_G_LANGUAGE, S_LANG_AUTO,
    S_CANCEL, S_INTRO, S_SELECT_ALL, S_SELECT_NONE, S_PREVIEW,
    S_SETTINGS, S_TEST_RANDOM, S_COL_NAME, S_COL_FILE, S_COUNT,
    S_NONE_FOUND, S_NONE_CHECKED, S_G_OPTIONS, S_MINUTES, S_ROTATE,
    S_AVOID_REPEAT, S_LIVE_PREVIEW, S_HIDE_DESKTOP, S_MSG_SELECT, S_MSG_INTERVAL,
    S_MSG_SAVE, S_TIP_LIST, S_TIP_SELECT_ALL, S_TIP_SELECT_NONE, S_TIP_PREVIEW,
    S_TIP_SETTINGS, S_TIP_TEST_RANDOM, S_TIP_ROTATE, S_TIP_MINUTES, S_TIP_AVOID_REPEAT,
    S_TIP_LIVE_PREVIEW, S_TIP_HIDE_DESKTOP, S_TIP_LANGUAGE,
    S__COUNT
};

struct LanguageInfo {
    const wchar_t* code;  // "en", "de", ... (registry value "Language")
    const wchar_t* name;  // name of the language in that language
};

// All languages, sorted by name.
const LanguageInfo* LanguageList(int* count);

// Selects a language by its code; anything else (e.g. "auto") = Windows display language,
// or English if that is not available.
void SetLanguage(const wchar_t* code);

// Text in the selected language.
const wchar_t* Tr(StringId id);

}  // namespace fsbrs
