#include "hal/wifi_radio.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

namespace music {

#if MUSIC_USE_SDL

WifiState readWifi() { return WifiState::Unknown; }

bool setWifi(bool on)
{
    (void)on;
    return false;
}

#else

WifiState readWifi()
{
    FILE* pipe = ::popen("nmcli -t radio wifi 2>/dev/null", "r");
    if (!pipe) {
        return WifiState::Unknown;
    }
    char buffer[64] = {};
    const bool read = std::fgets(buffer, sizeof(buffer), pipe) != nullptr;
    ::pclose(pipe);
    const std::string answer = read ? buffer : "";
    if (answer.rfind("enabled", 0) == 0) {
        return WifiState::On;
    }
    if (answer.rfind("disabled", 0) == 0) {
        return WifiState::Off;
    }
    return WifiState::Unknown;
}

bool setWifi(bool on)
{
    return std::system(on ? "nmcli radio wifi on >/dev/null 2>&1" : "nmcli radio wifi off >/dev/null 2>&1") == 0;
}

#endif

bool hasRemoteSession(std::string_view table)
{
    std::istringstream lines{std::string(table)};
    std::string line;
    std::getline(lines, line);  // the header
    while (std::getline(lines, line)) {
        std::istringstream fields(line);
        std::string slot, local, remote, state;
        if (!(fields >> slot >> local >> remote >> state) || state != "01") {  // 01: established
            continue;
        }
        const std::size_t colon = local.rfind(':');
        if (colon == std::string::npos) {
            continue;
        }
        const unsigned long port = std::strtoul(local.c_str() + colon + 1, nullptr, 16);
        if (port == 22 || port == 5900 || port == 5901) {
            return true;
        }
    }
    return false;
}

bool remoteSessionActive()
{
    for (const char* path : {"/proc/net/tcp", "/proc/net/tcp6"}) {
        std::ifstream file(path);
        std::stringstream table;
        table << file.rdbuf();
        if (hasRemoteSession(table.str())) {
            return true;
        }
    }
    return false;
}

}  // namespace music
