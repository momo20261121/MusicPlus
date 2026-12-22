#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace music {

enum class PageId : std::uint8_t {
    CoverFlow = 0,
    AlbumList,
    Playback,
    Info,
    Search,
    Settings,
    Queue,
};

enum class GuideTopic : std::uint8_t {
    None = 0,
    AddMusic,
    CoverArt,
    Lyrics,
};

struct Track {
    std::int64_t id = 0;
    std::filesystem::path path;
    std::string title;
    std::string artist;
    std::string album;
    std::string album_artist;
    std::string genre;
    int year = 0;
    int release_date = 0;  // YYYYMMDD with 00 for an unknown month or day; 0 when unknown
    int track_number = 0;
    int disc_number = 0;
    std::int64_t duration_ms = 0;
    std::uint64_t size_bytes = 0;
    std::int64_t mtime_ns = 0;  // when the file last changed (filesystem clock)
    std::int64_t added_ns = 0;  // when Music+ first found it, on the same clock
    // Measured 500 Hz to 2 kHz loudness, for loudness levelling.
    enum class LoudnessState : std::uint8_t { Unknown = 0, Known, Failed };
    LoudnessState loudness_state = LoudnessState::Unknown;
    double loudness_lufs = 0.0;
    float loudness_peak = 0.0f;  // the largest sample, 1.0 being full scale
    std::filesystem::path cover_path;
    std::filesystem::path embedded_cover_path;
    std::filesystem::path external_cover_path;
    std::uint64_t external_cover_size_bytes = 0;
    std::int64_t external_cover_mtime_ns = 0;
    std::string external_cover_hash;
    std::filesystem::path lyrics_path;
    std::filesystem::path sidecar_lyrics_path;
    std::uint64_t sidecar_lyrics_size_bytes = 0;
    std::int64_t sidecar_lyrics_mtime_ns = 0;
    std::string sidecar_lyrics_hash;
    std::string embedded_lyrics;
};

struct Album {
    std::string id;
    std::string title;
    std::string artist;
    std::string description;
    std::filesystem::path cover_path;
    std::size_t track_count = 0;
    std::int64_t duration_ms = 0;
    int year = 0;                // earliest known track year, 0 when unknown
    int release_date = 0;        // earliest known track date as YYYYMMDD, 0 when unknown
    std::int64_t added_ns = 0;   // when its newest track was added (filesystem clock), for Recently Added
    bool all_music = false;
    bool shuffle_all = false;
    GuideTopic guide_topic = GuideTopic::None;
    // A playlist lists its tracks itself, in its own order, by track id.
    bool playlist = false;
    std::vector<std::int64_t> track_ids;
    std::size_t missing_count = 0;  // entries that aren't in the library
};

struct LibrarySnapshot {
    std::vector<Track> tracks;
    std::vector<Album> albums;
    std::uint64_t revision = 0;
};

enum class ScanPhase : std::uint8_t {
    Idle,
    OpeningDatabase,
    Discovering,
    ReadingMetadata,
    Committing,
    Complete,
    Error,
    Stopped,
};

struct ScanState {
    ScanPhase phase = ScanPhase::Idle;
    std::uint64_t files_discovered = 0;
    std::uint64_t files_processed = 0;
    std::uint64_t files_changed = 0;
    std::uint64_t files_removed = 0;
    std::uint64_t files_failed = 0;
    std::string message;
};

const char* scanPhaseName(ScanPhase phase);

// The library's copy of a track, or nullptr. The path must match too, since ids are reused
// after a rescan.
const Track* findTrack(const LibrarySnapshot& snapshot, std::int64_t id, const std::filesystem::path& path);
// The title to show: the tag, or the file name without its extension.
std::string displayTitle(const Track& track);
// Such as "3:07".
std::string formatDuration(std::int64_t duration_ms);

}  // namespace music
