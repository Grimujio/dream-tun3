#pragma once

#include "tt/app/keyboard.hpp"
#include <filesystem>

inline constexpr wchar_t keyboardSettingsFilename[] = L"keyboard-settings.json";

std::filesystem::path windowsExecutableDirectory();
tt::KeyboardBindings loadKeyboardSettings(const std::filesystem::path& file);
void saveKeyboardSettings(const std::filesystem::path& file, const tt::KeyboardBindings& bindings);
