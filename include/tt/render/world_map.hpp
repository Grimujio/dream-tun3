#pragma once
#include "tt/render/scene.hpp"
#include <array>
#include <optional>
namespace tt {
std::vector<uint32_t> renderWorldMap(const Scene& scene,std::optional<std::array<int,2>> position);
}
