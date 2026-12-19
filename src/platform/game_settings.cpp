#if !defined(_WIN32_WINNT) || _WIN32_WINNT < 0x0A00
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#if !defined(WINVER) || WINVER < 0x0A00
#undef WINVER
#define WINVER 0x0A00
#endif
#include "game_preferences.hpp"
#include "game_settings_ids.h"
#include "sdl_gamepad.hpp"
#include <stdexcept>
#include <windows.h>
#include <commctrl.h>

namespace {
constexpr const wchar_t* keyNames[] = { L"向上", L"向下",     L"向左", L"向右", L"取消",     L"菜单",
                                        L"确认", L"查看地图", L"保存", L"读取", L"重新开始", L"静音" };
static_assert(std::size(keyNames) == unsigned(tt::KeyAction::Count));
constexpr UINT pickedKey = WM_APP + 1;
constexpr UINT_PTR captureTimer = 1;
std::wstring keyName(unsigned key) {
    if(key >= '0' && key <= 'Z') return std::wstring(1, wchar_t(key));
    if(key >= VK_F1 && key <= VK_F24) return L"F" + std::to_wstring(key - VK_F1 + 1);
    if(key >= VK_NUMPAD0 && key <= VK_NUMPAD9) return L"小键盘 " + std::to_wstring(key - VK_NUMPAD0);
    const auto scan = MapVirtualKeyW(key, MAPVK_VK_TO_VSC_EX);
    const auto flags = LONG((scan & 0xff) << 16) | (scan > 0xff ? 1L << 24 : 0);
    wchar_t name[64]{};
    if(GetKeyNameTextW(flags, name, int(std::size(name)))) return name;
    return L"键 " + std::to_wstring(key);
}

// Neutral names over the raw control space: buttons keep their report order and
// axes are shown with their direction, so nothing guesses the shell labels.
std::wstring controlName(unsigned control) {
    if(control >= 1 && control <= tt::gamepadButtonCount) return L"按键 " + std::to_wstring(control);
    if(control <= tt::gamepadButtonCount + tt::gamepadAxisCount * 2) {
        const unsigned offset = control - tt::gamepadButtonCount;
        const unsigned axis = (offset - 1) / 2 + 1;
        return offset % 2 != 0 ? L"轴 " + std::to_wstring(axis) + L"-" : L"轴 " + std::to_wstring(axis) + L"+";
    }
    static constexpr const wchar_t* hatNames[] = { L"十字键 上", L"十字键 右", L"十字键 下", L"十字键 左" };
    const unsigned hat = control - tt::gamepadButtonCount - tt::gamepadAxisCount * 2 - 1;
    return hat < std::size(hatNames) ? std::wstring(hatNames[hat]) : L"未知控件";
}

struct Editor {
    const std::filesystem::path& path;
    tt::KeyboardBindings candidate;
    tt::GamepadBindings gamepad;
    tt::BattleDifficulty difficulty = tt::BattleDifficulty::Easy;
    unsigned volume = defaultAudioVolume;
    bool logging = false;
    WNDPROC changeButtonProc = nullptr;
    bool capturing = false;
    unsigned captured = 0;
    SdlGamepadInput pad{};
    bool gamepadDevice = false, capturingGamepad = false;
    tt::GamepadState previousPad{};

    static Editor& get(HWND dialog) { return *reinterpret_cast<Editor*>(GetWindowLongPtrW(dialog, DWLP_USER)); }

    static LRESULT CALLBACK changeButton(HWND button, UINT msg, WPARAM wp, LPARAM lp) {
        HWND dialog = GetParent(button);
        auto& editor = get(dialog);
        if(editor.capturing || editor.captured) {
            if(msg == WM_GETDLGCODE) return DLGC_WANTALLKEYS;
            if(msg == WM_KILLFOCUS) {
                if(editor.capturing) SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"选择操作，然后点击更改按键。");
                editor.capturing = false;
                editor.captured = 0;
            }
            if(msg == WM_KEYDOWN) return SendMessageW(dialog, pickedKey, wp, lp);
            if(msg == WM_KEYUP && wp == editor.captured) {
                editor.captured = 0;
                SendMessageW(dialog, WM_NEXTDLGCTL, reinterpret_cast<WPARAM>(GetDlgItem(dialog, IDC_KEY_LIST)), TRUE);
                return 0;
            }
            if(msg == WM_CHAR) return 0;
        }
        return CallWindowProcW(editor.changeButtonProc, button, msg, wp, lp);
    }

