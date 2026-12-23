#include "mss/core/Log.h"

#include <cstdio>
#include <ctime>

#include "mss/core/Time.h"

namespace mss {
namespace {
constexpr size_t kRingSize = 2000;
}

Log& Log::instance() {
    static Log log;
    return log;
}

void Log::setLevel(LogLevel level) {
    std::lock_guard<std::mutex> lock(mutex_);
    level_ = level;
}

LogLevel Log::level() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return level_;
}

bool Log::openFile(const std::string& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_) {
        std::fclose(static_cast<std::FILE*>(file_));
        file_ = nullptr;
    }
    std::FILE* f = std::fopen(path.c_str(), "ab");
    if (!f) return false;
    file_ = f;
    return true;
}

void Log::closeFile() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_) {
        std::fclose(static_cast<std::FILE*>(file_));
        file_ = nullptr;
    }
}

const char* Log::levelName(LogLevel level) {
    switch (level) {
        case LogLevel::Trace: return "TRACE";
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info: return "INFO";
        case LogLevel::Warn: return "WARN";
        case LogLevel::Error: return "ERROR";
    }
    return "INFO";
}

void Log::write(LogLevel level, std::string_view tag, std::string_view message) {
    Sink sinkCopy;
    std::string line;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (level < level_) return;
        line.reserve(tag.size() + message.size() + 40);
        line += timeutil::formatDateTime(timeutil::nowUnix());
        line += " [";
        line += levelName(level);
        line += "] ";
        line += tag;
        line += ": ";
        line += message;
        ring_.push_back(line);
        while (ring_.size() > kRingSize) ring_.pop_front();
        if (file_) {
            std::fputs(line.c_str(), static_cast<std::FILE*>(file_));
            std::fputc('\n', static_cast<std::FILE*>(file_));
            std::fflush(static_cast<std::FILE*>(file_));
        }
        sinkCopy = sink_;
    }
    if (sinkCopy) sinkCopy(level, line);
}

std::vector<std::string> Log::tail(size_t count) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> out;
    const size_t start = ring_.size() > count ? ring_.size() - count : 0;
    for (size_t i = start; i < ring_.size(); ++i) out.push_back(ring_[i]);
    return out;
}

std::string Log::dump() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string out;
    for (const auto& line : ring_) {
        out += line;
        out.push_back('\n');
    }
    return out;
}

void Log::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    ring_.clear();
}

void Log::setSink(Sink sink) {
    std::lock_guard<std::mutex> lock(mutex_);
    sink_ = std::move(sink);
}

void logTrace(std::string_view tag, std::string_view message) {
    Log::instance().write(LogLevel::Trace, tag, message);
}
void logDebug(std::string_view tag, std::string_view message) {
    Log::instance().write(LogLevel::Debug, tag, message);
}
void logInfo(std::string_view tag, std::string_view message) {
    Log::instance().write(LogLevel::Info, tag, message);
}
void logWarn(std::string_view tag, std::string_view message) {
    Log::instance().write(LogLevel::Warn, tag, message);
}
void logError(std::string_view tag, std::string_view message) {
    Log::instance().write(LogLevel::Error, tag, message);
}

}  // namespace mss
