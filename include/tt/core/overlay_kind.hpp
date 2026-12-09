#pragma once
#include <cstdint>
#include <optional>
#include <string_view>

namespace tt {
// A door or exit frame drawn over the party while a scene change plays.
enum class OverlayKind : uint8_t { Door, Exit };

inline constexpr const char* overlayKindName(OverlayKind kind) {
    switch(kind) {
    case OverlayKind::Door: return "door";
    case OverlayKind::Exit: return "exit";
    }
    return nullptr;
}

inline std::optional<OverlayKind> parseOverlayKind(std::string_view value) {
    if(value == "door") return OverlayKind::Door;
    if(value == "exit") return OverlayKind::Exit;
    return std::nullopt;
}
} // namespace tt
