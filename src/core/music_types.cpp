#include "core/music_types.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>

namespace music {

const char* scanPhaseName(ScanPhase phase)
{
    switch (phase) {
        case ScanPhase::Idle:
            return "idle";
        case ScanPhase::OpeningDatabase:
            return "opening database";
        case ScanPhase::Discovering:
            return "discovering";
        case ScanPhase::ReadingMetadata:
            return "reading metadata";
        case ScanPhase::Committing:
            return "committing";
        case ScanPhase::Complete:
            return "complete";
        case ScanPhase::Error:
            return "error";
        case ScanPhase::Stopped:
            return "stopped";
    }
    return "unknown";
}

const Track* findTrack(const LibrarySnapshot& snapshot, std::int64_t id, const std::filesystem::path& path)
{
    const auto found = std::find_if(snapshot.tracks.begin(), snapshot.tracks.end(), [&](const Track& candidate) {
        return candidate.id == id && candidate.path == path;
    });
    return found == snapshot.tracks.end() ? nullptr : &*found;
}

std::string displayTitle(const Track& track) { return track.title.empty() ? track.path.stem().string() : track.title; }

std::string formatDuration(std::int64_t duration_ms)
{
    const auto total_seconds = std::max<std::int64_t>(0, duration_ms / 1000);
    std::ostringstream text;
    text << total_seconds / 60 << ':' << std::setw(2) << std::setfill('0') << total_seconds % 60;
    return text.str();
}

}  // namespace music
