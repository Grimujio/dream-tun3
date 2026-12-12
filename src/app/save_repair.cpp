#include "tt/app/save_repair.hpp"
#include "tt/world/save_slots.hpp"
#include "tt/world/session.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/save_file.hpp"
#include <windows.h>
#include <commdlg.h>
#include <shlwapi.h>
#include <algorithm>
#include <iostream>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

namespace {
using tt::fs::path;

path executableDirectory() {
    wchar_t file[32768]{};
    const auto size = GetModuleFileNameW(nullptr, file, DWORD(std::size(file)));
    if(size == 0 || size == DWORD(std::size(file))) return {};
    return path(file).parent_path();
}

std::wstring wideFromUtf8(const std::string& value) {
    if(value.empty()) return {};
    const auto size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), int(value.size()), nullptr, 0);
    if(size <= 0) throw std::runtime_error("Repair message is not valid UTF-8");
    std::wstring result(size_t(size), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), int(value.size()), result.data(), size);
    return result;
}

tt::SaveRepairReport repair(const path& oldFile, const path& newFile, const path& contentRoot) {
    if(oldFile == newFile) throw std::runtime_error("Output must not overwrite the legacy save");

    const auto envelope = tt::readSaveEnvelope(oldFile);
    const auto oldState = tt::checkedSaveState(envelope, tt::worldSaveEnvelope);
    tt::Content content(contentRoot);
    tt::SaveRepairReport report;
    const auto newState = tt::repairLegacySaveState(content, oldState, report);
    const auto identity = tt::ResourceBundle(content).identity();
    tt::writeCheckedJson(newFile, tt::worldSaveEnvelope, identity, newState);

    // Loading the repaired file is the real contract check: the runtime
    // path must accept it without any legacy branch.
    auto world = tt::WorldSession::fromSave(content, newFile);
    if(!world || !world->freeToMove()) throw std::runtime_error("Repaired save did not restore field control");
    return report;
}

std::wstring reportMessage(const path& newFile, const tt::SaveRepairReport& report) {
    std::wostringstream message;
    message << L"修复完成，修复后的存档已通过加载验证。\n\n"
            << L"输出：" << newFile.wstring() << L"\n"
            << L"映射旧进度：" << report.mappedFlags.size() << L"\n"
            << L"丢弃旧进度：" << report.droppedFlags.size() << L"\n"
            << L"补齐队员：" << report.partyMembersAdded << L" 人\n"
            << L"恢复 HP / MP：" << report.partyMembersHealed << L" 人\n"
            << L"丢弃宝箱记录：" << report.droppedTreasureBits << L"\n"
            << L"丢弃建筑状态：" << report.droppedBuildings << L"\n"
            << L"丢弃建筑部件：" << report.droppedBuildingParts << L"\n"
            << L"丢弃场景对象：" << report.droppedSceneObjects;
    return message.str();
}

void printReport(const path& oldFile, const path& newFile, const tt::SaveRepairReport& report) {
    std::cout << "repaired: " << oldFile.u8string() << " -> " << newFile.u8string() << '\n';
    std::cout << "mapped legacy flags: " << report.mappedFlags.size() << '\n';
    for(const auto& flag : report.mappedFlags) std::cout << "  " << flag << '\n';
    std::cout << "dropped legacy flags: " << report.droppedFlags.size() << '\n';
    for(const auto& flag : report.droppedFlags) std::cout << "  " << flag << '\n';
    std::cout << "party members added: " << report.partyMembersAdded << '\n';
    std::cout << "party members healed: " << report.partyMembersHealed << '\n';
    std::cout << "dropped treasure bits: " << report.droppedTreasureBits << '\n';
    std::cout << "dropped buildings: " << report.droppedBuildings << '\n';
    std::cout << "dropped building parts: " << report.droppedBuildingParts << '\n';
    std::cout << "dropped scene objects: " << report.droppedSceneObjects << '\n';
    std::cout << "validation: repaired save loaded\n";
}

enum class FileChoice { Selected, Cancelled, Failed };

