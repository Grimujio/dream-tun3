#pragma once
#include "tt/core/content.hpp"
#include <string_view>

namespace tt {
enum class EventExecutor {Control,Event,Scene};
EventExecutor eventExecutor(std::string_view name);
std::string validateEventNodeShape(const Json& instruction);
}
