#include "keyboard_preferences.hpp"
#include "keyboard_settings_ids.h"
#include <stdexcept>
#include <windows.h>

namespace {
constexpr const wchar_t* keyNames[] = {
    L"向上", L"向下", L"向左", L"向右", L"取消", L"菜单", L"确认", L"查看地图",
    L"保存", L"读取", L"重新开始", L"静音"
};
static_assert(std::size(keyNames) == unsigned(tt::KeyAction::Count));
constexpr UINT pickedKey = WM_APP + 1;

std::wstring keyName(unsigned key) {
    if (key >= '0' && key <= 'Z') return std::wstring(1, wchar_t(key));
    if (key >= VK_F1 && key <= VK_F24) return L"F" + std::to_wstring(key - VK_F1 + 1);
    if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9) return L"小键盘 " + std::to_wstring(key - VK_NUMPAD0);
    const auto scan = MapVirtualKeyW(key, MAPVK_VK_TO_VSC_EX);
    const auto flags = LONG((scan & 0xff) << 16) | (scan > 0xff ? 1L << 24 : 0);
    wchar_t name[64]{};
    if (GetKeyNameTextW(flags, name, int(std::size(name)))) return name;
    return L"键 " + std::to_wstring(key);
}

struct Editor {
    const std::filesystem::path& path;
    tt::KeyboardBindings candidate;
    WNDPROC changeButtonProc=nullptr;
    bool capturing=false;
    unsigned captured=0;

    static Editor& get(HWND dialog) {
        return *reinterpret_cast<Editor*>(GetWindowLongPtrW(dialog, DWLP_USER));
    }

    static LRESULT CALLBACK changeButton(HWND button, UINT msg, WPARAM wp, LPARAM lp) {
        HWND dialog = GetParent(button);
        auto& editor = get(dialog);
        if (editor.capturing || editor.captured) {
            if (msg == WM_GETDLGCODE)
                return DLGC_WANTALLKEYS;
            if (msg == WM_KILLFOCUS) {
                if (editor.capturing)
                    SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"选择操作，然后点击更改按键。");
                editor.capturing = false;
                editor.captured = 0;
            }
            if (msg == WM_KEYDOWN)
                return SendMessageW(dialog, pickedKey, wp, lp);
            if (msg == WM_KEYUP && wp == editor.captured) {
                editor.captured = 0;
                SendMessageW(dialog, WM_NEXTDLGCTL, reinterpret_cast<WPARAM>(GetDlgItem(dialog, IDC_KEY_LIST)), TRUE);
                return 0;
            }
            if (msg == WM_CHAR)
                return 0;
        }
        return CallWindowProcW(editor.changeButtonProc, button, msg, wp, lp);
    }

    void refresh(HWND dialog, unsigned selected) const {
        HWND list = GetDlgItem(dialog, IDC_KEY_LIST);
        SendMessageW(list, LB_RESETCONTENT, 0, 0);
        for (unsigned index=0; index<std::size(keyNames); ++index) {
            std::wstring row = std::wstring(keyNames[index]) + L"    ";
            bool first=true;
            for (auto key : candidate.entries()[index]) {
                if (!key) continue;
                if (!first) row += L" / ";
                row += keyName(key);
                first=false;
            }
            SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(row.c_str()));
        }
        SendMessageW(list, LB_SETCURSEL, selected < std::size(keyNames) ? selected : 0, 0);
    }

    static INT_PTR CALLBACK dialogProc(HWND dialog, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_INITDIALOG) {
            SetWindowLongPtrW(dialog, DWLP_USER, lp);
            auto& editor = get(dialog);
            editor.changeButtonProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
                GetDlgItem(dialog, IDC_CHANGE_KEY), GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(changeButton)));
            editor.refresh(dialog, 0);
            return TRUE;
        }
        if (msg == WM_CLOSE) {
            EndDialog(dialog, IDCANCEL);
            return TRUE;
        }
        if (msg != WM_COMMAND && msg != pickedKey) return FALSE;
        auto& editor = get(dialog);
        const auto selected = unsigned(SendDlgItemMessageW(dialog, IDC_KEY_LIST, LB_GETCURSEL, 0, 0));
        if (msg == pickedKey) {
            if (!editor.capturing || (lp & (1L << 30))) return TRUE;
            editor.capturing = false;
            editor.captured = unsigned(wp);
            if (!tt::KeyboardBindings::supported(unsigned(wp)))
                SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"此键不支持，请点击更改后重试。");
            else if (selected < unsigned(tt::KeyAction::Count) && editor.candidate.rebind(tt::KeyAction(selected), unsigned(wp))) {
                editor.refresh(dialog, selected);
                SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"按键已更改，点击保存生效。");
            } else {
                SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"此键已被其他操作使用，请先更改该操作。");
            }
            return TRUE;
        }
        switch (LOWORD(wp)) {
        case IDC_KEY_LIST:
            if (HIWORD(wp) != LBN_DBLCLK) return FALSE;
            [[fallthrough]];
        case IDC_CHANGE_KEY:
            editor.capturing = true;
            SetFocus(GetDlgItem(dialog, IDC_CHANGE_KEY));
            SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"请按下要绑定的键。");
            return TRUE;
        case IDC_RESET_KEYS:
            editor.candidate = {};
            editor.refresh(dialog, selected);
            SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"已恢复默认按键，点击保存生效。");
            return TRUE;
        case IDOK:
            try {
                saveKeyboardSettings(editor.path, editor.candidate);
                EndDialog(dialog, IDOK);
            } catch (const std::exception&) {
                SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"保存失败，请检查游戏目录是否可写。");
            }
            return TRUE;
        case IDCANCEL:
            EndDialog(dialog, IDCANCEL);
            return TRUE;
        }
        return FALSE;
    }
};
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    try {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        const auto file = windowsExecutableDirectory() / keyboardSettingsFilename;
        Editor editor{file, loadKeyboardSettings(file)};
        if (DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_KEYBOARD_SETTINGS), nullptr,
                            Editor::dialogProc, reinterpret_cast<LPARAM>(&editor)) == -1)
            throw std::runtime_error("Cannot open keyboard settings");
        return 0;
    } catch (const std::exception&) {
        MessageBoxW(nullptr, L"无法打开按键设置。", L"按键设置", MB_OK | MB_ICONERROR);
        return 1;
    }
}
