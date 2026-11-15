#pragma once
#include "tt/core/content.hpp"
namespace tt {
Json readSaveEnvelope(const fs::path& file);
Json checkedSaveState(const Json& envelope,const std::string& format,const std::string& identity);
}
