#include "Diagnostics.h"

#include <algorithm>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <mutex>
#include <string>
#include <vector>

#include "mss/Version.h"

#if defined(_WIN32)
#include <windows.h>
#include <tlhelp32.h>
#else
#include <cstdlib>
#include <unistd.h>
#endif

namespace mss::diag {
namespace {

std::mutex g_mutex;
std::string g_dir;
std::string g_diag;
std::string g_crash;
bool g_installed = false;
bool g_silent = false;

}  // namespace

std::string exeDirectory() {
#if defined(_WIN32)
    char buffer[MAX_PATH * 4] = {};
    const DWORD length = GetModuleFileNameA(nullptr, buffer, static_cast<DWORD>(sizeof(buffer)));
    std::string path(buffer, length);
    const size_t slash = path.find_last_of("\\/");
    return slash == std::string::npos ? std::string(".") : path.substr(0, slash);
#else
    char buffer[4096] = {};
    const ssize_t length = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    std::string path(buffer, length > 0 ? static_cast<size_t>(length) : 0);
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? std::string(".") : path.substr(0, slash);
#endif
}

namespace {

bool writableDirectory(const std::string& dir) {
#if defined(_WIN32)
    CreateDirectoryA(dir.c_str(), nullptr);
    const std::string probe = dir + "\\.mss-write-test";
    HANDLE file = CreateFileA(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY,
                              nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    CloseHandle(file);
    DeleteFileA(probe.c_str());
    return true;
#else
    const std::string probe = dir + "/.mss-write-test";
    std::FILE* file = std::fopen(probe.c_str(), "wb");
    if (!file) return false;
    std::fclose(file);
    std::remove(probe.c_str());
    return true;
#endif
}

std::string envValue(const char* name) {
#if defined(_WIN32)
    char buffer[MAX_PATH * 4] = {};
    const DWORD length = GetEnvironmentVariableA(name, buffer, static_cast<DWORD>(sizeof(buffer)));
    return length > 0 && length < sizeof(buffer) ? std::string(buffer, length) : std::string();
#else
    const char* value = std::getenv(name);
    return value ? std::string(value) : std::string();
#endif
}

void resolveDirectory() {
    if (!g_dir.empty()) return;
    const std::string base = exeDirectory();
    std::vector<std::string> candidates;
    candidates.push_back(base + "/logs");
#if defined(_WIN32)
    const std::string local = envValue("LOCALAPPDATA");
    if (!local.empty()) candidates.push_back(local + "\\MSS Player\\logs");
    const std::string temp = envValue("TEMP");
    if (!temp.empty()) candidates.push_back(temp + "\\MSS Player");
#else
    const std::string home = envValue("HOME");
    if (!home.empty()) candidates.push_back(home + "/.local/share/mss-player/logs");
    candidates.push_back("/tmp/mss-player");
#endif
    for (const auto& candidate : candidates) {
        if (writableDirectory(candidate)) {
            g_dir = candidate;
            break;
        }
    }
    if (g_dir.empty()) g_dir = base;
    g_diag = g_dir + "/mss-player-diag.log";
    g_crash = g_dir + "/mss-player-crash.txt";
}

void appendLine(const std::string& line) {
    resolveDirectory();
    std::FILE* file = std::fopen(g_diag.c_str(), "ab");
    if (!file) return;
    std::fputs(line.c_str(), file);
    std::fputc('\n', file);
    std::fclose(file);
}

std::string timestamp() {
    char buffer[64] = {};
    std::time_t now = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &local);
    return buffer;
}

#if defined(_WIN32)
std::string narrow(const wchar_t* text) {
    if (!text || !*text) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) return {};
    std::string out(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), size, nullptr, nullptr);
    out.resize(static_cast<size_t>(size - 1));
    return out;
}

std::string moduleForAddress(void* address) {
    MEMORY_BASIC_INFORMATION info{};
    if (!address || VirtualQuery(address, &info, sizeof(info)) == 0 || !info.AllocationBase) return "unknown";
    char path[MAX_PATH * 4] = {};
    if (GetModuleFileNameA(static_cast<HMODULE>(info.AllocationBase), path, sizeof(path)) == 0) return "unknown";
    const std::string full(path);
    const size_t slash = full.find_last_of("\\/");
    return slash == std::string::npos ? full : full.substr(slash + 1);
}

// Dumps every loaded DLL whose name matters for a Qt/mpv start-up failure.
void dumpModules() {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, GetCurrentProcessId());
    if (snapshot == INVALID_HANDLE_VALUE) return;
    MODULEENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    std::vector<std::string> lines;
    if (Module32First(snapshot, &entry)) {
        do {
            const std::string name = narrow(entry.szModule);
            const bool interesting = name.rfind("Qt6", 0) == 0 || name.find("mpv") != std::string::npos ||
                                     name.rfind("vcruntime", 0) == 0 || name.rfind("msvcp", 0) == 0 ||
                                     name.rfind("concrt", 0) == 0 || name == "opengl32.dll";
            if (!interesting) continue;
            lines.push_back("  module " + name + " <- " + narrow(entry.szExePath));
        } while (Module32Next(snapshot, &entry));
    }
    CloseHandle(snapshot);
    for (const auto& line : lines) appendLine(line);
}

