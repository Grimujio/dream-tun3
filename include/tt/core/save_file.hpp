#pragma once
#include "tt/core/content.hpp"
#include <stdexcept>

namespace tt {
enum class SaveFailure {Unavailable,Read,InvalidData,Write};

class SaveError : public std::runtime_error {
public:
    SaveError(SaveFailure reason,const fs::path& file,const std::string& detail);
    SaveFailure reason() const noexcept {return failure;}
    const std::string& detail() const noexcept {return message;}
private:
    SaveFailure failure;
    std::string message;
};

Json readSaveEnvelope(const fs::path& file);
Json readSaveState(const fs::path& file,const std::string& format);
Json checkedSaveState(const Json& envelope,const std::string& format);
}
