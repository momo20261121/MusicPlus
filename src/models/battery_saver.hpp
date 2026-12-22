#pragma once

#include "hal/wifi_radio.hpp"
#include "models/battery_saver_status.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <future>

namespace music {

// How Battery saver reaches the radio; tests pass a pretend one.
struct BatterySaverRadio {
    std::function<WifiState()> read = readWifi;
    std::function<bool(bool on)> set = setWifi;
    std::function<bool()> remote_session = remoteSessionActive;
};

// Battery saver turns Wi-Fi off, the one thing it measurably saves (about 30 mA, about 10%
// longer playback). Turning it on switches Wi-Fi off once, after waiting for anyone connected
// over SSH or VNC, whom it would cut off. Turning it off, or quitting Music+, switches Wi-Fi back
// on; Wi-Fi the user had already turned off stays off. A marker file remembers that Music+
// turned Wi-Fi off, so a crash is undone at the next start.
class BatterySaver {
public:
    using Radio = BatterySaverRadio;
    // How long to wait before checking again for SSH or VNC, or retrying a failed switch.
    static constexpr std::uint32_t kRecheckMs = 5000;

    explicit BatterySaver(std::filesystem::path marker_path, Radio radio = {});
    ~BatterySaver();

    BatterySaver(const BatterySaver&) = delete;
    BatterySaver& operator=(const BatterySaver&) = delete;

    void setEnabled(bool enabled);
    // Starts radio work, or picks up its result; call on every pass.
    void update(std::uint32_t now_ms);
    // Quitting: switches Wi-Fi back on if Music+ switched it off.
    void shutdown();
    // Waits for radio work in progress and applies its result.
    void finishPending();
    BatterySaverStatus status() const noexcept { return _status; }

private:
    enum class Outcome : std::uint8_t { TurnedOff, AlreadyOff, CannotTurnOff, TurnedOn, CannotTurnOn };

    std::filesystem::path _marker;
    Radio _radio;
    bool _enabled = false;
    bool _turned_off = false;  // Music+ switched Wi-Fi off, and owes switching it back on
    bool _settled = false;     // nothing more to do until the setting changes
    bool _tried = false;
    std::uint32_t _tried_at = 0;
    BatterySaverStatus _status = BatterySaverStatus::Off;
    std::future<Outcome> _pending;

    void apply(Outcome outcome);
    void writeMarker(bool present);
};

}  // namespace music
