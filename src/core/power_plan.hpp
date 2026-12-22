#pragma once

#include <cstdint>

namespace music {

// What the app should do about power right now.
struct PowerPlan {
    bool screen_off = false;  // the screen timeout has passed
    // How long the main loop may rest before its next pass. Keys still wake it at once on
    // the device.
    std::uint32_t rest_ms = 50;
};

// The screen timeout turns the screen off; `screen_off_seconds` 0 means never. The app rests
// between passes, more the less there is to do:
//   screen on:             20 passes a second, enough for its animations
//   screen off, playing:   10 a second, enough to start the next track on time
//   screen off, otherwise: 1 a second
// While a key is held, the loop keeps up so holds and repeats stay on time.
PowerPlan planPower(int screen_off_seconds, std::uint32_t idle_ms, bool screen_on, bool playing, bool key_held);

}  // namespace music
