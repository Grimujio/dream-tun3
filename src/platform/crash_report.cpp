#include "tt/platform/crash_report.hpp"
#include "build_info.hpp"
#include <windows.h>
#include <dbghelp.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <exception>
#include <fstream>
#include <string>

namespace tt::platform {
namespace {
namespace fs = std::filesystem;

std::wstring crashDirectory;
std::atomic<bool> reporterInstalled{false};

std::string timestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t seconds = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
    gmtime_s(&utc, &seconds);
    char buffer[32]{};
    std::strftime(buffer, sizeof(buffer), "%Y%m%d-%H%M%S", &utc);
    return buffer;
}

void writeLog(const fs::path& file, const char* kind, unsigned long code, void* address,
              const std::string& detail) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) return;
    out << "Tunshi III crash report\n"
        << "kind: " << kind << '\n'
        << "version: " << build::version << '\n'
        << "revision: " << build::revision << '\n'
        << "branch: " << build::branch << '\n'
        << "build_time: " << build::timestamp << '\n'
        << "exception_code: 0x" << std::hex << std::uppercase << code << '\n'
        << "exception_address: 0x" << std::hex << std::uppercase
        << reinterpret_cast<uintptr_t>(address) << '\n'
        << "process_id: " << std::dec << GetCurrentProcessId() << '\n'
        << "thread_id: " << GetCurrentThreadId() << '\n'
        << "detail: " << detail << '\n';
}

void writeDump(const fs::path& file, EXCEPTION_POINTERS* pointers) {
    HANDLE handle = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return;
    MINIDUMP_EXCEPTION_INFORMATION information{};
    information.ThreadId = GetCurrentThreadId();
    information.ClientPointers = FALSE;
    information.ExceptionPointers = pointers;
    const BOOL written = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), handle,
                                           MiniDumpNormal, pointers ? &information : nullptr,
                                           nullptr, nullptr);
    CloseHandle(handle);
    if (!written) DeleteFileW(file.c_str());
}

CrashReport writeReport(const fs::path& directory, const char* kind, unsigned long code,
                        void* address, const std::string& detail,
                        EXCEPTION_POINTERS* pointers) noexcept {
    try {
        std::error_code error;
        fs::create_directories(directory, error);
        const auto stem =
            "crash-" + timestamp() + "-" + std::to_string(GetCurrentProcessId()) + "-" + kind;
        CrashReport report{directory / (stem + ".log"), directory / (stem + ".dmp")};
        writeLog(report.log, kind, code, address, detail);
        writeDump(report.dump, pointers);
        return report;
    } catch (...) {
        return {};
    }
}

std::string describe(const EXCEPTION_RECORD* record) {
    if (!record) return "no exception record";
    if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2)
        return record->ExceptionInformation[0] ? "write access violation" : "read access violation";
    return "unhandled exception";
}

LONG WINAPI unhandledException(EXCEPTION_POINTERS* pointers) {
    const auto* record = pointers ? pointers->ExceptionRecord : nullptr;
    const auto code = record ? record->ExceptionCode : 0ul;
    const auto address = record ? record->ExceptionAddress : nullptr;
    const auto report = writeReport(fs::path(crashDirectory), "unhandled-exception", code, address,
                                    describe(record), pointers);
    std::wstring message = L"游戏遇到致命错误，已生成崩溃报告：\n";
    if (report.log.empty()) message = L"游戏遇到致命错误，但崩溃报告写入失败。";
    else message += report.log.wstring();
    MessageBoxW(nullptr, message.c_str(), L"吞食天地 III", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
    return EXCEPTION_EXECUTE_HANDLER;
}

[[noreturn]] void terminateHandler() {
    std::string detail = "std::terminate without an active exception";
    if (std::current_exception()) {
        try {
            throw;
        } catch (const std::exception& error) {
            detail = error.what();
        } catch (...) {
            detail = "unknown exception";
        }
    }
    static_cast<void>(writeReport(fs::path(crashDirectory), "terminate", 0, nullptr, detail, nullptr));
    std::abort();
}

}

bool installCrashReporter(const fs::path& directory) {
    if (reporterInstalled.exchange(true)) return false;
    try {
        std::error_code error;
        fs::create_directories(directory, error);
        crashDirectory = directory.empty() ? fs::current_path().wstring() : directory.wstring();
    } catch (...) {
        crashDirectory.clear();
    }
    SetUnhandledExceptionFilter(unhandledException);
    std::set_terminate(terminateHandler);
    return true;
}

CrashReport writeCrashReport(const fs::path& directory, const char* kind, unsigned long code,
                             void* address, const std::string& detail) {
    return writeReport(directory, kind, code, address, detail, nullptr);
}

}
