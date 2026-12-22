// SPDX-License-Identifier: GPL-3.0-or-later
// RandomScreensaver - Copyright (C) 2026 Markus Debus
//
// Lang.cpp - Language tables and selection.
//
// The texts of each language are in lang_<code>.inc (UTF-8 with BOM). A text
// that is missing in a language falls back to English.

#include "Lang.h"

#include <windows.h>

#include <cwchar>
#include <iterator>

namespace fsbrs {
namespace {

struct Entry {
    StringId id;
    const wchar_t* text;
};

const Entry kCs[] = {
#include "lang_cs.inc"
};
const Entry kDa[] = {
#include "lang_da.inc"
};
const Entry kDe[] = {
#include "lang_de.inc"
};
const Entry kEn[] = {
#include "lang_en.inc"
};
const Entry kEs[] = {
#include "lang_es.inc"
};
const Entry kFi[] = {
#include "lang_fi.inc"
};
const Entry kFr[] = {
#include "lang_fr.inc"
};
const Entry kIt[] = {
#include "lang_it.inc"
};
const Entry kNb[] = {
#include "lang_nb.inc"
};
const Entry kNl[] = {
#include "lang_nl.inc"
};
const Entry kPl[] = {
#include "lang_pl.inc"
};
const Entry kPt[] = {
#include "lang_pt.inc"
};
const Entry kRo[] = {
#include "lang_ro.inc"
};
const Entry kRu[] = {
#include "lang_ru.inc"
};
const Entry kSv[] = {
#include "lang_sv.inc"
};
const Entry kUk[] = {
#include "lang_uk.inc"
};

struct Language {
    LanguageInfo info;
    WORD primaryId;
    const Entry* texts;
    size_t count;
};

#define TEXTS(array) array, std::size(array)
const Language kLanguages[] = {
    {{L"cs", L"\u010Ce\u0161tina"}, LANG_CZECH, TEXTS(kCs)},
    {{L"da", L"Dansk"}, LANG_DANISH, TEXTS(kDa)},
    {{L"de", L"Deutsch"}, LANG_GERMAN, TEXTS(kDe)},
    {{L"en", L"English"}, LANG_ENGLISH, TEXTS(kEn)},
    {{L"es", L"Espa\u00F1ol"}, LANG_SPANISH, TEXTS(kEs)},
    {{L"fr", L"Fran\u00E7ais"}, LANG_FRENCH, TEXTS(kFr)},
    {{L"it", L"Italiano"}, LANG_ITALIAN, TEXTS(kIt)},
    {{L"nl", L"Nederlands"}, LANG_DUTCH, TEXTS(kNl)},
    {{L"nb", L"Norsk"}, LANG_NORWEGIAN, TEXTS(kNb)},
    {{L"pl", L"Polski"}, LANG_POLISH, TEXTS(kPl)},
    {{L"pt", L"Portugu\u00EAs"}, LANG_PORTUGUESE, TEXTS(kPt)},
    {{L"ro", L"Rom\u00E2n\u0103"}, LANG_ROMANIAN, TEXTS(kRo)},
    {{L"fi", L"Suomi"}, LANG_FINNISH, TEXTS(kFi)},
    {{L"sv", L"Svenska"}, LANG_SWEDISH, TEXTS(kSv)},
    {{L"ru", L"\u0420\u0443\u0441\u0441\u043A\u0438\u0439"}, LANG_RUSSIAN, TEXTS(kRu)},
    {{L"uk", L"\u0423\u043A\u0440\u0430\u0457\u043D\u0441\u044C\u043A\u0430"}, LANG_UKRAINIAN, TEXTS(kUk)},
};
#undef TEXTS

const wchar_t* g_texts[S__COUNT] = {};

}  // namespace

const LanguageInfo* LanguageList(int* count)
{
    static LanguageInfo list[std::size(kLanguages)];
    for (size_t i = 0; i < std::size(kLanguages); ++i)
        list[i] = kLanguages[i].info;
    if (count)
        *count = static_cast<int>(std::size(kLanguages));
    return list;
}

void SetLanguage(const wchar_t* code)
{
    const Language* selected = nullptr;
    for (const Language& language : kLanguages)
        if (code && _wcsicmp(code, language.info.code) == 0)
            selected = &language;
    if (!selected) {
        const WORD primaryId = PRIMARYLANGID(GetUserDefaultUILanguage());
        for (const Language& language : kLanguages)
            if (language.primaryId == primaryId)
                selected = &language;
    }

    for (const Entry& entry : kEn)
        g_texts[entry.id] = entry.text;
    if (selected)
        for (size_t i = 0; i < selected->count; ++i)
            g_texts[selected->texts[i].id] = selected->texts[i].text;
}

const wchar_t* Tr(StringId id)
{
    if (id < 0 || id >= S__COUNT)
        return L"";
    if (!g_texts[id])
        SetLanguage(L"");
    return g_texts[id] ? g_texts[id] : L"";
}

}  // namespace fsbrs
