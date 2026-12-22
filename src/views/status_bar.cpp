#include "views/status_bar.hpp"

#include <ctime>
#include <filesystem>
#include <fstream>

namespace music {
namespace {

constexpr std::uint32_t kBatteryIntervalMs = 5000;
constexpr std::uint32_t kClockIntervalMs = 1000;

std::optional<int> readBatteryPercent()
{
    namespace fs = std::filesystem;
    std::optional<int> fallback;
    std::error_code error;
    for (fs::directory_iterator supply("/sys/class/power_supply", error), end;
         !error && supply != end; supply.increment(error)) {
        const auto& path = supply->path();
        std::string type;
        if (!(std::ifstream(path / "type") >> type) || type != "Battery") {
            continue;
        }
        int present = 0;
        if ((std::ifstream(path / "present") >> present) && present == 0) {
            continue;
        }
        int capacity = 0;
        if (!(std::ifstream(path / "capacity") >> capacity) || capacity < 0 || capacity > 100) {
            continue;
        }
        if (path.filename().string().find("bq27") != std::string::npos) {
            return capacity;
        }
        if (!fallback) {
            fallback = capacity;
        }
    }
    return fallback;
}

std::string localTime()
{
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    char formatted[6];
    return localtime_r(&now, &local) && std::strftime(formatted, sizeof(formatted), "%H:%M", &local)
               ? formatted
               : "--:--";
}

const char* batteryIcon(std::optional<int> percent)
{
    constexpr const char* levels[] = {LV_SYMBOL_BATTERY_EMPTY, LV_SYMBOL_BATTERY_1, LV_SYMBOL_BATTERY_2,
                                      LV_SYMBOL_BATTERY_3, LV_SYMBOL_BATTERY_FULL};
    return percent ? levels[(*percent + 12) / 25] : LV_SYMBOL_BATTERY_EMPTY;
}

std::string formatPercent(std::optional<int> percent)
{
    return percent ? std::to_string(*percent) + "%" : "--";
}

}  // namespace

void StatusBar::start(lv_obj_t* parent, const SystemVolumeState& volume)
{
    _label = std::make_unique<smooth_ui_toolkit::lvgl_cpp::Label>(parent);
    _label->setTextFont(&lv_font_montserrat_12);
    _label->setTextColor(lv_color_hex(0xf1f2f3));
    _label->setBgOpa(LV_OPA_TRANSP);
    _label->setPaddingAll(2);
    _label->removeFlag(LV_OBJ_FLAG_CLICKABLE);
    _label->removeFlag(LV_OBJ_FLAG_SCROLLABLE);
    _battery_percent = readBatteryPercent();
    _time = localTime();
    _battery_read_at = _clock_read_at = lv_tick_get();
    show(volume);
    setVisible(_visible);
}

void StatusBar::setVisible(bool visible)
{
    _visible = visible;
    if (!_label) {
        return;
    }
    if (visible) {
        _label->removeFlag(LV_OBJ_FLAG_HIDDEN);
    } else {
        _label->addFlag(LV_OBJ_FLAG_HIDDEN);
    }
}

void StatusBar::shutdown()
{
    _label.reset();
    _shown_text.clear();
}

void StatusBar::update(const SystemVolumeState& volume)
{
    if (!_label || !_visible) {
        return;
    }
    const auto now = lv_tick_get();
    if (now - _clock_read_at >= kClockIntervalMs) {
        _time = localTime();
        _clock_read_at = now;
    }
    if (now - _battery_read_at >= kBatteryIntervalMs) {
        _battery_percent = readBatteryPercent();
        _battery_read_at = now;
    }
    show(volume);
}

void StatusBar::show(const SystemVolumeState& volume)
{
    const std::optional<int> percent = volume.volume_known ? std::optional{volume.percent} : std::nullopt;
    const bool muted = (volume.mute_known && volume.muted) || percent == 0;
    const std::string sleep = _sleeping ? LV_SYMBOL_POWER " " : "";
    const std::string text = sleep + std::string(muted ? LV_SYMBOL_MUTE : LV_SYMBOL_VOLUME_MAX) + " " +
                             formatPercent(percent) + "  " + batteryIcon(_battery_percent) + " " +
                             formatPercent(_battery_percent) + "  " + _time;
    if (text != _shown_text) {
        _shown_text = text;
        _label->setText(_shown_text);
        _label->align(LV_ALIGN_TOP_RIGHT, -4, 2);
    }
}

}  // namespace music
