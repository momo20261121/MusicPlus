#pragma once

#include "input/key_map.hpp"
#include "models/play_queue.hpp"
#include "views/action_bar.hpp"

#include <array>
#include <functional>
#include <string>

namespace music {

// One of the five buttons over keys 4 to 8: the key's Help label and action, and how the
// button looks right now. An unavailable button is dimmed and its key does nothing, but
// Help still lists it, unlike a disabled Command.
struct BarButton {
    Command command;
    std::function<std::string()> icon;   // an image under images/
    std::function<std::string()> badge;  // optional; an empty name hides it
    std::function<bool()> available;     // optional; empty means always
};

using BarButtons = std::array<BarButton, ActionBar::kSlots>;

// Binds keys 4 to 8 to the buttons, left to right.
void bindActionBar(KeyMap& keys, const BarButtons& buttons);
// Shows the buttons' current icons and dims the unavailable ones. Call every frame.
void showActionBar(ActionBar* bar, const BarButtons& buttons);

// Shuffle's icon: the shuffle arrows, or an in-order list when it is off.
std::string shuffleIcon(bool shuffle);
// Repeat's icon: loop arrows, with a 1 for One and crossed out for Off.
std::string repeatIcon(RepeatMode repeat);
// One icon for what the queue does besides playing in order, or empty: Repeat One first, then
// Shuffle, then Repeat All.
std::string queueModeBadge(const PlayQueue& queue);

}  // namespace music
