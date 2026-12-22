#include "hal/display_power.hpp"

#include <cstdlib>
#include <fstream>

#include <spdlog/spdlog.h>

namespace music {
namespace {

constexpr const char* kDefaultBrightnessPath = "/sys/class/backlight/backlight/brightness";
constexpr const char* kMaxBrightnessPath = "/sys/class/backlight/backlight/max_brightness";

int readInt(const std::filesystem::path& path, int fallback)
{
    std::ifstream stream(path);
    int value = fallback;
    return stream >> value ? value : fallback;
}

}  // namespace

DisplayPower::DisplayPower()
{
#if !MUSIC_USE_SDL
    const char* override_path = std::getenv("MUSIC_BACKLIGHT_PATH");
    _brightness_path = override_path && *override_path ? override_path : kDefaultBrightnessPath;
#endif
}

DisplayPower::~DisplayPower()
{
    // LVGL may already be gone here, so only restore the backlight.
    if (_backlight_off) {
        writeBrightness(_restore_brightness > 0 ? _restore_brightness : readInt(kMaxBrightnessPath, 100));
        _backlight_off = false;
    }
}

void DisplayPower::shutdown()
{
    setOn(true);
    if (_cover && lv_obj_is_valid(_cover)) {
        lv_obj_delete(_cover);
    }
    _cover = nullptr;
}

void DisplayPower::setOn(bool on)
{
    if (on == _on) {
        return;
    }
    _on = on;
    if (!on) {
        const int current = readBrightness();
        if (current > 0) {
            _restore_brightness = current;
        }
        _backlight_off = writeBrightness(0);
        // Without backlight control, black pixels are the best we can do.
        showCover(!_backlight_off);
        spdlog::info("DisplayPower: screen off ({})", _backlight_off ? "backlight" : "black layer");
        return;
    }

    showCover(false);
    if (_backlight_off) {
        int level = _restore_brightness;
        if (level <= 0) {
            level = readInt(kMaxBrightnessPath, 100);
        }
        if (!writeBrightness(level)) {
            spdlog::warn("DisplayPower: cannot restore backlight brightness {}", level);
        }
        _backlight_off = false;
    }
    lv_obj_invalidate(lv_screen_active());
    spdlog::info("DisplayPower: screen on");
}

bool DisplayPower::writeBrightness(int value)
{
    if (_brightness_path.empty()) {
        return false;
    }
    std::ofstream stream(_brightness_path);
    if (!stream || !(stream << value << '\n') || !stream.flush()) {
        spdlog::warn("DisplayPower: cannot write {}", _brightness_path.string());
        return false;
    }
    return true;
}

int DisplayPower::readBrightness() const
{
    return _brightness_path.empty() ? 0 : readInt(_brightness_path, 0);
}

void DisplayPower::showCover(bool visible)
{
    if (!visible) {
        if (_cover && lv_obj_is_valid(_cover)) {
            lv_obj_add_flag(_cover, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }
    if (!_cover || !lv_obj_is_valid(_cover)) {
        _cover = lv_obj_create(lv_layer_sys());
        lv_obj_remove_style_all(_cover);
        lv_obj_set_size(_cover, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_color(_cover, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(_cover, LV_OPA_COVER, 0);
        lv_obj_remove_flag(_cover, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(_cover, LV_OBJ_FLAG_SCROLLABLE);
    }
    lv_obj_remove_flag(_cover, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(_cover);
}

}  // namespace music
