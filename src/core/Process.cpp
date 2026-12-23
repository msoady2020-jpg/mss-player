#include "mss/core/Process.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "mss/core/Fs.h"
#include "mss/core/Log.h"
#include "mss/core/Str.h"

#if defined(_WIN32)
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

ProcessResult runProcess(const std::vector<std::string>& args) {
    ProcessResult result;
    if (args.empty()) {
        result.error = "no command";
        return result;
    }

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
#if defined(_WIN32)
    result.exitCode = status;
#else
    result.exitCode = (status == -1) ? -1 : (status / 256);
#endif
    return result;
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
