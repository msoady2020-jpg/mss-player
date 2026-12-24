#include "mss/core/Process.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "mss/core/Fs.h"
#include "mss/core/Log.h"
#include "mss/core/Str.h"

#if defined(_WIN32)
#include <windows.h>
#define popen _popen
#define pclose _pclose
#endif

namespace mss {
namespace {

bool hasSpace(const std::string& value) { return value.find(' ') != std::string::npos; }

std::string quoteForShell(const std::string& value) {
#if defined(_WIN32)
    if (!hasSpace(value) && value.find('"') == std::string::npos && value.find('&') == std::string::npos) return value;
    std::string out = "\"";
    for (const char c : value) {
        if (c == '"') out += "\\\"";
        else out.push_back(c);
    }
    out += "\"";
    return out;
#else
    std::string out = "'";
    for (const char c : value) {
        if (c == '\'') out += "'\\''";
        else out.push_back(c);
    }
    out += "'";
    return out;
#endif
}

std::string extensionForExecutable() {
#if defined(_WIN32)
    return ".exe";
#else
    return "";
#endif
}

}  // namespace

std::string quoteCommandArg(const std::string& arg) { return quoteForShell(arg); }

#if defined(_WIN32)
namespace {

// Quotes one argument the way CreateProcess wants it: the child parses its own
// command line, so a path with spaces has to survive as one argument.
std::string quoteForCreateProcess(const std::string& arg) {
    if (!arg.empty() && arg.find_first_of(" \t\"") == std::string::npos) return arg;
    std::string out = "\"";
    size_t backslashes = 0;
    for (const char c : arg) {
        if (c == '\\') {
            ++backslashes;
            continue;
        }
        if (c == '"') {
            out.append(backslashes * 2 + 1, '\\');
            out.push_back('"');
            backslashes = 0;
            continue;
        }
        out.append(backslashes, '\\');
        backslashes = 0;
        out.push_back(c);
    }
    out.append(backslashes * 2, '\\');
    out.push_back('"');
    return out;
}

std::wstring widenUtf8(const std::string& text) {
    if (text.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0);
    if (size <= 0) return {};
    std::wstring wide(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), wide.data(), size);
    return wide;
}

}  // namespace
#endif

ProcessResult runProcess(const std::vector<std::string>& args) {
    ProcessResult result;
    if (args.empty()) {
        result.error = "no command";
        return result;
    }

#if defined(_WIN32)
    // No cmd.exe in between. The old path built one string and handed it to
    // _popen, so a program under "D:\\MSS Player" was split at the space and
    // cmd reported "'D:\\MSS' is not recognized". CreateProcess gets the
    // arguments as a vector and the path stays whole, spaces and Arabic alike.
    std::string commandLine;
    for (size_t i = 0; i < args.size(); ++i) {
        if (i) commandLine.push_back(' ');
        commandLine += quoteForCreateProcess(args[i]);
    }

    SECURITY_ATTRIBUTES attributes{};
    attributes.nLength = sizeof(attributes);
    attributes.bInheritHandle = TRUE;
    HANDLE readEnd = nullptr;
    HANDLE writeEnd = nullptr;
    if (!CreatePipe(&readEnd, &writeEnd, &attributes, 0)) {
        result.error = "cannot create the output pipe";
        return result;
    }
    SetHandleInformation(readEnd, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    startup.hStdOutput = writeEnd;
    startup.hStdError = writeEnd;
    startup.hStdInput = nullptr;

    PROCESS_INFORMATION process{};
    std::wstring mutableCommand = widenUtf8(commandLine);
    std::wstring applicationName = widenUtf8(args.front());
    const BOOL started = CreateProcessW(applicationName.empty() ? nullptr : applicationName.c_str(),
                                        mutableCommand.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                                        nullptr, &startup, &process);
    CloseHandle(writeEnd);
    if (!started) {
        CloseHandle(readEnd);
        result.error = "cannot start process: " + args.front() + " (error " + std::to_string(GetLastError()) + ")";
        return result;
    }

    result.started = true;
    std::array<char, 4096> buffer{};
    DWORD read = 0;
    while (ReadFile(readEnd, buffer.data(), static_cast<DWORD>(buffer.size()), &read, nullptr) && read > 0) {
        result.output.append(buffer.data(), read);
    }
    CloseHandle(readEnd);
    WaitForSingleObject(process.hProcess, 120000);
    DWORD exitCode = 0;
    GetExitCodeProcess(process.hProcess, &exitCode);
    result.exitCode = static_cast<int>(exitCode);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return result;
#else
    std::string command;
    for (size_t i = 0; i < args.size(); ++i) {
        if (i) command.push_back(' ');
        command += quoteForShell(args[i]);
    }
    command += " 2>&1";

    std::FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) {
        result.error = "cannot start process: " + args.front();
        return result;
    }
    result.started = true;
    std::array<char, 4096> buffer{};
    while (std::fgets(buffer.data(), static_cast<int>(buffer.size()), pipe) != nullptr) {
        result.output.append(buffer.data());
    }
    const int status = pclose(pipe);
    result.exitCode = (status == -1) ? -1 : (status / 256);
    return result;
#endif
}

std::string findExecutable(const std::string& name, const std::string& preferredDir) {
    const std::string exe = name + extensionForExecutable();

    auto existsExecutable = [](const std::string& path) {
        if (!fs::isRegularFile(path)) return false;
#if defined(_WIN32)
        return true;
#else
        return true;
#endif
    };

    if (!preferredDir.empty()) {
        const std::string candidate = fs::join(preferredDir, exe);
        if (existsExecutable(candidate)) return candidate;
    }
    const std::string besideExe = fs::join(fs::executableDir(), exe);
    if (existsExecutable(besideExe)) return besideExe;

#if defined(_WIN32)
    const char* pathEnv = std::getenv("PATH");
    const char separator = ';';
#else
    const char* pathEnv = std::getenv("PATH");
    const char separator = ':';
#endif
    if (pathEnv) {
        std::istringstream stream(pathEnv);
        std::string dir;
        while (std::getline(stream, dir, separator)) {
            if (dir.empty()) continue;
            const std::string candidate = fs::join(dir, exe);
            if (existsExecutable(candidate)) return candidate;
        }
    }
    return {};
}

}  // namespace mss
