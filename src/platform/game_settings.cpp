#include "game_preferences.hpp"
#include "game_settings_ids.h"
#include <stdexcept>
#include <windows.h>
#include <commctrl.h>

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
    tt::BattleDifficulty difficulty = tt::BattleDifficulty::Easy;
    unsigned volume = defaultAudioVolume;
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

    void refreshVolume(HWND dialog) const {
        const auto text = std::to_wstring(volume) + L"%";
        SetDlgItemTextW(dialog, IDC_VOLUME_VALUE, text.c_str());
    }

    static INT_PTR CALLBACK dialogProc(HWND dialog, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_INITDIALOG) {
            SetWindowLongPtrW(dialog, DWLP_USER, lp);
            auto& editor = get(dialog);
            editor.changeButtonProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
                GetDlgItem(dialog, IDC_CHANGE_KEY), GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(changeButton)));
            editor.refresh(dialog, 0);
            CheckRadioButton(dialog, IDC_MODE_EASY, IDC_MODE_HARD,
                             editor.difficulty == tt::BattleDifficulty::Hard ? IDC_MODE_HARD : IDC_MODE_EASY);
            HWND slider = GetDlgItem(dialog, IDC_VOLUME_SLIDER);
            SendMessageW(slider, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
            SendMessageW(slider, TBM_SETTICFREQ, 10, 0);
            SendMessageW(slider, TBM_SETPAGESIZE, 0, 10);
            SendMessageW(slider, TBM_SETPOS, TRUE, LPARAM(clampAudioVolume(editor.volume)));
            editor.refreshVolume(dialog);
            return TRUE;
        }
        if (msg == WM_CLOSE) {
            EndDialog(dialog, IDCANCEL);
            return TRUE;
        }
        if (msg == WM_HSCROLL) {
            HWND slider = GetDlgItem(dialog, IDC_VOLUME_SLIDER);
            if (reinterpret_cast<HWND>(lp) == slider) {
                auto& editor = get(dialog);
                editor.volume = clampAudioVolume(unsigned(SendMessageW(slider, TBM_GETPOS, 0, 0)));
                editor.refreshVolume(dialog);
                const std::wstring status = editor.volume == 0
                    ? L"已调整音量为 0%（静音），点击保存生效。"
                    : (L"已调整音量为 " + std::to_wstring(editor.volume) + L"%，点击保存生效。");
                SetDlgItemTextW(dialog, IDC_KEY_STATUS, status.c_str());
                return TRUE;
            }
            return FALSE;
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
        case IDC_MODE_EASY:
            editor.difficulty = tt::BattleDifficulty::Easy;
            SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"已选择简单模式，点击保存生效。");
            return TRUE;
        case IDC_MODE_HARD:
            editor.difficulty = tt::BattleDifficulty::Hard;
            SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"已选择困难模式（荆州后BOSS血量×2），点击保存生效。");
            return TRUE;
        case IDC_RESET_KEYS:
            editor.candidate = {};
            editor.difficulty = tt::BattleDifficulty::Easy;
            editor.volume = defaultAudioVolume;
            editor.refresh(dialog, selected);
            CheckRadioButton(dialog, IDC_MODE_EASY, IDC_MODE_HARD, IDC_MODE_EASY);
            SendDlgItemMessageW(dialog, IDC_VOLUME_SLIDER, TBM_SETPOS, TRUE, LPARAM(editor.volume));
            editor.refreshVolume(dialog);
            SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"已恢复默认设置，点击保存生效。");
            return TRUE;
        case IDOK:
            try {
                saveGamePreferences(editor.path, {editor.candidate, editor.difficulty, editor.volume});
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
        INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_BAR_CLASSES};
        InitCommonControlsEx(&controls);
        const auto file = windowsExecutableDirectory() / gameSettingsFilename;
        const auto prefs = loadGamePreferences(file);
        Editor editor{file, prefs.bindings, prefs.difficulty, prefs.volume};
        if (DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_GAME_SETTINGS), nullptr,
                            Editor::dialogProc, reinterpret_cast<LPARAM>(&editor)) == -1)
            throw std::runtime_error("Cannot open game settings");
        return 0;
    } catch (const std::exception&) {
        MessageBoxW(nullptr, L"无法打开游戏设置。", L"游戏设置", MB_OK | MB_ICONERROR);
        return 1;
    }
}
