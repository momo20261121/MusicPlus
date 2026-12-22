#include "models/battery_saver.hpp"

#include <spdlog/spdlog.h>

#include <chrono>
#include <fstream>
#include <system_error>
#include <utility>

namespace music {

BatterySaver::BatterySaver(std::filesystem::path marker_path, Radio radio)
    : _marker(std::move(marker_path)), _radio(std::move(radio))
{
    std::error_code error;
    _turned_off = std::filesystem::exists(_marker, error);
}

BatterySaver::~BatterySaver() { finishPending(); }

void BatterySaver::setEnabled(bool enabled)
{
    if (enabled == _enabled) {
        return;
    }
    _enabled = enabled;
    _settled = false;
    _tried = false;  // act at once
    if (!enabled) {
        _status = BatterySaverStatus::Off;
    } else {
        _status = _turned_off ? BatterySaverStatus::WifiOff : BatterySaverStatus::Switching;
    }
}

void BatterySaver::update(std::uint32_t now_ms)
{
    if (_pending.valid()) {
        if (_pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            return;
        }
        apply(_pending.get());
    }
    const bool turn_off = _enabled && !_turned_off && !_settled;
    const bool turn_on = !_enabled && _turned_off;
    if ((!turn_off && !turn_on) || (_tried && now_ms - _tried_at < kRecheckMs)) {
        return;
    }
    _tried = true;
    _tried_at = now_ms;
    if (turn_on) {
        _pending = std::async(std::launch::async, [radio = _radio] {
            return radio.set(true) ? Outcome::TurnedOn : Outcome::CannotTurnOn;
        });
        return;
    }
    if (_radio.remote_session()) {
        _status = BatterySaverStatus::Waiting;
        return;
    }
    _status = BatterySaverStatus::Switching;
    _pending = std::async(std::launch::async, [radio = _radio] {
        switch (radio.read()) {
            case WifiState::Off:
                return Outcome::AlreadyOff;
            case WifiState::On:
                return radio.set(false) ? Outcome::TurnedOff : Outcome::CannotTurnOff;
            case WifiState::Unknown:
                break;
        }
        return Outcome::CannotTurnOff;
    });
}

void BatterySaver::apply(Outcome outcome)
{
    switch (outcome) {
        case Outcome::TurnedOff:
            spdlog::info("BatterySaver: turned Wi-Fi off");
            _turned_off = true;
            writeMarker(true);
            break;
        case Outcome::AlreadyOff:
            _settled = true;
            break;
        case Outcome::CannotTurnOff:
            spdlog::warn("BatterySaver: cannot turn Wi-Fi off");
            _settled = true;  // a one-time switch: no retrying until the setting changes
            if (_enabled) {
                _status = BatterySaverStatus::Unavailable;
            }
            return;
        case Outcome::TurnedOn:
            spdlog::info("BatterySaver: turned Wi-Fi back on");
            _turned_off = false;
            writeMarker(false);
            break;
        case Outcome::CannotTurnOn:
            spdlog::warn("BatterySaver: cannot turn Wi-Fi back on; trying again shortly");
            break;
    }
    if (_enabled) {
        _status = BatterySaverStatus::WifiOff;
    }
}

void BatterySaver::finishPending()
{
    if (_pending.valid()) {
        apply(_pending.get());
    }
}

void BatterySaver::shutdown()
{
    finishPending();
    if (_turned_off && _radio.set(true)) {
        spdlog::info("BatterySaver: turned Wi-Fi back on for quitting");
        _turned_off = false;
        writeMarker(false);
    }
    _enabled = false;
    _status = BatterySaverStatus::Off;
}

void BatterySaver::writeMarker(bool present)
{
    std::error_code error;
    if (present) {
        std::filesystem::create_directories(_marker.parent_path(), error);
        std::ofstream(_marker) << "Music+ Battery saver turned Wi-Fi off\n";
    } else {
        std::filesystem::remove(_marker, error);
    }
}

}  // namespace music
