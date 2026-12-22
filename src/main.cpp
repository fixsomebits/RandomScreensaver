// SPDX-License-Identifier: GPL-3.0-or-later
// RandomScreensaver - Copyright (C) 2026 Markus Debus
//
// main.cpp - Entry point and command line handling.
//
// Windows starts a screensaver (.scr = renamed .exe) with these arguments:
//   /s            run full screen (also "Preview" in the Windows dialog)
//   /p <hwnd>     draw the small preview into the given window
//   /c[:<hwnd>]   show the settings dialog (owner window optional)
//   (none)        show the settings dialog (e.g. "Configure" in Explorer)
//   /a <hwnd>     change password - Windows 9x only, ignored here
// Upper/lower case, "-" instead of "/" and "/p:<hwnd>" are accepted too.
//
// scrnsave.lib is deliberately not used: it would create its own full screen
// window, whereas this program delegates the actual drawing to another
// screensaver process.

#include "Common.h"
#include "ConfigDialog.h"
#include "SaverModes.h"

#include <shellapi.h>

#include <cwchar>
#include <string>

namespace {

enum class Mode { Config, FullScreen, Preview, Ignore };

struct CommandLine {
    Mode mode = Mode::Config;
    HWND window = nullptr;  // preview parent or dialog owner
};

HWND ParseWindowHandle(const wchar_t* text)
{
    if (!text || !*text)
        return nullptr;
    // Windows passes the handle as unsigned decimal number.
    const unsigned long long value = std::wcstoull(text, nullptr, 10);
    return reinterpret_cast<HWND>(static_cast<UINT_PTR>(value));
}

CommandLine ParseCommandLine()
{
    CommandLine result;
    int count = 0;
    LPWSTR* args = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!args)
        return result;

    if (count > 1) {
        const wchar_t* option = args[1];
        if (*option == L'/' || *option == L'-')
            ++option;

        // Handle may follow directly ("/p:123", "/c:123") or as next argument.
        const wchar_t* handleText = option[0] ? option + 1 : option;
        if (*handleText == L':')
            ++handleText;
        if (!*handleText && count > 2)
            handleText = args[2];

        switch (towlower(option[0])) {
        case L's':
            result.mode = Mode::FullScreen;
            break;
        case L'p':
        case L'l':  // "/l" is an old alias for the preview
            result.mode = Mode::Preview;
            result.window = ParseWindowHandle(handleText);
            break;
        case L'c':
            result.mode = Mode::Config;
            result.window = ParseWindowHandle(handleText);
            break;
        case L'a':
            result.mode = Mode::Ignore;
            break;
        default:
            result.mode = Mode::Config;
            break;
        }
    }

    LocalFree(args);
    return result;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int)
{
    const CommandLine commandLine = ParseCommandLine();

    switch (commandLine.mode) {
    case Mode::FullScreen:
        fsbrs::DebugLog(L"Mode: full screen");
        return fsbrs::RunFullScreen(instance);

    case Mode::Preview:
        fsbrs::DebugLog(L"Mode: preview");
        return fsbrs::RunPreview(instance, commandLine.window);

    case Mode::Ignore:
        return 0;

    case Mode::Config:
    default: {
        // An owner window that does not exist (any more) is ignored.
        HWND owner = (commandLine.window && IsWindow(commandLine.window)) ? commandLine.window : nullptr;
        return fsbrs::RunConfigDialog(instance, owner);
    }
    }
}
