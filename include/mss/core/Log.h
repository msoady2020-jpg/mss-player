#pragma once

#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace mss {

enum class LogLevel { Trace = 0, Debug, Info, Warn, Error };

// Process-wide log with a bounded in-memory ring (for the diagnostics view) and
// an optional file sink. Thread-safe: the mpv event thread logs into it too.
class Log {
public:
    static Log& instance();

    void setLevel(LogLevel level);
    [[nodiscard]] LogLevel level() const;
    bool openFile(const std::string& path);
    void closeFile();

    void write(LogLevel level, std::string_view tag, std::string_view message);

    [[nodiscard]] std::vector<std::string> tail(size_t count) const;
    [[nodiscard]] std::string dump() const;
    void clear();

    using Sink = std::function<void(LogLevel, const std::string&)>;
    void setSink(Sink sink);

    static const char* levelName(LogLevel level);

private:
    Log() = default;

    mutable std::mutex mutex_;
    LogLevel level_ = LogLevel::Info;
    std::deque<std::string> ring_;
    std::vector<char> fileBuffer_;
    void* file_ = nullptr;
    Sink sink_;
};

void logTrace(std::string_view tag, std::string_view message);
void logDebug(std::string_view tag, std::string_view message);
void logInfo(std::string_view tag, std::string_view message);
void logWarn(std::string_view tag, std::string_view message);
void logError(std::string_view tag, std::string_view message);

}  // namespace mss
