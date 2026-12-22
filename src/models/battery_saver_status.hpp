#pragma once

#include <cstdint>

namespace music {

// What Battery saver is doing, for Settings.
enum class BatterySaverStatus : std::uint8_t {
    Off,          // Battery saver is off
    Switching,    // on, and turning Wi-Fi off
    Waiting,      // on, waiting for SSH or VNC to disconnect before turning Wi-Fi off
    WifiOff,      // on, and Wi-Fi is off
    Unavailable,  // on, but Wi-Fi can't be switched here, such as on the desktop
};

}  // namespace music
