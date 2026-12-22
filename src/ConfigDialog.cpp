// SPDX-License-Identifier: GPL-3.0-or-later
// RandomScreensaver - Copyright (C) 2026 Markus Debus
//
// ConfigDialog.cpp - Settings dialog.
//
// Lists all installed screensavers with a check box each. Unchecked entries
// are stored as "excluded" and never chosen. Additional buttons let the user
// preview a single screensaver, open its own settings, or test the random
// mode with the current (not yet saved) choices.

#include "ConfigDialog.h"
#include "Common.h"
#include "Lang.h"
#include "ScreensaverList.h"
#include "Settings.h"
#include "resource.h"
#include "version.h"

#include <commctrl.h>
#include <shellapi.h>

#include <cwchar>
#include <iterator>
#include <string>
#include <vector>

namespace fsbrs {
namespace {

struct DialogState {
    Settings original;                    // as loaded - restored on Cancel after "Test random"
    std::vector<ScreensaverInfo> savers;  // list content (index = item lParam)
    bool initializing = true;             // suppresses change notifications while filling the list
    bool savedForTest = false;            // "Test random" had to save the settings
    std::wstring language;                // current choice in the language list
    HWND tooltip = nullptr;
    HICON iconLarge = nullptr;
    HICON iconSmall = nullptr;
};

DialogState* GetState(HWND dialog)
{
    return reinterpret_cast<DialogState*>(GetWindowLongPtrW(dialog, DWLP_USER));
}

HWND List(HWND dialog)
{
    return GetDlgItem(dialog, IDC_LIST);
}

// --- Language ---------------------------------------------------------------

struct ControlText {
    int id;
    StringId text;
};

constexpr ControlText kTexts[] = {
    {IDC_INTRO, S_INTRO},
    {IDC_SELECT_ALL, S_SELECT_ALL},
    {IDC_SELECT_NONE, S_SELECT_NONE},
    {IDC_PREVIEW_SELECTED, S_PREVIEW},
    {IDC_SETTINGS_SELECTED, S_SETTINGS},
    {IDC_TEST_RANDOM, S_TEST_RANDOM},
    {IDC_GRP_OPTIONS, S_G_OPTIONS},
    {IDC_ROTATE, S_ROTATE},
    {IDC_ROTATE_LABEL, S_MINUTES},
    {IDC_AVOID_REPEAT, S_AVOID_REPEAT},
    {IDC_LIVE_PREVIEW, S_LIVE_PREVIEW},
    {IDC_HIDE_DESKTOP, S_HIDE_DESKTOP},
    {IDC_GRP_LANGUAGE, S_G_LANGUAGE},
    {IDCANCEL, S_CANCEL},
};

constexpr ControlText kTooltips[] = {
    {IDC_LIST, S_TIP_LIST},
    {IDC_SELECT_ALL, S_TIP_SELECT_ALL},
    {IDC_SELECT_NONE, S_TIP_SELECT_NONE},
    {IDC_PREVIEW_SELECTED, S_TIP_PREVIEW},
    {IDC_SETTINGS_SELECTED, S_TIP_SETTINGS},
    {IDC_TEST_RANDOM, S_TIP_TEST_RANDOM},
    {IDC_ROTATE, S_TIP_ROTATE},
    {IDC_ROTATE_MINUTES, S_TIP_MINUTES},
    {IDC_AVOID_REPEAT, S_TIP_AVOID_REPEAT},
    {IDC_LIVE_PREVIEW, S_TIP_LIVE_PREVIEW},
    {IDC_HIDE_DESKTOP, S_TIP_HIDE_DESKTOP},
    {IDC_LANGUAGE, S_TIP_LANGUAGE},
};

// Creates the tooltips in the current language (replaces existing ones).
void CreateTooltips(HWND dialog, DialogState& state)
{
    if (state.tooltip)
        DestroyWindow(state.tooltip);
    state.tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                                    CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, dialog, nullptr,
                                    GetModuleHandleW(nullptr), nullptr);
    if (!state.tooltip)
        return;
    SendMessageW(state.tooltip, TTM_SETMAXTIPWIDTH, 0, 360);  // enables line wrapping
    SendMessageW(state.tooltip, TTM_SETDELAYTIME, TTDT_AUTOPOP, 20000);

