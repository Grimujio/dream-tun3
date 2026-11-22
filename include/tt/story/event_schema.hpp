#pragma once
#include <string_view>

namespace tt {
enum class EventExecutor {Control,Event,Scene};
EventExecutor eventExecutor(std::string_view name);
}
