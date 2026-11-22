#pragma once
#include <string_view>

namespace tt {
inline constexpr unsigned compiledStorySchema=6;
enum class EventExecutor {Control,Event,Scene};
EventExecutor eventExecutor(std::string_view name);
}