    for (const ControlText& entry : kTooltips) {
        TTTOOLINFOW tool{};
        tool.cbSize = sizeof(tool);
        tool.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        tool.hwnd = dialog;
        tool.uId = reinterpret_cast<UINT_PTR>(GetDlgItem(dialog, entry.id));
        tool.lpszText = const_cast<wchar_t*>(Tr(entry.text));
        SendMessageW(state.tooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
    }
}

void SetColumnTitle(HWND list, int index, StringId text)
{
    LVCOLUMNW column{};
    column.mask = LVCF_TEXT;
    column.pszText = const_cast<wchar_t*>(Tr(text));
    ListView_SetColumn(list, index, &column);
}

void UpdateCount(HWND dialog, const DialogState& state);

// Sets all texts of the dialog in the current language. The choices made in
// the dialog are not touched.
void ApplyLanguage(HWND dialog, DialogState& state)
{
    SetWindowTextW(dialog, (std::wstring(L"FixSomeBits RandomScreensaver - ") + Tr(S_CAPTION)).c_str());
    for (const ControlText& entry : kTexts)
        SetDlgItemTextW(dialog, entry.id, Tr(entry.text));
    SetColumnTitle(List(dialog), 0, S_COL_NAME);
    SetColumnTitle(List(dialog), 1, S_COL_FILE);

    const std::wstring version = std::wstring(Tr(S_VERSION)) + L" " FSBRS_VERSION_WSTRING L" - " FSBRS_COPYRIGHT_WSTRING
                                 L" - GPL-3.0-or-later - " + Tr(S_NO_WARRANTY);
    SetDlgItemTextW(dialog, IDC_VERSION, version.c_str());

    // Language list: automatic first, then the languages in their own name.
    HWND combo = GetDlgItem(dialog, IDC_LANGUAGE);
    int count = 0;
    const LanguageInfo* languages = LanguageList(&count);
    int selection = 0;
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Tr(S_LANG_AUTO)));
    for (int i = 0; i < count; ++i) {
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(languages[i].name));
        if (state.language == languages[i].code)
            selection = i + 1;
    }
    SendMessageW(combo, CB_SETCURSEL, static_cast<WPARAM>(selection), 0);

    CreateTooltips(dialog, state);
    UpdateCount(dialog, state);
}

// The new language is shown at once and saved with OK (or "Test random").
void OnLanguageSelected(HWND dialog, DialogState& state)
{
    int count = 0;
    const LanguageInfo* languages = LanguageList(&count);
    const int selection = static_cast<int>(SendDlgItemMessageW(dialog, IDC_LANGUAGE, CB_GETCURSEL, 0, 0));
    state.language = (selection >= 1 && selection <= count) ? languages[selection - 1].code : L"auto";
    SetLanguage(state.language.c_str());
    ApplyLanguage(dialog, state);
}

// --- List handling ----------------------------------------------------------

void SetupListColumns(HWND list)
{
    ListView_SetExtendedListViewStyle(list, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER |
                                                LVS_EX_LABELTIP);
    RECT client;
    GetClientRect(list, &client);
    const int width = client.right - client.left - GetSystemMetrics(SM_CXVSCROLL);

    LVCOLUMNW column{};
    // The columns need a title from the start: Windows does not show a title that is
    // added later to a column created without one. Other languages: see ApplyLanguage.
    column.mask = LVCF_TEXT | LVCF_WIDTH;
    column.pszText = const_cast<wchar_t*>(Tr(S_COL_NAME));
    column.cx = width * 45 / 100;
    ListView_InsertColumn(list, 0, &column);
    column.pszText = const_cast<wchar_t*>(Tr(S_COL_FILE));
    column.cx = width - column.cx;
    ListView_InsertColumn(list, 1, &column);
}

