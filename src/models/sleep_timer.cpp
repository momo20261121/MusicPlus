#include "models/sleep_timer.hpp"

#include <algorithm>

namespace music {

void SleepTimer::choose(std::size_t choice, std::uint64_t now_ms) noexcept
{
    _choice = choice < kChoices.size() ? choice : 0;
    const int minutes = kChoices[_choice];
    _ends_at_ms = minutes > 0 ? now_ms + static_cast<std::uint64_t>(minutes) * 60000ULL : 0;
}

std::optional<std::int64_t> SleepTimer::remainingMs(std::uint64_t now_ms) const noexcept
{
    if (kChoices[_choice] <= 0) {
        return std::nullopt;
    }
    return std::max<std::int64_t>(0, static_cast<std::int64_t>(_ends_at_ms) - static_cast<std::int64_t>(now_ms));
}

float SleepTimer::volume(std::uint64_t now_ms) const noexcept
{
    const auto remaining = remainingMs(now_ms);
    if (!remaining || *remaining >= kFadeMs) {
        return 1.0f;
    }
    return static_cast<float>(*remaining) / static_cast<float>(kFadeMs);
}

bool SleepTimer::expired(std::uint64_t now_ms) const noexcept
{
    const auto remaining = remainingMs(now_ms);
    return remaining && *remaining == 0;
}

std::string SleepTimer::choiceName(std::size_t choice)
{
    if (choice == 0 || choice >= kChoices.size()) {
        return "Off";
    }
    if (choice == kEndOfSong) {
        return "End of song";
    }
    return std::to_string(kChoices[choice]) + " min";
}

std::string SleepTimer::describe(std::uint64_t now_ms) const
{
    if (const auto remaining = remainingMs(now_ms)) {
        // Rounded up, so it reads "1 min left" until it ends.
        return std::to_string((*remaining + 59999) / 60000) + " min left";
    }
    return choiceName(_choice);
}

}  // namespace music
