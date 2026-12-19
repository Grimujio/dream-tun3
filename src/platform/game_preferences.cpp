#include "game_preferences.hpp"
#include "../../third_party/json.hpp"
#include <fstream>
#include <windows.h>

namespace {
// Both binding tables store twelve rows of three unsigned values.
template <class Table> bool readBindingTable(const nlohmann::json& rows, Table& table) {
    if(!rows.is_array() || rows.size() != table.size()) return false;
    for(unsigned index = 0; index < table.size(); ++index) {
        const auto& row = rows[index];
        if(!row.is_array() || row.size() != table[index].size()) return false;
        for(unsigned slot = 0; slot < table[index].size(); ++slot) {
            const auto& value = row[slot];
            if(!value.is_number_unsigned() || value.get<uint64_t>() > 255) return false;
            table[index][slot] = value.get<unsigned>();
        }
    }
    return true;
}
}

std::filesystem::path windowsExecutableDirectory() {
    wchar_t executable[32768]{};
    const auto length = GetModuleFileNameW(nullptr, executable, DWORD(std::size(executable)));
    if(!length || length == std::size(executable)) throw std::runtime_error("Cannot locate game directory");
    return std::filesystem::path(executable).parent_path();
}

void saveGamePreferences(const std::filesystem::path& file, const GamePreferences& preferences) {
    const auto data = nlohmann::json{
        { "keys", preferences.bindings.entries() },
        { "gamepadRaw", preferences.gamepad.entries() },
        { "difficulty", preferences.difficulty == tt::BattleDifficulty::Hard ? "hard" : "easy" },
        { "volume", clampAudioVolume(preferences.volume) },
        { "logging", preferences.logging }
    }.dump(2);
    wchar_t temporary[MAX_PATH]{};
    if(!GetTempFileNameW(file.parent_path().c_str(), L"t3s", 0, temporary))
        throw std::runtime_error("Cannot create game settings file");
    try {
        std::ofstream stream(std::filesystem::path(temporary), std::ios::binary | std::ios::trunc);
        stream << data << '\n';
        stream.close();
        if(!stream || !MoveFileExW(temporary, file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Cannot save game settings");
    } catch(...) {
        DeleteFileW(temporary);
        throw;
    }
}

GamePreferences loadGamePreferences(const std::filesystem::path& file) {
    GamePreferences preferences;
    std::error_code error;
    if(std::filesystem::file_size(file, error) > 4096 || error) return preferences;
    try {
        std::ifstream stream(file, std::ios::binary);
        const auto data = nlohmann::json::parse(stream);
        if(const auto mode = data.find("difficulty"); mode != data.end() && mode->is_string()) {
            if(*mode == "hard") preferences.difficulty = tt::BattleDifficulty::Hard;
        }
        if(const auto logging = data.find("logging"); logging != data.end() && logging->is_boolean())
            preferences.logging = logging->get<bool>();
        if(const auto volume = data.find("volume"); volume != data.end() && volume->is_number_unsigned()) {
            const auto value = volume->get<uint64_t>();
            if(value <= 100) preferences.volume = unsigned(value);
        }
        if(const auto keys = data.find("keys"); keys != data.end()) {
            tt::KeyboardBindings::Table table{};
            if(readBindingTable(*keys, table)) preferences.bindings.replace(table);
        }
        if(const auto pad = data.find("gamepadRaw"); pad != data.end()) {
            tt::GamepadBindings::Table table{};
            if(readBindingTable(*pad, table)) preferences.gamepad.replace(table);
        }
    } catch(const nlohmann::json::exception&) {
        // Missing or malformed local preferences use the default settings.
    }
    return preferences;
}
