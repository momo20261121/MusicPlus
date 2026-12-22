#pragma once

#include "core/music_types.hpp"
#include "models/app_settings.hpp"
#include "models/play_queue.hpp"
#include "models/play_queue_store.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace music {

enum class PlaybackState : std::uint8_t {
    Stopped = 0,
    Playing,
    Paused,
    Error,
};

struct PlaybackSnapshot {
    PlaybackState state = PlaybackState::Stopped;
    std::int64_t track_id = 0;
    std::filesystem::path path;
    std::string title;
    std::string artist;
    std::string album;
    std::int64_t duration_ms = 0;
    std::int64_t position_ms = 0;
    std::array<float, 6> spectrum{};
    std::string error;
    std::uint64_t revision = 0;

    bool hasTrack() const noexcept { return track_id != 0 && !path.empty(); }
};

// A track's loudness, for loudness levelling.
struct TrackLoudness {
    double lufs = 0.0;
    float peak = 1.0f;  // the largest sample, 1.0 being full scale
};
using LoudnessLookup = std::function<std::optional<TrackLoudness>(const std::filesystem::path&)>;

// The gain, in dB, that brings the measured midrange loudness to the -14 dB target,
// limited by the full-spectrum peak to prevent clipping, and at most +12 dB.
constexpr double kLevellingTargetLufs = -14.0;
double levellingGainDb(double lufs, float peak);

class PlaybackModel {
public:
    PlaybackModel();
    ~PlaybackModel();

    PlaybackModel(const PlaybackModel&) = delete;
    PlaybackModel& operator=(const PlaybackModel&) = delete;

    // Plays `tracks` from `start`. Picking from the list the queue came from jumps within the
    // queue instead of replacing it, so edits survive. Picking the current track again pauses
    // or resumes it with `toggle_current`, and otherwise keeps it playing.
    void playList(std::vector<Track> tracks, std::size_t start, std::string source_name, bool toggle_current);
    // Shuffle All: every track in random order.
    void playShuffled(std::vector<Track> tracks, std::string source_name);
    void playNext(const Track& track);
    // Plays `track` now, after the current track in the queue.
    void playNow(const Track& track);
    void addToQueue(const Track& track);
    // A whole album or playlist, in order: right after the current track, or after the tracks
    // already added. Into an empty queue, they become the queue, named `source`, and play.
    void playNext(const std::vector<Track>& tracks, const std::string& source);
    void addToQueue(const std::vector<Track>& tracks, const std::string& source);
    // A whole album or list, in order, playing now: right after the current track, with the
    // rest of the queue after it.
    void playNow(const std::vector<Track>& tracks, const std::string& source);
    void removeEntry(std::uint64_t entry_id);
    // Leaves only the current track, which keeps playing, or empties the queue and stops.
    void clearQueue(bool keep_current);
    void moveEntryToNext(std::uint64_t entry_id);
    // Moves an entry up (negative) or down the queue.
    void moveEntry(std::uint64_t entry_id, int offset);
    // Moves the playing position, staying within the track.
    void seekBy(std::int64_t delta_ms);
    void playEntry(std::uint64_t entry_id);
    bool toggleCurrent();
    bool previous();
    bool next();
    void toggleShuffle();
    void cycleRepeat();
    void pause();
    void stop();
    // Takes effect on the next audio buffer. Disabled, or flat with a 0 dB preamp,
    // bypasses the equalizer.
    void setEqualizer(const std::array<int, kEqBandCount>& gains_db, int preamp_db, bool enabled);
    // The sleep timer's fade: 1 plays as usual, 0 is silent.
    void setFadeVolume(float volume);
    // Loudness levelling: each track plays at the same loudness. Within an album played in order,
    // the whole album moves together, so its quiet and loud songs keep their balance.
    void setLevelling(bool on, LoudnessLookup lookup);
    // The sleep timer's End of song: when the current track ends, the next one loads paused,
    // and this turns itself off.
    void setStopAfterCurrent(bool stop);
    // Whether anything shows the snapshot's spectrum; while nothing does, update() skips it.
    void setSpectrumShown(bool shown);
    bool stopAfterCurrent() const;
    void update(float delta_seconds);
    PlaybackSnapshot snapshot() const;
    const PlayQueue& queue() const;
    SavedQueue savedQueue() const;
    // Restores a saved queue, paused at its position. Audio starts only when it plays.
    void restoreQueue(SavedQueue saved);

private:
    class Impl;
    std::unique_ptr<Impl> _impl;
};

}  // namespace music
