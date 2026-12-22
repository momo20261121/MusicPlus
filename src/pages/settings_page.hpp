#pragma once

#include "pages/app_context.hpp"
#include "pages/page.hpp"
#include "view_models/settings_view_model.hpp"
#include "views/settings_view.hpp"

#include <cstdint>
#include <functional>

namespace music {

class SettingsPage final : public Page {
public:
    explicit SettingsPage(AppContext& app);

    std::string helpTitle() const override { return "Settings"; }
    void keyMaps(std::vector<const KeyMap*>& maps) const override;
    void enter(lv_obj_t* screen) override;
    void leave() override;
    void update(float delta_seconds) override;

private:
    AppContext& _app;
    SettingsViewModel _view_model;
    bool _scanning_shown = false;
    std::uint32_t _rescan_requested_at = 0;  // 0 once the requested scan has been seen
    std::string _sleep_text_shown;
    std::size_t _loudness_pending_shown = 0;
    BatterySaverStatus _battery_saver_shown = BatterySaverStatus::Off;

    SettingsLive live();
    SettingsView _view;
    KeyMap _equalizer_keys{"Equalizer"};
    KeyMap _row_keys;

    // Wraps a view-model change so it is applied, saved, and redrawn.
    std::function<void()> change(std::function<void(SettingsViewModel&)> edit);
};

}  // namespace music
