#pragma once

#include "core/music_types.hpp"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace music {

struct LibraryConfig {
    std::vector<std::filesystem::path> roots;
    std::filesystem::path database_path;
    std::filesystem::path cache_dir;
};

// The Cover Flow album id a track belongs to, or empty when the track has no album.
std::string albumIdForTrack(const Track& track);
// The tracks a Cover Flow card holds, as positions in snapshot.tracks, in album order. All Music
// holds every track; the setup guides hold none.
std::vector<std::size_t> albumTrackIndices(const LibrarySnapshot& snapshot, const Album& album);

class MusicLibraryModel {
public:
    explicit MusicLibraryModel(LibraryConfig config);
    ~MusicLibraryModel();

    MusicLibraryModel(const MusicLibraryModel&) = delete;
    MusicLibraryModel& operator=(const MusicLibraryModel&) = delete;

    void start();
    void stop();
    std::shared_ptr<const LibrarySnapshot> snapshot() const;
    ScanState scanState() const;
    void requestRescan();

    // Loudness levelling: measured 500 Hz to 2 kHz loudness and full-spectrum peak.
    struct TrackLoudness {
        double lufs = 0.0;
        float peak = 1.0f;
    };
    std::optional<TrackLoudness> loudnessOf(const std::filesystem::path& path) const;
    // Measures tracks without loudness in the background, a few seconds each, while on.
    void setMeasureLoudness(bool measure);
    // Tracks still to measure.
    std::size_t loudnessPending() const;

private:
    class Impl;
    std::unique_ptr<Impl> _impl;
};

}  // namespace music
