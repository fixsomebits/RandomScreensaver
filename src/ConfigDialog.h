// SPDX-License-Identifier: GPL-3.0-or-later
// RandomScreensaver - Copyright (C) 2026 Markus Debus
//
// ConfigDialog.h - Settings dialog ("/c" mode).

#pragma once

#include <windows.h>

namespace fsbrs {

// Shows the modal settings dialog. owner may be nullptr.
int RunConfigDialog(HINSTANCE instance, HWND owner);

}  // namespace fsbrs
