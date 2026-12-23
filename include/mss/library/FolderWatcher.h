#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace mss::library {

// Poll-based folder monitor. Qt's QFileSystemWatcher covers open handles, but a
// poller keeps working for network shares and for the headless test build, and
// it never exhausts the OS watch limit on large libraries.
class FolderWatcher {
public:
    using Callback = std::function<void(const std::string& root)>;

    FolderWatcher() = default;
    ~FolderWatcher();
    FolderWatcher(const FolderWatcher&) = delete;
    FolderWatcher& operator=(const FolderWatcher&) = delete;

    void setRoots(std::vector<std::string> roots);
    void setIntervalSeconds(int seconds);
    void setCallback(Callback callback);

    void start();
    void stop();
    [[nodiscard]] bool running() const { return running_.load(); }

    // One pass over the roots. Returns the roots that changed since last time.
    std::vector<std::string> pollOnce();

private:
    void loop();

    mutable std::mutex mutex_;
    std::vector<std::string> roots_;
    std::map<std::string, int64_t> lastStamp_;
    Callback callback_;
    int intervalSeconds_ = 60;
    std::atomic<bool> running_{false};
    std::thread thread_;
};

}  // namespace mss::library
