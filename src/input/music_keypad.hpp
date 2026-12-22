#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace music {

class MusicKeypad {
public:
    using KeyCallback = std::function<void(std::uint32_t key, bool pressed)>;

    ~MusicKeypad();

    bool openDefault();
    void close();
    void poll();
    // Waits up to `timeout_ms` for input, returning early when a key event arrives.
    void wait(std::uint32_t timeout_ms);
    void setKeyCallback(KeyCallback callback);

private:
    std::vector<int> _event_fds;
    KeyCallback _key_callback;
    std::array<char, 128> _pressed_text{};
    std::uint8_t _shift_keys = 0;

    bool openDevice(const std::string& path, bool require_music_keys);
    void pushLinuxKey(std::uint16_t code, std::int32_t value);
};

}  // namespace music
