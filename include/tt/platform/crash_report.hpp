#pragma once
#include <filesystem>
#include <string>

namespace tt::platform {

struct CrashReport {
    std::filesystem::path log;
    std::filesystem::path dump;
};

// Installs the process-wide unhandled-exception and std::terminate handlers.
// The first call wins; later calls return false and leave the handlers alone.
bool installCrashReporter(const std::filesystem::path& directory);

// Writes one crash log and one minidump without touching process-wide handlers.
// Never throws; returns empty paths when the report could not be written.
CrashReport writeCrashReport(const std::filesystem::path& directory, const char* kind,
                             unsigned long code, void* address, const std::string& detail);

}
