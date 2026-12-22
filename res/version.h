// SPDX-License-Identifier: GPL-3.0-or-later
// RandomScreensaver - Copyright (C) 2026 Markus Debus
//
// version.h - Single place for the program version.
//
// File version and product version are always identical. Increase both
// together by changing the numbers below; everything else (version resource,
// About text in the settings dialog) is derived from these macros.

#pragma once

#define FSBRS_VER_MAJOR 1
#define FSBRS_VER_MINOR 4
#define FSBRS_VER_PATCH 2
#define FSBRS_VER_BUILD 0

// Numeric form for FILEVERSION / PRODUCTVERSION in the .rc file.
#define FSBRS_VERSION_NUMBERS FSBRS_VER_MAJOR, FSBRS_VER_MINOR, FSBRS_VER_PATCH, FSBRS_VER_BUILD

// String forms. Kept as literals because rc.exe does not reliably support
// string concatenation of stringized macros.
#define FSBRS_VERSION_STRING  "1.4.2.0"
#define FSBRS_VERSION_WSTRING L"1.4.2"

#define FSBRS_COPYRIGHT_STRING  "(c) 2026 Markus Debus"
#define FSBRS_COPYRIGHT_WSTRING L"(c) 2026 Markus Debus"