void FillList(HWND dialog, DialogState& state)
{
    HWND list = List(dialog);
    ListView_DeleteAllItems(list);
    for (size_t i = 0; i < state.savers.size(); ++i) {
        const ScreensaverInfo& info = state.savers[i];
        LVITEMW item{};
        item.mask = LVIF_TEXT | LVIF_PARAM;
        item.iItem = static_cast<int>(i);
        item.pszText = const_cast<wchar_t*>(info.displayName.c_str());
        item.lParam = static_cast<LPARAM>(i);
        const int index = ListView_InsertItem(list, &item);
        ListView_SetItemText(list, index, 1, const_cast<wchar_t*>(info.path.c_str()));
        ListView_SetCheckState(list, index, state.original.excluded.count(info.key) ? FALSE : TRUE);
    }
    if (!state.savers.empty())
        ListView_SetItemState(list, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
}

void UpdateCount(HWND dialog, const DialogState& state)
{
    HWND list = List(dialog);
    const int total = ListView_GetItemCount(list);
    int checked = 0;
    for (int i = 0; i < total; ++i)
        checked += ListView_GetCheckState(list, i) ? 1 : 0;

    std::wstring text;
    if (state.savers.empty())
        text = Tr(S_NONE_FOUND);
    else if (checked == 0)
        text = Tr(S_NONE_CHECKED);
    else {
        wchar_t buffer[200];
        swprintf(buffer, std::size(buffer), Tr(S_COUNT), checked, total);
        text = buffer;
    }
    SetDlgItemTextW(dialog, IDC_COUNT, text.c_str());

    const bool hasItems = total > 0;
    EnableWindow(GetDlgItem(dialog, IDC_SELECT_ALL), hasItems);
    EnableWindow(GetDlgItem(dialog, IDC_SELECT_NONE), hasItems);
}

// The buttons for a single screensaver are in a group that shows the name of the
// selected one, so it is obvious whose preview and settings they open.
void UpdateSelection(HWND dialog, const DialogState& state)
{
    HWND list = List(dialog);
    LVITEMW item{};
    item.mask = LVIF_PARAM;
    item.iItem = ListView_GetNextItem(list, -1, LVNI_SELECTED);
    const bool selected = item.iItem >= 0 && ListView_GetItem(list, &item) &&
                          static_cast<size_t>(item.lParam) < state.savers.size();

    HWND group = GetDlgItem(dialog, IDC_GRP_SELECTED);
    std::wstring title;
    if (selected) {
        // Shorten long names to the width of the group.
        std::wstring name = state.savers[static_cast<size_t>(item.lParam)].displayName;
        RECT rect;
        GetClientRect(group, &rect);
        const int maxWidth = rect.right - rect.right / 8;
        HDC dc = GetDC(group);
        HGDIOBJ oldFont = SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(group, WM_GETFONT, 0, 0)));
        const auto width = [dc](const std::wstring& text) {
            SIZE size{};
            GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
            return size.cx;
        };
        if (width(name) > maxWidth) {
            while (!name.empty() && width(name + L"...") > maxWidth)
                name.pop_back();
            name += L"...";
        }
        SelectObject(dc, oldFont);
        ReleaseDC(group, dc);
        for (const wchar_t c : name)
            title += c == L'&' ? std::wstring(L"&&") : std::wstring(1, c);  // no access key
    }
    SetWindowTextW(group, title.c_str());
    EnableWindow(GetDlgItem(dialog, IDC_PREVIEW_SELECTED), selected);
    EnableWindow(GetDlgItem(dialog, IDC_SETTINGS_SELECTED), selected);
}

void CheckAll(HWND dialog, bool checked)
{
    HWND list = List(dialog);
    const int total = ListView_GetItemCount(list);
    for (int i = 0; i < total; ++i)
        ListView_SetCheckState(list, i, checked ? TRUE : FALSE);
}

// Returns the screensaver that is selected in the list, or nullptr.
const ScreensaverInfo* SelectedSaver(HWND dialog, const DialogState& state)
{
    HWND list = List(dialog);
    const int index = ListView_GetNextItem(list, -1, LVNI_SELECTED);
    if (index < 0) {
        MessageBoxW(dialog, Tr(S_MSG_SELECT), kAppName, MB_OK | MB_ICONINFORMATION);
        return nullptr;
    }
    LVITEMW item{};
    item.mask = LVIF_PARAM;
    item.iItem = index;
    ListView_GetItem(list, &item);
    const size_t saverIndex = static_cast<size_t>(item.lParam);
    return saverIndex < state.savers.size() ? &state.savers[saverIndex] : nullptr;
}

// --- Options ----------------------------------------------------------------

void UpdateRotateControls(HWND dialog)
{
    const bool enabled = IsDlgButtonChecked(dialog, IDC_ROTATE) == BST_CHECKED;
    EnableWindow(GetDlgItem(dialog, IDC_ROTATE_MINUTES), enabled);
    EnableWindow(GetDlgItem(dialog, IDC_ROTATE_SPIN), enabled);
    EnableWindow(GetDlgItem(dialog, IDC_ROTATE_LABEL), enabled);
}

