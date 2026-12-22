#pragma once

#include "models/play_queue.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace music {

struct SavedQueue {
    PlayQueue::State queue;
    std::int64_t position_ms = 0;  // in the current track
};

// A text format, one record per line with tab-separated fields:
//   music-queue 1 / mode / current / position / source name, then one line per
//   source track id and one per entry.
std::string serializeQueue(const SavedQueue& saved);
std::optional<SavedQueue> parseQueue(std::string_view text);

bool saveQueue(const std::filesystem::path& path, const SavedQueue& saved);
std::optional<SavedQueue> loadQueue(const std::filesystem::path& path);

}  // namespace music
