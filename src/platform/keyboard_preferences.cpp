#include "keyboard_preferences.hpp"
#include "../../third_party/json.hpp"
#include <fstream>
#include <windows.h>

std::filesystem::path windowsExecutableDirectory() {
    wchar_t executable[32768]{};
    const auto length = GetModuleFileNameW(nullptr, executable, DWORD(std::size(executable)));
    if (!length || length == std::size(executable))
        throw std::runtime_error("Cannot locate game directory");
    return std::filesystem::path(executable).parent_path();
}

void saveKeyboardSettings(const std::filesystem::path& file, const tt::KeyboardBindings& bindings) {
    const auto data = nlohmann::json{{"keys", bindings.entries()}}.dump(2);
    wchar_t temporary[MAX_PATH]{};
    if (!GetTempFileNameW(file.parent_path().c_str(), L"t3k", 0, temporary))
        throw std::runtime_error("Cannot create keyboard settings file");
    try {
        std::ofstream stream(std::filesystem::path(temporary), std::ios::binary | std::ios::trunc);
        stream << data << '\n';
        stream.close();
        if (!stream || !MoveFileExW(temporary, file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Cannot save keyboard settings");
    } catch (...) {
        DeleteFileW(temporary);
        throw;
    }
}

tt::KeyboardBindings loadKeyboardSettings(const std::filesystem::path& file) {
    tt::KeyboardBindings bindings;
    std::error_code error;
    if (std::filesystem::file_size(file, error) > 4096 || error) return bindings;
    try {
        std::ifstream stream(file, std::ios::binary);
        const auto data = nlohmann::json::parse(stream);
        const auto& rows = data.at("keys");
        tt::KeyboardBindings::Table table{};
        if (!rows.is_array() || rows.size() != table.size()) return bindings;
        for (unsigned index=0; index<table.size(); ++index) {
            const auto& row = rows[index];
            if (!row.is_array() || row.size() != table[index].size()) return bindings;
            for (unsigned slot=0; slot<table[index].size(); ++slot) {
                const auto& key = row[slot];
                if (!key.is_number_unsigned() || key.get<uint64_t>() > 255) return bindings;
                table[index][slot] = key.get<unsigned>();
            }
        }
        bindings.replace(table);
    } catch (const nlohmann::json::exception&) {
        // Missing or malformed local preferences use the default bindings.
    }
    return bindings;
}