    void refresh(HWND dialog, unsigned selected) const {
        HWND list = GetDlgItem(dialog, IDC_KEY_LIST);
        SendMessageW(list, LB_RESETCONTENT, 0, 0);
        for(unsigned index = 0; index < std::size(keyNames); ++index) {
            std::wstring row = std::wstring(keyNames[index]) + L"    ";
            bool first = true;
            const auto& entries = gamepadDevice ? gamepad.entries()[index] : candidate.entries()[index];
            for(auto value : entries) {
                if(!value) continue;
                if(!first) row += L" / ";
                row += gamepadDevice ? controlName(value) : keyName(value);
                first = false;
            }
            SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(row.c_str()));
        }
        SendMessageW(list, LB_SETCURSEL, selected < std::size(keyNames) ? selected : 0, 0);
    }

    void showDevice(HWND dialog, unsigned selected) {
        refresh(dialog, selected);
        SetDlgItemTextW(dialog, IDC_CHANGE_KEY, gamepadDevice ? L"更改按钮" : L"更改按键");
        SetDlgItemTextW(dialog, IDC_KEY_STATUS,
                        gamepadDevice ? L"选择操作，然后点击更改按钮。" : L"选择操作，然后点击更改按键。");
    }

    void stopCapture(HWND dialog) {
        capturing = false;
        capturingGamepad = false;
        captured = 0;
        KillTimer(dialog, captureTimer);
    }

    // A gamepad has no key messages, so the capture polls until a control that
    // was released goes down again.
    void beginGamepadCapture(HWND dialog) {
        capturingGamepad = true;
        previousPad = pad.poll();
        SetTimer(dialog, captureTimer, 16, nullptr);
        SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"请按下手柄按钮。");
    }

    void pollGamepadCapture(HWND dialog, unsigned selected) {
        const auto state = pad.poll();
        if(!state.connected) {
            stopCapture(dialog);
            SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"未检测到手柄，请连接后重试。");
            return;
        }
        for(unsigned control = 1; control < unsigned(tt::GamepadControl::Count); ++control) {
            if(!tt::GamepadBindings::down(control, state) || tt::GamepadBindings::down(control, previousPad)) continue;
            stopCapture(dialog);
            if(selected < unsigned(tt::KeyAction::Count) && gamepad.bindCaptured(tt::KeyAction(selected), control)) {
                refresh(dialog, selected);
                SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"按钮已更改，点击保存生效。");
            } else {
                SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"此按钮无法绑定到该操作（已被占用或超出上限）。");
            }
            SendMessageW(dialog, WM_NEXTDLGCTL, reinterpret_cast<WPARAM>(GetDlgItem(dialog, IDC_KEY_LIST)), TRUE);
            return;
        }
        previousPad = state;
    }

    void refreshVolume(HWND dialog) const {
        const auto text = std::to_wstring(volume) + L"%";
        SetDlgItemTextW(dialog, IDC_VOLUME_VALUE, text.c_str());
    }

    static INT_PTR CALLBACK dialogProc(HWND dialog, UINT msg, WPARAM wp, LPARAM lp) {
        if(msg == WM_INITDIALOG) {
            SetWindowLongPtrW(dialog, DWLP_USER, lp);
            auto& editor = get(dialog);
            editor.changeButtonProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
                GetDlgItem(dialog, IDC_CHANGE_KEY), GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(changeButton)));
            editor.refresh(dialog, 0);
            CheckRadioButton(dialog, IDC_DEVICE_KEYBOARD, IDC_DEVICE_GAMEPAD, IDC_DEVICE_KEYBOARD);
            CheckRadioButton(dialog, IDC_MODE_EASY, IDC_MODE_HARD,
                             editor.difficulty == tt::BattleDifficulty::Hard ? IDC_MODE_HARD : IDC_MODE_EASY);
            HWND slider = GetDlgItem(dialog, IDC_VOLUME_SLIDER);
            SendMessageW(slider, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
            SendMessageW(slider, TBM_SETTICFREQ, 10, 0);
            SendMessageW(slider, TBM_SETPAGESIZE, 0, 10);
            SendMessageW(slider, TBM_SETPOS, TRUE, LPARAM(clampAudioVolume(editor.volume)));
            editor.refreshVolume(dialog);
            CheckDlgButton(dialog, IDC_LOGGING, editor.logging ? BST_CHECKED : BST_UNCHECKED);
            return TRUE;
        }
        if(msg == WM_CLOSE) {
            get(dialog).stopCapture(dialog);
            EndDialog(dialog, IDCANCEL);
            return TRUE;
        }
        if(msg == WM_HSCROLL) {
            HWND slider = GetDlgItem(dialog, IDC_VOLUME_SLIDER);
            if(reinterpret_cast<HWND>(lp) == slider) {
                auto& editor = get(dialog);
                editor.volume = clampAudioVolume(unsigned(SendMessageW(slider, TBM_GETPOS, 0, 0)));
                editor.refreshVolume(dialog);
                const std::wstring status =
                    editor.volume == 0 ? L"已调整音量为 0%（静音），点击保存生效。"
                                       : (L"已调整音量为 " + std::to_wstring(editor.volume) + L"%，点击保存生效。");
                SetDlgItemTextW(dialog, IDC_KEY_STATUS, status.c_str());
                return TRUE;
            }
            return FALSE;
        }
        auto& editor = get(dialog);
        const auto selected = unsigned(SendDlgItemMessageW(dialog, IDC_KEY_LIST, LB_GETCURSEL, 0, 0));
        if(msg == WM_TIMER) {
            if(wp == captureTimer && editor.capturingGamepad) {
                editor.pollGamepadCapture(dialog, selected);
                return TRUE;
            }
            return FALSE;
        }
        if(msg != WM_COMMAND && msg != pickedKey) return FALSE;
        if(msg == pickedKey) {
            if(!editor.capturing || (lp & (1L << 30))) return TRUE;
            editor.capturing = false;
            editor.captured = unsigned(wp);
            if(!tt::KeyboardBindings::supported(unsigned(wp)))
                SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"此键不支持，请点击更改后重试。");
            else if(selected < unsigned(tt::KeyAction::Count) &&
                    editor.candidate.rebind(tt::KeyAction(selected), unsigned(wp))) {
                editor.refresh(dialog, selected);
                SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"按键已更改，点击保存生效。");
            } else {
                SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"此键已被其他操作使用，请先更改该操作。");
            }
            return TRUE;
        }
        switch(LOWORD(wp)) {
        case IDC_KEY_LIST:
            if(HIWORD(wp) != LBN_DBLCLK) return FALSE;
            [[fallthrough]];
        case IDC_CHANGE_KEY:
            if(editor.gamepadDevice) {
                editor.beginGamepadCapture(dialog);
                return TRUE;
            }
            editor.capturing = true;
            SetFocus(GetDlgItem(dialog, IDC_CHANGE_KEY));
            SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"请按下要绑定的键。");
            return TRUE;
        case IDC_DEVICE_KEYBOARD:
        case IDC_DEVICE_GAMEPAD:
            editor.stopCapture(dialog);
            editor.gamepadDevice = LOWORD(wp) == IDC_DEVICE_GAMEPAD;
            editor.showDevice(dialog, selected);
            return TRUE;
        case IDC_MODE_EASY:
            editor.difficulty = tt::BattleDifficulty::Easy;
            SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"已选择简单模式，点击保存生效。");
            return TRUE;
        case IDC_MODE_HARD:
            editor.difficulty = tt::BattleDifficulty::Hard;
            SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"已选择困难模式（荆州后BOSS血量×2），点击保存生效。");
            return TRUE;
        case IDC_LOGGING:
            editor.logging = IsDlgButtonChecked(dialog, IDC_LOGGING) == BST_CHECKED;
            SetDlgItemTextW(dialog, IDC_KEY_STATUS,
                            editor.logging ? L"已开启运行日志，点击保存生效。" : L"已关闭运行日志，点击保存生效。");
            return TRUE;
        case IDC_RESET_KEYS:
            editor.stopCapture(dialog);
            editor.candidate = {};
            editor.gamepad = {};
            editor.difficulty = tt::BattleDifficulty::Easy;
            editor.volume = defaultAudioVolume;
            editor.logging = false;
            CheckDlgButton(dialog, IDC_LOGGING, BST_UNCHECKED);
            editor.refresh(dialog, selected);
            CheckRadioButton(dialog, IDC_MODE_EASY, IDC_MODE_HARD, IDC_MODE_EASY);
            SendDlgItemMessageW(dialog, IDC_VOLUME_SLIDER, TBM_SETPOS, TRUE, LPARAM(editor.volume));
            editor.refreshVolume(dialog);
            SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"已恢复默认设置，点击保存生效。");
            return TRUE;
        case IDOK:
            editor.stopCapture(dialog);
            try {
                saveGamePreferences(editor.path, { editor.candidate, editor.gamepad, editor.difficulty, editor.volume,
                                                   editor.logging });
                EndDialog(dialog, IDOK);
            } catch(const std::exception&) {
                SetDlgItemTextW(dialog, IDC_KEY_STATUS, L"保存失败，请检查游戏目录是否可写。");
            }
            return TRUE;
        case IDCANCEL:
            editor.stopCapture(dialog);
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
        INITCOMMONCONTROLSEX controls{ sizeof(controls), ICC_BAR_CLASSES };
        InitCommonControlsEx(&controls);
        const auto file = windowsExecutableDirectory() / gameSettingsFilename;
        const auto prefs = loadGamePreferences(file);
        Editor editor{ file, prefs.bindings, prefs.gamepad, prefs.difficulty, prefs.volume, prefs.logging };
        if(DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_GAME_SETTINGS), nullptr, Editor::dialogProc,
                           reinterpret_cast<LPARAM>(&editor)) == -1)
            throw std::runtime_error("Cannot open game settings");
        return 0;
    } catch(const std::exception&) {
        MessageBoxW(nullptr, L"无法打开游戏设置。", L"游戏设置", MB_OK | MB_ICONERROR);
        return 1;
    }
}
