#pragma once

#include <atomic>
#include <filesystem>
#include <functional>
#include <thread>
#include <unordered_map>
#include <vector>

namespace music {

// Watches folders and everything under them, and calls `changed` once files stop changing for
// a moment, such as after music is copied in. It sleeps until the system reports a change, so it
// costs nothing while idle. Linux only; elsewhere it does nothing.
class FolderWatcher {
public:
    FolderWatcher(std::vector<std::filesystem::path> roots, std::function<void()> changed);
    ~FolderWatcher();

    FolderWatcher(const FolderWatcher&) = delete;
    FolderWatcher& operator=(const FolderWatcher&) = delete;

    void start();
    void stop();

private:
    std::vector<std::filesystem::path> _roots;
    std::function<void()> _changed;
    std::thread _thread;
    int _inotify = -1;
    int _wake = -1;  // an eventfd that stop() signals
    std::atomic<bool> _running{false};
    std::unordered_map<int, std::filesystem::path> _folders;  // each watch's folder

    void run();
    void watchTree(const std::filesystem::path& folder);
    void watchFolder(const std::filesystem::path& folder);
};

}  // namespace music