FileChoice chooseFile(const wchar_t* title, const path& initialDirectory, const std::wstring& suggestedName, bool save,
                      std::wstring& selected) {
    wchar_t file[32768]{};
    if(selected.size() >= std::size(file)) return FileChoice::Failed;
    std::copy(selected.begin(), selected.end(), file);
    if(!suggestedName.empty()) {
        const auto suggested = suggestedName.substr(0, std::min(suggestedName.size(), std::size(file) - 1));
        std::copy(suggested.begin(), suggested.end(), file);
    }
    const auto initial = initialDirectory.wstring();

    OPENFILENAMEW options{};
    options.lStructSize = sizeof(options);
    options.lpstrFilter = L"游戏存档 (*.json)\0*.json\0所有文件 (*.*)\0*.*\0";
    options.lpstrFile = file;
    options.nMaxFile = DWORD(std::size(file));
    options.lpstrInitialDir = initial.c_str();
    options.lpstrTitle = title;
    options.lpstrDefExt = L"json";
    options.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if(save) {
        options.Flags |= OFN_OVERWRITEPROMPT;
        options.Flags &= ~OFN_FILEMUSTEXIST;
    }
    const auto accepted = save ? GetSaveFileNameW(&options) : GetOpenFileNameW(&options);
    if(accepted) {
        selected = file;
        return FileChoice::Selected;
    }
    return CommDlgExtendedError() == 0 ? FileChoice::Cancelled : FileChoice::Failed;
}

void showError(const std::wstring& message) {
    MessageBoxW(nullptr, message.c_str(), L"存档修复失败", MB_OK | MB_ICONERROR);
}

int interactiveRepair() {
    const auto base = executableDirectory();
    if(base.empty()) {
        showError(L"无法确定修复器所在目录。");
        return 1;
    }
    const auto contentRoot = base / L"content";
    if(!tt::fs::exists(contentRoot)) {
        showError(L"未找到同级 content 目录。\n\n请将 tunshi_save_repair.exe 放在游戏目录中运行。");
        return 1;
    }

    std::wstring oldName;
    if(chooseFile(L"选择要修复的存档", base, L"", false, oldName) != FileChoice::Selected) return 0;
    const path oldFile(oldName);

    std::wstring outputName = oldFile.filename().wstring();
    const auto extension = outputName.find_last_of(L'.');
    if(extension == std::wstring::npos)
        outputName += L"-repaired";
    else
        outputName.insert(extension, L"-repaired");
    if(chooseFile(L"选择修复后的存档保存位置", oldFile.parent_path(), outputName, true, outputName) !=
       FileChoice::Selected)
        return 0;
    const path newFile(outputName);

    try {
        const auto report = repair(oldFile, newFile, contentRoot);
        MessageBoxW(nullptr, reportMessage(newFile, report).c_str(), L"存档修复完成", MB_OK | MB_ICONINFORMATION);
        return 0;
    } catch (const std::exception& error) {
        showError(L"save repair failed: " + wideFromUtf8(error.what()));
        return 1;
    }
}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argumentCount = 0;
    LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount);
    if(!arguments) {
        showError(L"无法解析命令行参数。");
        return 1;
    }

    int result = 0;
    if(argumentCount == 1) {
        result = interactiveRepair();
    } else if(argumentCount == 4) {
        static_cast<void>(AttachConsole(ATTACH_PARENT_PROCESS));
        static_cast<void>(freopen("CONOUT$", "w", stdout));
        static_cast<void>(freopen("CONOUT$", "w", stderr));
        try {
            const path oldFile = tt::fs::absolute(path(arguments[1]));
            const path newFile = tt::fs::absolute(path(arguments[2]));
            const path contentRoot = tt::fs::absolute(path(arguments[3]));
            const auto report = repair(oldFile, newFile, contentRoot);
            printReport(oldFile, newFile, report);
        } catch(const std::exception& error) {
            std::cerr << "save repair failed: " << error.what() << '\n';
            result = 1;
        }
    } else {
        static_cast<void>(AttachConsole(ATTACH_PARENT_PROCESS));
        static_cast<void>(freopen("CONOUT$", "w", stdout));
        std::cout << "Usage: tunshi_save_repair [<old-save> <new-save> <content-root>]\n";
        result = 1;
    }
    LocalFree(arguments);
    return result;
}