// Builds a Settings object from the dialog controls. Returns false (and
// explains why) if the input is invalid.
bool CollectSettings(HWND dialog, const DialogState& state, Settings& result)
{
    result = state.original;

    // Excluded entries that are currently not installed stay excluded, so
    // the choice survives an uninstall/reinstall of that screensaver.
    result.excluded.clear();
    for (const std::wstring& key : state.original.excluded) {
        bool listed = false;
        for (const ScreensaverInfo& info : state.savers)
            listed = listed || info.key == key;
        if (!listed)
            result.excluded.insert(key);
    }

    HWND list = List(dialog);
    const int total = ListView_GetItemCount(list);
    for (int i = 0; i < total; ++i) {
        if (ListView_GetCheckState(list, i))
            continue;
        LVITEMW item{};
        item.mask = LVIF_PARAM;
        item.iItem = i;
        ListView_GetItem(list, &item);
        const size_t saverIndex = static_cast<size_t>(item.lParam);
        if (saverIndex < state.savers.size())
            result.excluded.insert(state.savers[saverIndex].key);
    }

    result.rotate = IsDlgButtonChecked(dialog, IDC_ROTATE) == BST_CHECKED;
    BOOL valid = FALSE;
    const UINT minutes = GetDlgItemInt(dialog, IDC_ROTATE_MINUTES, &valid, FALSE);
    if (!valid || minutes < static_cast<UINT>(Settings::kMinRotateMinutes) ||
        minutes > static_cast<UINT>(Settings::kMaxRotateMinutes)) {
        if (result.rotate) {
            MessageBoxW(dialog, Tr(S_MSG_INTERVAL), kAppName, MB_OK | MB_ICONWARNING);
            SetFocus(GetDlgItem(dialog, IDC_ROTATE_MINUTES));
            return false;
        }
        // Switching is off: keep the previous interval instead of complaining.
    } else {
        result.rotateMinutes = static_cast<int>(minutes);
    }

    result.avoidRepeat = IsDlgButtonChecked(dialog, IDC_AVOID_REPEAT) == BST_CHECKED;
    result.livePreview = IsDlgButtonChecked(dialog, IDC_LIVE_PREVIEW) == BST_CHECKED;
    result.hideDesktop = IsDlgButtonChecked(dialog, IDC_HIDE_DESKTOP) == BST_CHECKED;
    result.language = state.language;
    return true;
}

// --- Dialog procedure -------------------------------------------------------

void OnInitDialog(HWND dialog, DialogState& state)
{
    HINSTANCE instance = GetModuleHandleW(nullptr);
    state.iconLarge = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                                    GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0));
    state.iconSmall = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                                    GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    SendMessageW(dialog, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(state.iconLarge));
    SendMessageW(dialog, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(state.iconSmall));

    SetupListColumns(List(dialog));
    FillList(dialog, state);

    CheckDlgButton(dialog, IDC_ROTATE, state.original.rotate ? BST_CHECKED : BST_UNCHECKED);
    SendDlgItemMessageW(dialog, IDC_ROTATE_SPIN, UDM_SETRANGE32, Settings::kMinRotateMinutes,
                        Settings::kMaxRotateMinutes);
    SendDlgItemMessageW(dialog, IDC_ROTATE_SPIN, UDM_SETPOS32, 0, state.original.rotateMinutes);
    SendDlgItemMessageW(dialog, IDC_ROTATE_MINUTES, EM_LIMITTEXT, 4, 0);
    CheckDlgButton(dialog, IDC_AVOID_REPEAT, state.original.avoidRepeat ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dialog, IDC_LIVE_PREVIEW, state.original.livePreview ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dialog, IDC_HIDE_DESKTOP, state.original.hideDesktop ? BST_CHECKED : BST_UNCHECKED);
    UpdateRotateControls(dialog);

    state.initializing = false;
    ApplyLanguage(dialog, state);
    UpdateSelection(dialog, state);
}

