#include "view_models/settings_view_model.hpp"

#include "audio/graphic_equalizer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <iterator>

namespace music {
namespace {

constexpr std::size_t kPlaybackRows = 5;
constexpr std::size_t kSleepChoices = 7;  // SleepTimer::kChoices
constexpr std::size_t kBrowseRows = 4;
constexpr std::size_t kAppRows = 4;
constexpr int kAlbumSortCount = 5;

int wrap(int value, int count) { return ((value % count) + count) % count; }

std::string signedDb(double value)
{
    char text[16];
    std::snprintf(text, sizeof(text), "%+.0f dB", std::round(value) == 0.0 ? 0.0 : value);
    return text;
}

}  // namespace

void SettingsViewModel::setSettings(const AppSettings& settings)
{
    _settings = settings;
    _changed = false;
}

bool SettingsViewModel::takeChanged() noexcept
{
    const bool changed = _changed;
    _changed = false;
    return changed;
}

void SettingsViewModel::nextTab()
{
    _tab = static_cast<SettingsTab>((static_cast<std::size_t>(_tab) + 1) % kSettingsTabCount);
    _equalizer_open = false;
}

void SettingsViewModel::openEqualizer()
{
    _tab = SettingsTab::Playback;
    _equalizer_open = true;
    if (_settings.eq_auto_preamp && _column == kEqPreampColumn) {
        _column = 1;
    }
}

void SettingsViewModel::activateRow()
{
    if (_tab == SettingsTab::Playback && _playback_row == 0) {
        openEqualizer();
    } else {
        changeRow(1);
    }
}

void SettingsViewModel::selectColumn(int direction)
{
    _column = static_cast<std::size_t>(wrap(static_cast<int>(_column) + direction, static_cast<int>(kEqColumnCount)));
    if (_settings.eq_auto_preamp && _column == kEqPreampColumn) {
        _column =
            static_cast<std::size_t>(wrap(static_cast<int>(_column) + direction, static_cast<int>(kEqColumnCount)));
    }
}

void SettingsViewModel::adjustColumn(int delta_db) { setColumnGain(_column, columnGain(_column) + delta_db); }

void SettingsViewModel::resetColumn() { setColumnGain(_column, 0); }

void SettingsViewModel::resetEqualizer()
{
    for (std::size_t column = 0; column < kEqColumnCount; ++column) {
        setColumnGain(column, 0);
    }
}

void SettingsViewModel::toggleEqualizer()
{
    _settings.eq_enabled = !_settings.eq_enabled;
    _changed = true;
}

int SettingsViewModel::columnGain(std::size_t column) const noexcept
{
    if (column == kEqPreampColumn) {
        return audio::effectivePreampDb(_settings);
    }
    return column < kEqColumnCount ? _settings.eq_gains_db[column - 1] : 0;
}

void SettingsViewModel::setColumnGain(std::size_t column, int gain)
{
    if (column >= kEqColumnCount || (column == kEqPreampColumn && _settings.eq_auto_preamp)) {
        return;
    }
    int& target = column == kEqPreampColumn ? _settings.eq_preamp_db : _settings.eq_gains_db[column - 1];
    gain = column == kEqPreampColumn ? std::clamp(gain, kEqMinPreampDb, kEqMaxPreampDb)
                                     : std::clamp(gain, kEqMinGainDb, kEqMaxGainDb);
    if (target == gain) {
        return;
    }
    target = gain;
    // Adjusting a band means the user wants to hear it.
    _settings.eq_enabled = true;
    _changed = true;
}

std::size_t SettingsViewModel::selectedRow() const noexcept
{
    switch (_tab) {
        case SettingsTab::Browse: return _browse_row;
        case SettingsTab::App: return _app_row;
        case SettingsTab::Playback: return _playback_row;
    }
    return 0;
}

std::size_t SettingsViewModel::rowCount() const noexcept
{
    switch (_tab) {
        case SettingsTab::Browse: return kBrowseRows;
        case SettingsTab::App: return kAppRows;
        case SettingsTab::Playback: return kPlaybackRows;
    }
    return 0;
}

std::size_t& SettingsViewModel::rowIndex() noexcept
{
    switch (_tab) {
        case SettingsTab::Browse: return _browse_row;
        case SettingsTab::App: return _app_row;
        case SettingsTab::Playback: break;
    }
    return _playback_row;
}

void SettingsViewModel::selectRow(int direction, bool wrap_around)
{
    const int count = static_cast<int>(rowCount());
    if (count != 0) {
        const int target = static_cast<int>(rowIndex()) + direction;
        rowIndex() = static_cast<std::size_t>(wrap_around ? wrap(target, count) : std::clamp(target, 0, count - 1));
    }
}

void SettingsViewModel::changeRow(int direction)
{
    const std::size_t row = selectedRow();
    if (_tab == SettingsTab::Playback) {
        if (row == 0) {
            _settings.eq_enabled = !_settings.eq_enabled;
        } else if (row == 1) {
            _settings.eq_auto_preamp = !_settings.eq_auto_preamp;
        } else if (row == 2) {
            _settings.eq_loudness_match = !_settings.eq_loudness_match;
        } else if (row == 4) {
            _settings.loudness_levelling = !_settings.loudness_levelling;
        } else {
            // Not a saved setting: the timer starts afresh with the new choice.
            _request.sleep_choice = static_cast<std::size_t>(
                wrap(static_cast<int>(_live.sleep_choice) + direction, static_cast<int>(kSleepChoices)));
            return;
        }
    } else if (_tab == SettingsTab::Browse) {
        if (row == 0) {
            _settings.browse_show = static_cast<BrowseShow>(wrap(static_cast<int>(_settings.browse_show) + direction, 3));
        } else if (row == 1) {
            const int next = wrap(static_cast<int>(_settings.album_sort) + direction, kAlbumSortCount);
            _settings.album_sort = static_cast<AlbumSort>(next);
            _settings.album_sort_descending = defaultDescendingFor(_settings.album_sort);
        } else if (row == 2) {
            _settings.album_sort_descending = !_settings.album_sort_descending;
        } else {
            _settings.tilt = static_cast<TiltMode>(wrap(static_cast<int>(_settings.tilt) + direction, 3));
        }
    } else if (_tab == SettingsTab::App) {
        if (row == 0) {
            const auto current =
                std::find(kScreenOffChoices.begin(), kScreenOffChoices.end(), _settings.screen_off_seconds);
            const int index = current == kScreenOffChoices.end()
                                  ? 0
                                  : static_cast<int>(std::distance(kScreenOffChoices.begin(), current));
            _settings.screen_off_seconds =
                kScreenOffChoices[static_cast<std::size_t>(wrap(index + direction, kScreenOffChoices.size()))];
        } else if (row == 1) {
            _settings.status_bar =
                static_cast<StatusBarMode>(wrap(static_cast<int>(_settings.status_bar) + direction, 3));
        } else if (row == 2) {
            _settings.battery_saver = !_settings.battery_saver;
        } else {
            _request.rescan = true;
            return;  // an action, not a setting
        }
    }
    _changed = true;
}

SettingsRequest SettingsViewModel::takeRequest() noexcept
{
    const SettingsRequest request = _request;
    _request = {};
    return request;
}

std::string SettingsViewModel::rowName(std::size_t row) const
{
    if (_tab == SettingsTab::Playback) {
        const char* names[] = {"Equalizer", "EQ auto preamp", "EQ loudness match", "Sleep timer",
                               "Loudness levelling"};
        return row < kPlaybackRows ? names[row] : "";
    }
    if (_tab == SettingsTab::Browse) {
        const char* names[] = {"Show", "Sort albums by", "Order", "Tilt and shake"};
        return row < kBrowseRows ? names[row] : "";
    }
    if (_tab == SettingsTab::App) {
        const char* names[] = {"Turn screen off after", "Status bar", "Battery saver", "Music library"};
        return row < kAppRows ? names[row] : "";
    }
    return {};
}

std::string SettingsViewModel::rowValue(std::size_t row) const
{
    if (_tab == SettingsTab::Playback) {
        if (row == 0) {
            return _settings.eq_enabled ? "On" : "Off";
        }
        if (row == 3) {
            return _live.sleep_text;
        }
        if (row == 4) {
            if (!_settings.loudness_levelling) {
                return "Off";
            }
            // While measuring, how many songs are left.
            return _live.loudness_pending == 0 ? "On" : "On (" + std::to_string(_live.loudness_pending) + " left)";
        }
        // With the equalizer on, show what the automatic settings chose.
        const bool on = row == 1 ? _settings.eq_auto_preamp : _settings.eq_loudness_match;
        if (!on) {
            return "Off";
        }
        if (!_settings.eq_enabled) {
            return "On";
        }
        const double db = row == 1 ? audio::autoPreampDb(_settings.eq_gains_db) : audio::loudnessMatchDb(_settings);
        return "On, " + signedDb(db);
    }
    if (_tab == SettingsTab::Browse) {
        switch (row) {
            case 0: return browseShowName(_settings.browse_show);
            case 1: return albumSortName(_settings.album_sort);
            case 2: return albumSortOrderName(_settings.album_sort, _settings.album_sort_descending);
            default: return tiltModeName(_settings.tilt);
        }
    }
    if (_tab == SettingsTab::App) {
        if (row == 0) {
            return screenOffName(_settings.screen_off_seconds);
        }
        if (row == 1) {
            return statusBarModeName(_settings.status_bar);
        }
        if (row == 3) {
            return _live.scanning ? "Scanning…" : "Rescan";
        }
        if (!_settings.battery_saver) {
            return "Off";
        }
        return _live.battery_saver == BatterySaverStatus::Waiting ? "Waiting for SSH" : "On";
    }
    return {};
}

std::string SettingsViewModel::note() const
{
    if (_tab == SettingsTab::Playback) {
        const char* notes[] = {
            "Enter opens the bands; ←→ turns it on or off.",
            "The preamp follows the bands so they can't clip.",
            "Match loudness from 500 Hz to 2 kHz.",
            "Fades out and pauses later, or after this song.",
            "Level 500 Hz to 2 kHz; keep album balance.",
        };
        return selectedRow() < kPlaybackRows ? notes[selectedRow()] : "";
    }
    if (_tab == SettingsTab::Browse) {
        // One line each, above the key hints.
        const char* notes[] = {"What Cover Flow shows after All Music.",
                               "Shuffle All, All Music, and playlists stay in front.",
                               "Shuffle All, All Music, and playlists stay in front.",
                               "Tilt to slide, shake for a random cover."};
        return selectedRow() < kBrowseRows ? notes[selectedRow()] : "";
    }
    if (_tab == SettingsTab::App) {
        if (selectedRow() == 1) {
            return "Del shows or hides it from any screen.";
        }
        if (selectedRow() == 2) {
            // Before it is turned on, what it does and what it buys.
            if (_settings.battery_saver && _live.battery_saver == BatterySaverStatus::Waiting) {
                return "Wi-Fi turns off once SSH and VNC disconnect.";
            }
            if (_settings.battery_saver && _live.battery_saver == BatterySaverStatus::Unavailable) {
                return "Wi-Fi can't be turned off here.";
            }
            return "Turns Wi-Fi off: about 10% longer playback.";
        }
        if (selectedRow() == 3) {
            return "Music+ also notices new or removed music.";
        }
        return "Any key wakes it; media keys work while off.";
    }
    return {};
}

const char* SettingsViewModel::tabName(SettingsTab tab) noexcept
{
    switch (tab) {
        case SettingsTab::Playback: return "Playback";
        case SettingsTab::Browse: return "Browse";
        case SettingsTab::App: return "App";
    }
    return "";
}

}  // namespace music
