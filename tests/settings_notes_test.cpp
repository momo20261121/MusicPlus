// Every Settings note fits on its one line: four rows and one note line fit above the key hints,
// so a note that wraps runs into them.
#include "view_models/settings_view_model.hpp"

#include <lvgl.h>

#include <cstdlib>
#include <iostream>
#include <string>

extern "C" {
extern const lv_font_t font_noto_sans_sc_semibold_12;
extern const lv_font_t font_noto_sans_jp_semibold_12;
}

namespace {

// SettingsView's note width: the screen less its margins (kScreenWidth - 2 * kMargin).
constexpr int kNoteWidth = 320 - 2 * 12;

lv_font_t g_font;
lv_font_t g_fallback;
int g_failures = 0;

void check(const music::SettingsViewModel& model, const char* where)
{
    const std::string note = model.note();
    lv_point_t size{};
    lv_text_get_size(&size, note.c_str(), &g_font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (size.x > kNoteWidth) {
        std::cerr << "FAIL: " << where << " note is " << size.x << " px, over " << kNoteWidth << ": " << note
                  << '\n';
        ++g_failures;
    }
}

void checkTab(music::SettingsViewModel& model, const char* tab)
{
    for (std::size_t row = 0; row < model.rowCount(); ++row) {
        check(model, (std::string(tab) + " row " + std::to_string(row)).c_str());
        model.selectRow(1);
    }
}

}  // namespace

int main()
{
    lv_init();
    g_font = font_noto_sans_sc_semibold_12;
    g_fallback = font_noto_sans_jp_semibold_12;
    g_font.fallback = &g_fallback;

    music::SettingsViewModel model;
    music::AppSettings settings;
    model.setSettings(settings);
    for (const char* tab : {"Playback", "Browse", "App"}) {
        checkTab(model, tab);
        model.nextTab();
    }

    // Battery saver's other notes, on the App tab's third row.
    model.nextTab();
    model.nextTab();
    model.selectRow(2);
    settings.battery_saver = true;
    model.setSettings(settings);
    music::SettingsLive live;
    for (const auto status : {music::BatterySaverStatus::Waiting, music::BatterySaverStatus::Unavailable,
                              music::BatterySaverStatus::WifiOff}) {
        live.battery_saver = status;
        model.setLive(live);
        check(model, "Battery saver");
    }

    if (g_failures != 0) {
        return 1;
    }
    std::cout << "settings notes fit\n";
    return 0;
}