LONG WINAPI crashFilter(EXCEPTION_POINTERS* info) {
    const std::string module = moduleForAddress(info && info->ExceptionRecord ? info->ExceptionRecord->ExceptionAddress
                                                                            : nullptr);
    char code[64] = {};
    std::snprintf(code, sizeof(code), "0x%08lX",
                  info && info->ExceptionRecord ? static_cast<unsigned long>(info->ExceptionRecord->ExceptionCode)
                                                : 0UL);
    std::string details = "exception=" + std::string(code) + " module=" + module;
    if (info && info->ExceptionRecord) {
        char address[64] = {};
        std::snprintf(address, sizeof(address), " address=%p", info->ExceptionRecord->ExceptionAddress);
        details += address;
    }
    writeCrashReport(module, details);

    if (g_silent) {
        TerminateProcess(GetCurrentProcess(), 3);
        return EXCEPTION_EXECUTE_HANDLER;
    }
    // Print the exact files that exist, with the separators Explorer shows.
    auto native = [](std::string path) {
#if defined(_WIN32)
        std::replace(path.begin(), path.end(), '/', '\\');
#endif
        return path;
    };
    const std::string message = "MSS Player stopped unexpectedly.\n\n" + details +
                                "\n\nThe details are saved in these two files:\n" + native(crashPath()) + "\n" +
                                native(diagPath()) +
                                "\n\nPlease send these two files back so the crash can be fixed.";
    MessageBoxA(nullptr, message.c_str(), "MSS Player", MB_ICONERROR | MB_OK | MB_SETFOREGROUND);
    TerminateProcess(GetCurrentProcess(), 3);
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

void onTerminate() {
    writeCrashReport("std::terminate", "an unhandled C++ exception or a std::terminate() call ended the process");
    std::abort();
}

}  // namespace

const std::string& logDirectory() {
    resolveDirectory();
    return g_dir;
}

std::string diagPath() {
    resolveDirectory();
    return g_diag;
}

std::string crashPath() {
    resolveDirectory();
    return g_crash;
}

void setSilent(bool silent) { g_silent = silent; }

void note(const std::string& line) {
    std::lock_guard<std::mutex> lock(g_mutex);
    appendLine(timestamp() + " " + line);
}

void writeCrashReport(const std::string& module, const std::string& details) {
    std::lock_guard<std::mutex> lock(g_mutex);
    resolveDirectory();
#if defined(_WIN32)
    HANDLE file = CreateFileA(g_crash.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                              nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        const std::string body = timestamp() + "\nmodule=" + module + "\n" + details + "\n";
        DWORD written = 0;
        WriteFile(file, body.data(), static_cast<DWORD>(body.size()), &written, nullptr);
        CloseHandle(file);
    }
#else
    std::FILE* file = std::fopen(g_crash.c_str(), "wb");
    if (file) {
        std::fprintf(file, "%s\nmodule=%s\n%s\n", timestamp().c_str(), module.c_str(), details.c_str());
        std::fclose(file);
    }
#endif
    appendLine(timestamp() + " CRASH module=" + module + " " + details);
}

std::string lastCrashModule() {
    resolveDirectory();
    std::FILE* file = std::fopen(g_crash.c_str(), "rb");
    if (!file) return {};
    char buffer[512] = {};
    const size_t read = std::fread(buffer, 1, sizeof(buffer) - 1, file);
    std::fclose(file);
    const std::string text(buffer, read);
    const std::string marker = "module=";
    const size_t at = text.find(marker);
    if (at == std::string::npos) return "unknown";
    const size_t end = text.find('\n', at);
    return text.substr(at + marker.size(), end == std::string::npos ? std::string::npos : end - at - marker.size());
}

void install() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_installed) return;
    g_installed = true;
    resolveDirectory();
    appendLine(std::string("--- MSS Player ") + MSS_VERSION + " starting " + timestamp());
    appendLine("  exe dir: " + exeDirectory());
    appendLine("  log dir: " + g_dir);
    appendLine("  working dir: " + [] {
        char buffer[4096] = {};
#if defined(_WIN32)
        GetCurrentDirectoryA(sizeof(buffer), buffer);
#else
        if (!getcwd(buffer, sizeof(buffer))) buffer[0] = '\0';
#endif
        return std::string(buffer);
    }());
#if defined(_WIN32)
    dumpModules();
    SetUnhandledExceptionFilter(crashFilter);
    _set_purecall_handler([]() { writeCrashReport("purecall", "a pure virtual call reached a dead object"); });
    _set_invalid_parameter_handler(
        [](const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, uintptr_t) {
            writeCrashReport("invalid_parameter", "a CRT function rejected its arguments");
        });
#endif
    std::set_terminate(onTerminate);
}

}  // namespace mss::diag
