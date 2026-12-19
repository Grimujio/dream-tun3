#pragma once

#include "tt/app/keyboard.hpp"
#include "tt/app/gamepad.hpp"
#include "tt/rules/combat.hpp"
#include <algorithm>
#include <filesystem>

inline constexpr wchar_t gameSettingsFilename[] = L"keyboard-settings.json";
inline constexpr unsigned defaultAudioVolume = 100;

struct GamePreferences {
    tt::KeyboardBindings bindings;
    tt::GamepadBindings gamepad;
    tt::BattleDifficulty difficulty = tt::BattleDifficulty::Easy;
    unsigned volume = defaultAudioVolume;
    bool logging = false;
};

inline unsigned clampAudioVolume(unsigned volume) { return std::min(volume, 100u); }

std::filesystem::path windowsExecutableDirectory();
GamePreferences loadGamePreferences(const std::filesystem::path& file);
void saveGamePreferences(const std::filesystem::path& file, const GamePreferences& preferences);
