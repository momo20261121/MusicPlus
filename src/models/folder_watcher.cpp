#include "models/folder_watcher.hpp"

#include <spdlog/spdlog.h>

#include <utility>

#if defined(__linux__)
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/inotify.h>
#include <unistd.h>

#include <array>
#include <cstdint>
#endif

namespace music {
namespace {

// Changes closer together than this are one change, so copying an album rescans once.
constexpr int kQuietMs = 2000;

}  // namespace

FolderWatcher::FolderWatcher(std::vector<std::filesystem::path> roots, std::function<void()> changed)
    : _roots(std::move(roots)), _changed(std::move(changed))
{
}

FolderWatcher::~FolderWatcher() { stop(); }

#if defined(__linux__)

void FolderWatcher::start()
{
    if (_running) {
        return;
    }
    _inotify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    _wake = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (_inotify < 0 || _wake < 0) {
        spdlog::warn("FolderWatcher: cannot watch the music folders; new music appears after a restart");
        stop();
        return;
    }
    for (const auto& root : _roots) {
        watchTree(root);
    }
    _running = true;
    _thread = std::thread([this] { run(); });
}

void FolderWatcher::stop()
{
    if (_running.exchange(false) && _wake >= 0) {
        const std::uint64_t one = 1;
        [[maybe_unused]] const auto written = write(_wake, &one, sizeof(one));
    }
    if (_thread.joinable()) {
        _thread.join();
    }
    if (_inotify >= 0) {
        close(_inotify);
        _inotify = -1;
    }
    if (_wake >= 0) {
        close(_wake);
        _wake = -1;
    }
}

void FolderWatcher::watchFolder(const std::filesystem::path& folder)
{
    constexpr std::uint32_t kEvents =
        IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_CLOSE_WRITE | IN_DELETE_SELF | IN_MOVE_SELF;
    const int watch = inotify_add_watch(_inotify, folder.c_str(), kEvents);
    if (watch >= 0) {
        _folders[watch] = folder;
    }
}

void FolderWatcher::watchTree(const std::filesystem::path& folder)
{
    std::error_code error;
    if (!std::filesystem::is_directory(folder, error)) {
        return;
    }
    watchFolder(folder);
    for (auto it = std::filesystem::recursive_directory_iterator(
             folder, std::filesystem::directory_options::skip_permission_denied, error);
         !error && it != std::filesystem::recursive_directory_iterator(); it.increment(error)) {
        if (it->is_directory(error)) {
            watchFolder(it->path());
        }
    }
}

void FolderWatcher::run()
{
    std::array<pollfd, 2> fds{{{_inotify, POLLIN, 0}, {_wake, POLLIN, 0}}};
    bool pending = false;
    alignas(inotify_event) std::array<char, 4096> buffer{};
    while (_running) {
        // Sleep until something changes; once it has, until it has been quiet for kQuietMs.
        const int ready = poll(fds.data(), fds.size(), pending ? kQuietMs : -1);
        if (ready < 0) {
            continue;  // interrupted
        }
        if (fds[1].revents != 0) {
            return;
        }
        if (ready == 0) {
            pending = false;
            spdlog::info("FolderWatcher: the music folders changed; rescanning");
            _changed();
            continue;
        }
        for (;;) {
            const ssize_t length = read(_inotify, buffer.data(), buffer.size());
            if (length <= 0) {
                break;
            }
            for (ssize_t offset = 0; offset < length;) {
                const auto* event = reinterpret_cast<const inotify_event*>(buffer.data() + offset);
                // Watch folders as they appear, such as a newly copied album.
                if ((event->mask & IN_ISDIR) && (event->mask & (IN_CREATE | IN_MOVED_TO)) && event->len > 0) {
                    const auto parent = _folders.find(event->wd);
                    if (parent != _folders.end()) {
                        watchTree(parent->second / event->name);
                    }
                }
                if (event->mask & IN_IGNORED) {
                    _folders.erase(event->wd);  // the folder is gone
                }
                offset += static_cast<ssize_t>(sizeof(inotify_event) + event->len);
            }
            pending = true;
        }
    }
}

#else

void FolderWatcher::start() {}
void FolderWatcher::stop() {}
void FolderWatcher::watchTree(const std::filesystem::path&) {}
void FolderWatcher::watchFolder(const std::filesystem::path&) {}
void FolderWatcher::run() {}

#endif

}  // namespace music
