#pragma once

#include <filesystem>

#include <lvgl.h>

namespace music {

// Turns the screen off and on for the screen timeout.
//
// On CardputerZero it writes the backlight brightness and restores the previous
// level on wake. The launcher and Battery Saver use the same file, so brightness
// 0 is the shared "screen off" signal. Battery Saver only parks the launcher's
// own audio, so playback continues. The SDL build shows a black layer instead.
class DisplayPower {
public:
    DisplayPower();
    ~DisplayPower();

    DisplayPower(const DisplayPower&) = delete;
    DisplayPower& operator=(const DisplayPower&) = delete;

    void setOn(bool on);
    // Turns the screen back on and frees the LVGL layer. Call before lv_deinit().
    void shutdown();
    bool on() const noexcept { return _on; }
    // True while the panel is dark and the app can skip drawing.
    bool skipDrawing() const noexcept { return !_on && _backlight_off; }

private:
    std::filesystem::path _brightness_path;
    int _restore_brightness = 0;
    bool _on = true;
    bool _backlight_off = false;
    lv_obj_t* _cover = nullptr;

    bool writeBrightness(int value);
    int readBrightness() const;
    void showCover(bool visible);
};

}  // namespace music
