// SPDX-License-Identifier: GPL-3.0-or-later
// RandomScreensaver - Copyright (C) 2026 Markus Debus
//
// resource.h - Resource identifiers shared by the .rc file and the C++ code.

#pragma once

// String ID 1 is special for screensavers: Windows reads it to show the
// screensaver's name in the "Screen Saver Settings" drop-down list.
#define IDS_DESCRIPTION        1

#define IDI_APP                100
#define IDD_CONFIG             200

#define IDC_LIST               1001
#define IDC_SELECT_ALL         1002
#define IDC_SELECT_NONE        1003
#define IDC_PREVIEW_SELECTED   1004
#define IDC_SETTINGS_SELECTED  1005
#define IDC_TEST_RANDOM        1006
#define IDC_COUNT              1007
#define IDC_ROTATE             1008
#define IDC_ROTATE_MINUTES     1009
#define IDC_ROTATE_SPIN        1010
#define IDC_ROTATE_LABEL       1011
#define IDC_AVOID_REPEAT       1012
#define IDC_LIVE_PREVIEW       1013
#define IDC_VERSION            1014
#define IDC_HIDE_DESKTOP       1015
#define IDC_INTRO              1016
#define IDC_GRP_OPTIONS        1017
#define IDC_GRP_LANGUAGE       1018
#define IDC_LANGUAGE           1019
#define IDC_LINKS              1020
#define IDC_GRP_SELECTED       1021

#ifndef IDC_STATIC
#define IDC_STATIC             (-1)
#endif
