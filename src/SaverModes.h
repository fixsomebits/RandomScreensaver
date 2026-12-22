// SPDX-License-Identifier: GPL-3.0-or-later
// RandomScreensaver - Copyright (C) 2026 Markus Debus
//
// SaverModes.h - The two "running" modes of the screensaver.

#pragma once

#include <windows.h>

namespace fsbrs {

// "/s" - full screen mode, started by Windows after the idle timeout.
// Picks a random screensaver, runs it with "/s" and waits until it ends.
int RunFullScreen(HINSTANCE instance);

// "/p <hwnd>" - small preview in the Windows "Screen Saver Settings" dialog.
// Starts a random screensaver with "/p <hwnd>" (or draws a static picture).
int RunPreview(HINSTANCE instance, HWND parent);

}  // namespace fsbrs
