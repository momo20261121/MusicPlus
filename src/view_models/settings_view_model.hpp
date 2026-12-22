#pragma once

#include "models/app_settings.hpp"
#include "models/battery_saver_status.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace music {

enum class SettingsTab : std::uint8_t {
    Playback = 0,
    Browse,
    App,
};

constexpr std::size_t kSettingsTabCount = 3;
// Equalizer columns: the preamp, then the 10 bands.
constexpr std::size_t kEqPreampColumn = 0;
constexpr std::size_t kEqColumnCount = kEqBandCount + 1;

// What Settings shows that isn't a saved setting, such as whether the library is scanning.
struct SettingsLive {
    bool scanning = false;
    std::size_t sleep_choice = 0;  // a SleepTimer::kChoices index
    std::string sleep_text = "Off";
    std::size_t loudness_pending = 0;  // tracks levelling still has to measure
    BatterySaverStatus battery_saver = BatterySaverStatus::Off;
};

// What a row asked the app to do, besides changing a setting.
struct SettingsRequest {
    bool rescan = false;
    std::optional<std::size_t> sleep_choice;
};

class SettingsViewModel {
public:
    void setLive(const SettingsLive& live) { _live = live; }
    SettingsRequest takeRequest() noexcept;
    void setSettings(const AppSettings& settings);
    const AppSettings& settings() const noexcept { return _settings; }
    // True once after each change so the app can save and apply it.
    bool takeChanged() noexcept;

    void nextTab();
    // The Playback tab lists Equalizer, EQ auto preamp, and EQ loudness match; Enter on Equalizer
    // opens its sliders, and Esc returns.
    void openEqualizer();
    void closeEqualizer() noexcept { _equalizer_open = false; }
    bool equalizerOpen() const noexcept { return _tab == SettingsTab::Playback && _equalizer_open; }
    // Enter on a row: opens the equalizer from its row, and changes the others.
    void activateRow();
    // Equalizer sliders: the preamp is column 0, then the 10 bands. With EQ auto preamp on, the
    // preamp follows the bands and can't be selected.
    void selectColumn(int direction);
    void adjustColumn(int delta_db);
    void resetColumn();
    void resetEqualizer();
    void toggleEqualizer();
    // Rows on every tab.
    // With `wrap_around`, past one end to the other; otherwise it stops at the ends.
    void selectRow(int direction, bool wrap_around = true);
    void changeRow(int direction);

    SettingsTab tab() const noexcept { return _tab; }
    std::size_t selectedColumn() const noexcept { return _column; }
    int columnGain(std::size_t column) const noexcept;
    std::size_t selectedRow() const noexcept;
    std::size_t rowCount() const noexcept;
    std::string rowName(std::size_t row) const;
    std::string rowValue(std::size_t row) const;
    // A line or two about the selected row, under the rows.
    std::string note() const;

    static const char* tabName(SettingsTab tab) noexcept;

private:
    AppSettings _settings;
    SettingsTab _tab = SettingsTab::Playback;
    std::size_t _column = 1;
    bool _equalizer_open = false;
    std::size_t _playback_row = 0;
    std::size_t _browse_row = 0;
    std::size_t _app_row = 0;
    bool _changed = false;
    SettingsLive _live;
    SettingsRequest _request;

    std::size_t& rowIndex() noexcept;
    void setColumnGain(std::size_t column, int gain);
};

}  // namespace music
