#pragma once

#include "core/music_types.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>
#include <string>
#include <vector>

namespace music {

// What happens after the last track, or after each track for One.
enum class RepeatMode : std::uint8_t {
    Off = 0,
    All,
    One,
};

struct QueueEntry {
    std::uint64_t id = 0;  // unique while queued; selections and edits refer to entries by it
    Track track;
    // The track's position in the list playback started from, or kAdded for tracks added
    // with Play Next or Add to Queue.
    std::size_t source_index = 0;

    static constexpr std::size_t kAdded = std::numeric_limits<std::size_t>::max();
    bool added() const noexcept { return source_index == kAdded; }
};

// What plays, in play order. It knows the list playback started from, so Shuffle can be
// turned off again.
class PlayQueue {
public:
    static constexpr std::size_t kNone = std::numeric_limits<std::size_t>::max();

    PlayQueue();

    // Starts over with `tracks`, the list playback starts from, at `start`.
    // In Shuffle, `start` plays first and the rest follow in random order.
    void replace(std::vector<Track> tracks, std::size_t start, std::string source_name);
    // Shuffle All: every track in random order, with Shuffle turned on.
    void replaceShuffled(std::vector<Track> tracks, std::string source_name);
    void clear();
    // Leaves only the current entry, as the whole queue; nothing current clears everything.
    void keepOnlyCurrent();

    // Plays right after the current track. Into an empty queue, it becomes the queue.
    void playNext(Track track);
    // Plays after the tracks already added after the current track.
    void addToQueue(Track track);
    // A whole album or list, in its order: right after the current track, or after the tracks
    // already added there.
    void playNext(const std::vector<Track>& tracks);
    void addToQueue(const std::vector<Track>& tracks);
    // Returns true when the removed entry was the current one; the next entry, if any,
    // becomes current.
    bool remove(std::uint64_t entry_id);
    // Moves an entry to play right after the current one.
    bool moveToNext(std::uint64_t entry_id);
    // Moves an entry `offset` places up (negative) or down, stopping at the ends. Like the other
    // edits, turning Shuffle off afterwards restores the album or list order.
    bool move(std::uint64_t entry_id, int offset);
    bool jump(std::uint64_t entry_id);

    // Turning Shuffle on shuffles everything after the current track, added tracks too. Turning
    // it off restores the order playback started in, with the added tracks still to play next.
    void setShuffle(bool shuffle);
    void toggleShuffle() { setShuffle(!_shuffle); }
    void setRepeat(RepeatMode repeat);
    // Off, then All, then One.
    void cycleRepeat();

    // Moves to the next entry. Automatic advances follow Repeat: One repeats the track, and Off
    // stops after the last entry. Returns the new current entry, or nullptr.
    const QueueEntry* advance(bool automatic);
    // The entry advance(automatic) would move to, without moving; nullptr where it would stop.
    const QueueEntry* peekAdvance(bool automatic) const noexcept;
    const QueueEntry* retreat();
    // Previous restarts the current track once it has played this long, as most players do.
    static constexpr std::int64_t kRestartAfterMs = 5000;
    // True when Previous should restart the current track instead of retreating: it has played
    // kRestartAfterMs, or it is the first entry with Repeat off.
    bool previousRestarts(std::int64_t position_ms) const noexcept;

    bool empty() const noexcept { return _entries.empty(); }
    const std::vector<QueueEntry>& entries() const noexcept { return _entries; }
    const QueueEntry* current() const noexcept;
    std::size_t currentIndex() const noexcept { return _current; }
    std::size_t indexOf(std::uint64_t entry_id) const noexcept;
    bool shuffle() const noexcept { return _shuffle; }
    RepeatMode repeat() const noexcept { return _repeat; }
    const std::string& sourceName() const noexcept { return _source_name; }
    // True when `tracks` is the list playback started from.
    bool hasSource(const std::vector<Track>& tracks) const;
    // The entry for position `source_index` of the source list, or nullptr.
    const QueueEntry* sourceEntry(std::size_t source_index) const;
    // Changes whenever the queue does, so views know when to redraw.
    std::uint64_t revision() const noexcept { return _revision; }

    void seed(std::uint32_t seed) { _random.seed(seed); }

    // For restoring a saved queue.
    struct State {
        std::vector<QueueEntry> entries;  // ids are reassigned
        std::vector<std::int64_t> source_ids;
        std::size_t current = kNone;
        bool shuffle = false;
        RepeatMode repeat = RepeatMode::Off;
        std::string source_name;
    };
    State state() const;
    void restore(State state);

private:
    std::vector<QueueEntry> _entries;
    std::vector<std::int64_t> _source_ids;
    std::size_t _current = kNone;
    bool _shuffle = false;
    RepeatMode _repeat = RepeatMode::Off;
    std::string _source_name;
    std::uint64_t _next_id = 1;
    std::uint64_t _revision = 0;
    std::mt19937 _random;

    QueueEntry makeEntry(Track track, std::size_t source_index);
    void insertAdded(std::size_t position, Track track);
    void shuffleUpcoming();
    void restoreOrder();
    void changed() noexcept { ++_revision; }
    std::size_t advanceIndex(bool automatic) const noexcept;
};

const char* repeatModeName(RepeatMode repeat) noexcept;

}  // namespace music
