#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace music {

// Pauses playback later: after a number of minutes, fading out over the last few seconds, or at
// the end of the current song. It isn't saved; quitting Music+ turns it off.
class SleepTimer {
public:
    // Off, then End of song, then minutes.
    static constexpr std::array<int, 7> kChoices{0, -1, 15, 30, 45, 60, 90};
    static constexpr std::size_t kEndOfSong = 1;
    static constexpr std::int64_t kFadeMs = 10000;

    // Starts the choice afresh, from `now_ms`; Off cancels it.
    void choose(std::size_t choice, std::uint64_t now_ms) noexcept;
    void cancel() noexcept { _choice = 0; }
    std::size_t choice() const noexcept { return _choice; }
    bool active() const noexcept { return _choice != 0; }
    bool endOfSong() const noexcept { return _choice == kEndOfSong; }
    // Time left on a minutes timer.
    std::optional<std::int64_t> remainingMs(std::uint64_t now_ms) const noexcept;
    // 1 until the last kFadeMs, then down to 0 as time runs out.
    float volume(std::uint64_t now_ms) const noexcept;
    bool expired(std::uint64_t now_ms) const noexcept;

    // Settings and the status bar: "Off", "End of song", "30 min", or with time left "23 min left".
    static std::string choiceName(std::size_t choice);
    std::string describe(std::uint64_t now_ms) const;

private:
    std::size_t _choice = 0;
    std::uint64_t _ends_at_ms = 0;
};

}  // namespace music
