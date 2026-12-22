#pragma once

#include "models/system_volume_model.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include <lvgl/lvgl_cpp/label.hpp>

namespace music {

class StatusBar final {
public:
    void start(lv_obj_t* parent, const SystemVolumeState& volume);
    void shutdown();
    void update(const SystemVolumeState& volume);
    void setVisible(bool visible);
    // A power icon first while the sleep timer runs; Settings shows the time left.
    void setSleeping(bool sleeping) { _sleeping = sleeping; }
    bool visible() const noexcept { return _visible; }

private:
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Label> _label;
    std::optional<int> _battery_percent;
    std::string _time;
    std::string _shown_text;
    std::uint32_t _battery_read_at = 0;
    std::uint32_t _clock_read_at = 0;
    bool _visible = true;

    void show(const SystemVolumeState& volume);
    bool _sleeping = false;
};

}  // namespace music
