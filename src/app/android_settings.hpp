#pragma once

#include "tt/app/touch_controls.hpp"
#include "tt/core/content.hpp"
#include "tt/rules/combat.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

// Player options of the Android client, stored next to the saves as plain JSON.
inline constexpr char androidSettingsFilename[] = "android-settings.json";

struct AndroidSettings {
    tt::TouchSizes sizes{};
    tt::TouchPositions positions{};
    bool vibration = true;
    bool hard = false;
    bool stretch = false; // stretch the picture over the screen instead of fitting its height
};

// Offsets outside this range are ignored, so a damaged file cannot throw a control off screen.
inline constexpr float androidPositionLimit = 1.0f;
inline bool plausiblePosition(tt::TouchPoint offset) {
    return std::isfinite(offset.x) && std::isfinite(offset.y) && std::fabs(offset.x) <= androidPositionLimit &&
           std::fabs(offset.y) <= androidPositionLimit;
}

// A missing or malformed file yields the defaults; a malformed field keeps its default.
inline AndroidSettings loadAndroidSettings(const std::filesystem::path& file) {
    AndroidSettings settings;
    std::error_code error;
    if(std::filesystem::file_size(file, error) > 4096 || error) return settings;
    try {
        std::ifstream stream(file, std::ios::binary);
        const auto data = tt::Json::parse(stream);
        const auto size = [&](const char* key, unsigned fallback) {
            const auto found = data.find(key);
            return found != data.end() && found->is_number_integer() ? tt::snapTouchSize(found->get<long long>())
                                                                     : fallback;
        };
        settings.sizes.buttons = size("buttons", settings.sizes.buttons);
        settings.sizes.pad = size("pad", settings.sizes.pad);
        const auto flag = [&](const char* key, bool fallback) {
            const auto found = data.find(key);
            return found != data.end() && found->is_boolean() ? found->get<bool>() : fallback;
        };
        settings.vibration = flag("vibration", settings.vibration);
        settings.hard = flag("hard", settings.hard);
        settings.stretch = flag("stretch", settings.stretch);
        const auto storedPositionsWith = [](const tt::Json& data, const tt::Json& empty) -> const tt::Json& {
            const auto found = data.find("positions");
            return found != data.end() && found->is_object() ? *found : empty;
        };
        const tt::Json empty = tt::Json::object();
        const tt::Json& stored = storedPositionsWith(data, empty);
        const auto offset = [&](const char* key, tt::TouchPoint fallback) {
            const auto found = stored.find(key);
            if(found == stored.end() || !found->is_array() || found->size() != 2 ||
               !(*found)[0].is_number() || !(*found)[1].is_number())
                return fallback;
            const auto x = (*found)[0].get<double>(), y = (*found)[1].get<double>();
            const tt::TouchPoint candidate{ float(x), float(y) };
            return plausiblePosition(candidate) ? candidate : fallback;
        };
        static constexpr std::array<const char*, tt::touchButtonCount> keys{ "a", "b", "c", "n" };
        for(unsigned index = 0; index < tt::touchButtonCount; ++index)
            settings.positions.buttons[index] = offset(keys[index], settings.positions.buttons[index]);
        settings.positions.pad = offset("pad_position", settings.positions.pad);
    } catch(const tt::Json::exception&) {
    }
    return settings;
}

// Throws when the file cannot be written; the caller keeps the old file then.
inline void saveAndroidSettings(const std::filesystem::path& file, const AndroidSettings& settings) {
    const auto offset = [](tt::TouchPoint point) { return tt::Json::array({ point.x, point.y }); };
    tt::Json positions = tt::Json::object();
    static constexpr std::array<const char*, tt::touchButtonCount> keys{ "a", "b", "c", "n" };
    for(unsigned index = 0; index < tt::touchButtonCount; ++index) positions[keys[index]] = offset(settings.positions.buttons[index]);
    positions["pad_position"] = offset(settings.positions.pad);
    const auto data = tt::Json{ { "buttons", settings.sizes.buttons },
                                { "pad", settings.sizes.pad },
                                { "vibration", settings.vibration },
                                { "hard", settings.hard },
                                { "stretch", settings.stretch },
                                { "positions", positions } };
    std::ofstream stream(file, std::ios::binary | std::ios::trunc);
    stream << data.dump(2) << '\n';
    stream.close();
    if(!stream) throw std::runtime_error("Cannot save Android settings");
}
