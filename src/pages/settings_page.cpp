#include "pages/settings_page.hpp"

#include "input/music_keys.hpp"

#include <utility>

namespace music {

SettingsPage::SettingsPage(AppContext& app) : _app(app), _view(_view_model)
{
    _keys.bind(music_key::Tab, Trigger::Press, "Next tab", change([](auto& model) { model.nextTab(); }));

    _equalizer_keys.setEnabled([this] { return _view_model.equalizerOpen(); });
    _equalizer_keys.bind(music_key::Left, Trigger::Press, "Select a band or the preamp",
                         change([](auto& model) { model.selectColumn(-1); }));
    _equalizer_keys.bind(music_key::Right, Trigger::Press, "Select a band or the preamp",
                         change([](auto& model) { model.selectColumn(1); }));
    _equalizer_keys.bind(music_key::Up, Trigger::Repeat, "Change it by 1 dB",
                         change([](auto& model) { model.adjustColumn(1); }));
    _equalizer_keys.bind(music_key::Down, Trigger::Repeat, "Change it by 1 dB",
                         change([](auto& model) { model.adjustColumn(-1); }));
    _equalizer_keys.bind(music_key::Enter, Trigger::Press, "Turn the equalizer on or off",
                         change([](auto& model) { model.toggleEqualizer(); }));
    _equalizer_keys.bind(music_key::Backspace, Trigger::Press, "Reset the slider, or everything",
                         change([](auto& model) { model.resetColumn(); }));
    _equalizer_keys.bind('r', Trigger::Press, "Reset the slider, or everything",
                         change([](auto& model) { model.resetEqualizer(); }));
    _equalizer_keys.bind(music_key::Escape, Trigger::Tap, "Back to Playback settings",
                         change([](auto& model) { model.closeEqualizer(); }));

    _row_keys.setEnabled([this] { return !_view_model.equalizerOpen(); });
    // Like every list: a fresh press wraps around, and a held key stops at the ends. Left and
    // Right don't repeat: most settings are switches, which would flicker on and off.
    for (const auto& [key, direction] : {std::pair{music_key::Up, -1}, std::pair{music_key::Down, 1}}) {
        _row_keys.bind(key, Trigger::Press, "Select a setting",
                       change([d = direction](auto& model) { model.selectRow(d, true); }));
        _row_keys.bind(key, Trigger::Repeat, "Select a setting",
                       change([d = direction](auto& model) { model.selectRow(d, false); }));
    }
    _row_keys.bind(music_key::Left, Trigger::Press, "Change it", change([](auto& model) { model.changeRow(-1); }));
    _row_keys.bind(music_key::Right, Trigger::Press, "Change it", change([](auto& model) { model.changeRow(1); }));
    _row_keys.bind(music_key::Enter, Trigger::Press, "Change it, or open the equalizer",
                   change([](auto& model) { model.activateRow(); }));
}

std::function<void()> SettingsPage::change(std::function<void(SettingsViewModel&)> edit)
{
    return [this, edit = std::move(edit)] {
        edit(_view_model);
        if (_view_model.takeChanged()) {
            _app.changeSettings(_view_model.settings());
        }
        const SettingsRequest request = _view_model.takeRequest();
        if (request.rescan) {
            _app.library().requestRescan();
            // The scan starts on the library's thread; show Scanning until update() sees it run.
            _scanning_shown = true;
            _rescan_requested_at = lv_tick_get();
        }
        if (request.sleep_choice) {
            _app.setSleepTimer(*request.sleep_choice);
        }
        _view_model.setLive(live());
        _view.refresh();
    };
}

void SettingsPage::keyMaps(std::vector<const KeyMap*>& maps) const
{
    maps.push_back(&_keys);
    maps.push_back(&_equalizer_keys);
    maps.push_back(&_row_keys);
}

void SettingsPage::enter(lv_obj_t* screen)
{
    _view_model.setSettings(_app.settings());
    _view_model.setLive(live());
    _view.onEnter(screen);
}

void SettingsPage::leave() { _view.onExit(); }

void SettingsPage::update(float)
{
    // Settings can change from elsewhere, such as Del for the status bar.
    if (_view_model.settings() != _app.settings()) {
        _view_model.setSettings(_app.settings());
        _view.refresh();
    }
    const ScanPhase phase = _app.library().scanState().phase;
    bool scanning = phase == ScanPhase::OpeningDatabase || phase == ScanPhase::Discovering ||
                    phase == ScanPhase::ReadingMetadata || phase == ScanPhase::Committing;
    // Until then, keep Scanning up, for a moment at most in case the scan finished unseen.
    constexpr std::uint32_t kRescanStartMs = 1500;
    if (scanning || lv_tick_elaps(_rescan_requested_at) >= kRescanStartMs) {
        _rescan_requested_at = 0;
    }
    scanning = scanning || _rescan_requested_at != 0;
    const std::string sleep_text = _app.sleepTimer().describe(lv_tick_get());
    const std::size_t pending = _app.library().loudnessPending();
    if (scanning != _scanning_shown || sleep_text != _sleep_text_shown || pending != _loudness_pending_shown ||
        _app.batterySaverStatus() != _battery_saver_shown) {
        _scanning_shown = scanning;
        _view_model.setLive(live());
        _view.refresh();
    }
}

SettingsLive SettingsPage::live()
{
    SettingsLive live;
    live.scanning = _scanning_shown;
    live.sleep_choice = _app.sleepTimer().choice();
    live.sleep_text = _app.sleepTimer().describe(lv_tick_get());
    _sleep_text_shown = live.sleep_text;
    live.loudness_pending = _app.library().loudnessPending();
    _loudness_pending_shown = live.loudness_pending;
    live.battery_saver = _app.batterySaverStatus();
    _battery_saver_shown = live.battery_saver;
    return live;
}

}  // namespace music
