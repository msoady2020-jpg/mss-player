#include "mss/library/FolderWatcher.h"

#include <chrono>

#include "mss/core/Fs.h"
#include "mss/core/Log.h"

namespace mss::library {
namespace {

int64_t folderStamp(const std::string& root) {
    if (!fs::isDirectory(root)) return -1;
    int64_t stamp = fs::modifiedTime(root);
    std::error_code ec;
    for (std::filesystem::directory_iterator it(fs::fromUtf8(root), ec), end; !ec && it != end; it.increment(ec)) {
        stamp = std::max(stamp, fs::modifiedTime(fs::toUtf8(it->path())));
        if (it->is_directory(ec)) {
            // One level deeper is enough to catch "Season 2" being created.
            std::error_code innerEc;
            for (std::filesystem::directory_iterator inner(it->path(), innerEc), innerEnd; !innerEc && inner != innerEnd;
                 inner.increment(innerEc)) {
                stamp = std::max(stamp, fs::modifiedTime(fs::toUtf8(inner->path())));
            }
        }
    }
    return stamp;
}

}  // namespace

FolderWatcher::~FolderWatcher() { stop(); }

void FolderWatcher::setRoots(std::vector<std::string> roots) {
    std::lock_guard<std::mutex> lock(mutex_);
    roots_ = std::move(roots);
}

void FolderWatcher::setIntervalSeconds(int seconds) {
    std::lock_guard<std::mutex> lock(mutex_);
    intervalSeconds_ = std::max(10, seconds);
}

void FolderWatcher::setCallback(Callback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    callback_ = std::move(callback);
}

void FolderWatcher::start() {
    if (running_.exchange(true)) return;
    thread_ = std::thread([this] { loop(); });
}

void FolderWatcher::stop() {
    if (!running_.exchange(false)) return;
    if (thread_.joinable()) thread_.join();
}

std::vector<std::string> FolderWatcher::pollOnce() {
    std::vector<std::string> changed;
    std::vector<std::string> roots;
    Callback callback;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        roots = roots_;
        callback = callback_;
    }
    for (const auto& root : roots) {
        const int64_t stamp = folderStamp(root);
        bool isChanged = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const auto it = lastStamp_.find(root);
            if (it == lastStamp_.end()) {
                lastStamp_[root] = stamp;
            } else if (it->second != stamp) {
                it->second = stamp;
                isChanged = true;
            }
        }
        if (isChanged) {
            changed.push_back(root);
            logInfo("watch", "change detected in " + root);
            if (callback) callback(root);
        }
    }
    return changed;
}

void FolderWatcher::loop() {
    while (running_.load()) {
        pollOnce();
        int interval = 60;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            interval = intervalSeconds_;
        }
        for (int waited = 0; waited < interval * 10 && running_.load(); ++waited) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
}

}  // namespace mss::library
