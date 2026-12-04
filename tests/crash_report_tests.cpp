#include "tt/platform/crash_report.hpp"
#include "build_info.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace fs = std::filesystem;

namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

std::string readAll(const fs::path& file) {
    std::ifstream input(file, std::ios::binary);
    check(static_cast<bool>(input), "Crash report file cannot be opened");
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
}

int main(int argc, char** argv) {
    try {
        check(argc == 2, "Expected an isolated output directory");
        const auto directory = fs::absolute(fs::u8path(argv[1]));
        fs::create_directories(directory);

        const auto report = tt::platform::writeCrashReport(
            directory, "unit-test", 0xC0000005, reinterpret_cast<void*>(0x1234), "test detail");
        check(!report.log.empty() && !report.dump.empty(), "Crash report paths are empty");
        check(fs::exists(report.log), "Crash log was not written");
        check(fs::exists(report.dump), "Minidump was not written");
        check(fs::file_size(report.dump) >= 4, "Minidump is empty");
        const auto dump = readAll(report.dump);
        check(dump.compare(0, 4, "MDMP") == 0, "Minidump has no MDMP signature");
        const auto log = readAll(report.log);
        check(log.find("version: ") != std::string::npos, "Crash log lost the version field");
        check(log.find(tt::build::version) != std::string::npos, "Crash log lost the build version");
        check(log.find(tt::build::revision) != std::string::npos,
              "Crash log lost the build revision");
        check(log.find("0xC0000005") != std::string::npos, "Crash log lost the exception code");
        check(log.find("test detail") != std::string::npos, "Crash log lost the detail");

        check(tt::platform::installCrashReporter(directory), "Crash reporter was not installed");
        check(!tt::platform::installCrashReporter(directory), "Crash reporter installed twice");
        std::cout << "PASS crash log, minidump and build metadata\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
