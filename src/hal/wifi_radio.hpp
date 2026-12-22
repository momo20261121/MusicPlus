#pragma once

#include <cstdint>
#include <string_view>

namespace music {

enum class WifiState : std::uint8_t { Unknown, On, Off };

// The device's Wi-Fi radio, through NetworkManager. These run nmcli and take a moment, so call
// them off the main thread. The desktop build never touches the computer's Wi-Fi: it reads
// Unknown and refuses to switch.
WifiState readWifi();
bool setWifi(bool on);

// True while someone is connected over SSH (port 22) or VNC (5900 or 5901), whom turning Wi-Fi
// off would cut off. Reads /proc/net/tcp and /proc/net/tcp6.
bool remoteSessionActive();
// The check behind it, for one table in the /proc/net/tcp format.
bool hasRemoteSession(std::string_view table);

}  // namespace music
