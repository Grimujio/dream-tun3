#include "game_preferences.hpp"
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

void saveGamePreferences(const std::filesystem::path& file, const GamePreferences& preferences) {
    const auto data = nlohmann::json{
        {"keys", preferences.bindings.entries()},
        {"difficulty", preferences.difficulty == tt::BattleDifficulty::Hard ? "hard" : "easy"},
        {"volume", clampAudioVolume(preferences.volume)}
    }.dump(2);
    wchar_t temporary[MAX_PATH]{};
    if (!GetTempFileNameW(file.parent_path().c_str(), L"t3s", 0, temporary))
        throw std::runtime_error("Cannot create game settings file");
    try {
        std::ofstream stream(std::filesystem::path(temporary), std::ios::binary | std::ios::trunc);
        stream << data << '\n';
        stream.close();
        if (!stream || !MoveFileExW(temporary, file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Cannot save game settings");
    } catch (...) {
        DeleteFileW(temporary);
        throw;
    }
}

GamePreferences loadGamePreferences(const std::filesystem::path& file) {
    GamePreferences preferences;
    std::error_code error;
    if (std::filesystem::file_size(file, error) > 4096 || error) return preferences;
    try {
        std::ifstream stream(file, std::ios::binary);
        const auto data = nlohmann::json::parse(stream);
        if (const auto mode = data.find("difficulty"); mode != data.end() && mode->is_string()) {
            if (*mode == "hard") preferences.difficulty = tt::BattleDifficulty::Hard;
        }
        if (const auto volume = data.find("volume"); volume != data.end() && volume->is_number_unsigned()) {
            const auto value = volume->get<uint64_t>();
            if (value <= 100) preferences.volume = unsigned(value);
        }
        const auto keys = data.find("keys");
        if (keys == data.end() || !keys->is_array()) return preferences;
        const auto& rows = *keys;
        tt::KeyboardBindings::Table table{};
        if (rows.size() != table.size()) return preferences;
        for (unsigned index=0; index<table.size(); ++index) {
            const auto& row = rows[index];
            if (!row.is_array() || row.size() != table[index].size()) return preferences;
            for (unsigned slot=0; slot<table[index].size(); ++slot) {
                const auto& key = row[slot];
                if (!key.is_number_unsigned() || key.get<uint64_t>() > 255) return preferences;
                table[index][slot] = key.get<unsigned>();
            }
        }
        preferences.bindings.replace(table);
    } catch (const nlohmann::json::exception&) {
        // Missing or malformed local preferences use the default settings.
    }
    return preferences;
}