void OnCommand(HWND dialog, DialogState& state, int id)
{
    switch (id) {
    case IDC_SELECT_ALL:
        CheckAll(dialog, true);
        break;

    case IDC_SELECT_NONE:
        CheckAll(dialog, false);
        break;

    case IDC_PREVIEW_SELECTED:
        if (const ScreensaverInfo* info = SelectedSaver(dialog, state))
            LaunchDetached(info->path, L"/s");
        break;

    case IDC_SETTINGS_SELECTED:
        if (const ScreensaverInfo* info = SelectedSaver(dialog, state))
            LaunchDetached(info->path, L"/c:" + std::to_wstring(reinterpret_cast<UINT_PTR>(dialog)));
        break;

    case IDC_TEST_RANDOM: {
        // The /s process reads the registry, so the current choices must be
        // saved first. Cancel puts the original settings back.
        Settings current;
        if (!CollectSettings(dialog, state, current))
            break;
        current.Save();
        state.savedForTest = true;
        LaunchDetached(GetOwnModulePath(), L"/s");
        break;
    }

    case IDC_ROTATE:
        UpdateRotateControls(dialog);
        break;

    case IDOK: {
        Settings result;
        if (!CollectSettings(dialog, state, result))
            break;
        if (!result.Save()) {
            MessageBoxW(dialog, Tr(S_MSG_SAVE), kAppName, MB_OK | MB_ICONERROR);
            break;
        }
        EndDialog(dialog, IDOK);
        break;
    }

    case IDCANCEL:
        if (state.savedForTest)
            state.original.Save();
        EndDialog(dialog, IDCANCEL);
        break;

    default:
        break;
    }
}

INT_PTR CALLBACK ConfigDialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message) {
    case WM_INITDIALOG: {
        auto* state = reinterpret_cast<DialogState*>(lParam);
        SetWindowLongPtrW(dialog, DWLP_USER, reinterpret_cast<LONG_PTR>(state));
        OnInitDialog(dialog, *state);
        return TRUE;
    }

    case WM_COMMAND:
        if (DialogState* state = GetState(dialog)) {
            if (LOWORD(wParam) == IDC_LANGUAGE) {
                if (HIWORD(wParam) == CBN_SELCHANGE)
                    OnLanguageSelected(dialog, *state);
            } else {
                OnCommand(dialog, *state, LOWORD(wParam));
            }
        }
        return TRUE;

    case WM_NOTIFY: {
        DialogState* state = GetState(dialog);
        const auto* header = reinterpret_cast<const NMHDR*>(lParam);
        if (header->idFrom == IDC_LINKS && (header->code == NM_CLICK || header->code == NM_RETURN)) {
            ShellExecuteW(dialog, L"open", reinterpret_cast<const NMLINK*>(lParam)->item.szUrl, nullptr, nullptr,
                          SW_SHOWNORMAL);
            return TRUE;
        }
        if (!state || header->idFrom != IDC_LIST)
            break;

        if (header->code == LVN_ITEMCHANGED) {
            // A change of the state image (= check box) updates the counter.
            const auto* change = reinterpret_cast<const NMLISTVIEW*>(lParam);
            if (!state->initializing && (change->uChanged & LVIF_STATE) &&
                ((change->uNewState ^ change->uOldState) & LVIS_STATEIMAGEMASK))
                UpdateCount(dialog, *state);
            if (!state->initializing && (change->uChanged & LVIF_STATE) &&
                ((change->uNewState ^ change->uOldState) & LVIS_SELECTED))
                UpdateSelection(dialog, *state);
        } else if (header->code == NM_DBLCLK) {
            const auto* activate = reinterpret_cast<const NMITEMACTIVATE*>(lParam);
            if (activate->iItem >= 0)
                OnCommand(dialog, *state, IDC_PREVIEW_SELECTED);
        }
        break;
    }

    case WM_DESTROY:
        if (DialogState* state = GetState(dialog)) {
            if (state->iconLarge)
                DestroyIcon(state->iconLarge);
            if (state->iconSmall)
                DestroyIcon(state->iconSmall);
        }
        break;

    default:
        break;
    }
    return FALSE;
}

}  // namespace

int RunConfigDialog(HINSTANCE instance, HWND owner)
{
    INITCOMMONCONTROLSEX controls{};
    controls.dwSize = sizeof(controls);
    controls.dwICC = ICC_LISTVIEW_CLASSES | ICC_UPDOWN_CLASS | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES |
                      ICC_LINK_CLASS;
    InitCommonControlsEx(&controls);

    DialogState state;
    state.original = Settings::Load();
    state.savers = FindScreensavers();
    state.language = state.original.language;
    SetLanguage(state.language.c_str());

    const INT_PTR result = DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_CONFIG), owner, ConfigDialogProc,
                                           reinterpret_cast<LPARAM>(&state));
    return result == IDOK ? 0 : 1;
}

}  // namespace fsbrs
