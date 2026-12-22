#include "core/music_router.hpp"
#include "models/app_settings.hpp"
#include "view_models/settings_view_model.hpp"

#include <cstdlib>
#include <optional>
#include <filesystem>
#include <iostream>
#include <unistd.h>

namespace {

void require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

void testDefaultsAndRoundTrip()
{
    const music::AppSettings defaults = music::parseAppSettings("");
    require(defaults == music::AppSettings{}, "empty text did not give defaults");
    require(defaults.eq_enabled && defaults.album_sort == music::AlbumSort::Title && !defaults.album_sort_descending,
            "unexpected default settings");
    require(defaults.screen_off_seconds == 60 && defaults.status_bar == music::StatusBarMode::Show &&
                defaults.tilt == music::TiltMode::On && !defaults.battery_saver,
            "unexpected default app settings");

    music::AppSettings settings;
    settings.eq_enabled = false;
    settings.eq_preamp_db = -7;
    settings.eq_gains_db = {-12, -3, 0, 1, 2, 3, 4, 5, 6, 12};
    settings.album_sort = music::AlbumSort::RecentlyPlayed;
    settings.album_sort_descending = true;
    settings.screen_off_seconds = 60;
    settings.status_bar = music::StatusBarMode::NowPlaying;
    settings.tilt = music::TiltMode::Reversed;
    settings.battery_saver = true;
    settings.eq_auto_preamp = false;
    settings.eq_loudness_match = false;
    settings.track_sort = music::TrackSort::DateAdded;
    settings.browse_show = music::BrowseShow::Playlists;
    settings.loudness_levelling = true;
    settings.track_sort_descending = true;
    require(music::parseAppSettings(music::serializeAppSettings(settings)) == settings, "settings did not round-trip");
    const auto empty = music::parseAppSettings("");
    require(empty.track_sort == music::TrackSort::Title && !empty.track_sort_descending,
            "All Music should start sorted by title, A to Z");
}

void testTiltFromEarlierVersions()
{
    require(music::parseAppSettings("tilt_and_shake=1\n").tilt == music::TiltMode::On, "an earlier 1 did not read as On");
    require(music::parseAppSettings("tilt_and_shake=0\n").tilt == music::TiltMode::Off, "an earlier 0 did not read as Off");
    require(music::parseAppSettings("tilt_and_shake=reversed\n").tilt == music::TiltMode::Reversed,
            "Reversed was not read");
    require(music::parseAppSettings("tilt_and_shake=sideways\n").tilt == music::TiltMode::On,
            "an unknown tilt choice was accepted");
}

void testStatusBarFromEarlierVersions()
{
    require(music::parseAppSettings("status_bar=0\n").status_bar == music::StatusBarMode::Hide,
            "an earlier hidden status bar did not stay hidden");
    require(music::parseAppSettings("status_bar=1\n").status_bar == music::StatusBarMode::Show,
            "an earlier shown status bar did not stay shown");
    require(music::parseAppSettings("status_bar=now_playing\n").status_bar == music::StatusBarMode::NowPlaying,
            "Now Playing only was not read");
}

void testInvalidValuesKeepDefaults()
{
    const auto settings = music::parseAppSettings(
        "# comment\n"
        "eq_gains=1,2,3\n"            // too few bands
        "album_sort=shuffle\n"        // unknown sort
        "screen_off_seconds=42\n"     // not a menu choice
        "status_bar=maybe\n"
        "replace_queue=sometimes\n"
        "garbage line\n"
        "eq_enabled = 0 \r\n");
    require(settings.eq_gains_db == music::AppSettings{}.eq_gains_db, "partial gains were accepted");
    require(settings.album_sort == music::AlbumSort::Title, "unknown sort was accepted");
    require(settings.screen_off_seconds == 60, "unknown screen timeout was accepted");
    require(settings.status_bar == music::StatusBarMode::Show, "an unknown status bar choice was accepted");
    require(!settings.eq_enabled, "valid line after invalid ones was ignored");

    const auto clamped = music::parseAppSettings("eq_gains=-40,0,0,0,0,0,0,0,0,40\neq_preamp=-30\n");
    require(clamped.eq_gains_db.front() == music::kEqMinGainDb && clamped.eq_gains_db.back() == music::kEqMaxGainDb,
            "gains were not clamped to the slider range");
    require(clamped.eq_preamp_db == music::kEqMinPreampDb, "preamp was not clamped to the slider range");
}

void testSaveAndLoad()
{
    const auto directory = std::filesystem::temp_directory_path() /
                           ("music-settings-test-" + std::to_string(static_cast<long>(::getpid())));
    const auto path = directory / "nested" / "settings.conf";
    music::AppSettings settings;
    settings.eq_gains_db[4] = 7;
    settings.album_sort = music::AlbumSort::Year;
    require(music::saveAppSettings(path, settings), "settings could not be saved");
    require(music::loadAppSettings(path) == settings, "saved settings did not load back");
    require(!std::filesystem::exists(path.string() + ".tmp"), "temporary settings file was left behind");
    require(music::loadAppSettings(directory / "missing.conf") == music::AppSettings{}, "missing file not default");
    std::filesystem::remove_all(directory);
}

void testSettingsViewModel()
{
    music::SettingsViewModel model;
    model.setSettings({});
    require(model.tab() == music::SettingsTab::Playback, "settings did not open on Playback");

    // Playback lists Equalizer, EQ auto preamp, EQ loudness match, and Sleep timer.
    require(model.rowCount() == 5 && model.rowName(0) == "Equalizer" && model.rowName(1) == "EQ auto preamp" &&
                model.rowName(2) == "EQ loudness match" && model.rowName(3) == "Sleep timer" &&
                model.rowName(4) == "Loudness levelling" && !model.equalizerOpen(),
            "Playback did not list its rows");
    // The sleep timer isn't a setting: changing it asks the app to start it.
    model.selectRow(3);
    require(model.rowValue(3) == "Off", "the sleep timer did not start off");
    model.changeRow(-1);
    const auto sleep_request = model.takeRequest();
    require(sleep_request.sleep_choice == std::optional<std::size_t>{6} && !model.takeChanged(),
            "Left from Off did not ask for the longest sleep timer without changing settings");
    model.selectRow(1);
    require(model.rowValue(4) == "Off", "loudness levelling should start off");
    model.changeRow(1);
    require(model.settings().loudness_levelling && model.rowValue(4) == "On" && model.takeChanged(),
            "loudness levelling did not turn on");
    model.setLive({false, 0, "Off", 12});
    require(model.rowValue(4) == "On (12 left)", "levelling did not say it is measuring");
    model.changeRow(1);
    model.selectRow(1);
    require(model.rowValue(1) == "On, +0 dB" && model.rowValue(2) == "On, +0 dB",
            "EQ auto preamp and EQ loudness match should start on, with nothing to do for a flat equalizer");
    model.activateRow();
    require(model.equalizerOpen() && model.selectedColumn() == 1, "Enter on Equalizer did not open the bands");

    // With EQ auto preamp on, the preamp follows the bands and can't be selected or changed.
    model.selectColumn(-1);
    require(model.selectedColumn() == music::kEqColumnCount - 1, "Left from 31 Hz did not skip the auto preamp");
    for (int i = 0; i < 20; ++i) {
        model.adjustColumn(1);
    }
    require(model.settings().eq_gains_db.back() == music::kEqMaxGainDb, "band gain was not clamped at +12 dB");
    require(model.takeChanged() && !model.takeChanged(), "changes were not reported exactly once");
    model.selectColumn(1);
    require(model.selectedColumn() == 1, "Right from 16 kHz did not skip the auto preamp");
    require(model.columnGain(music::kEqPreampColumn) == -music::kEqMaxGainDb,
            "a lone +12 dB band did not set the auto preamp to -12 dB");
    model.adjustColumn(1);
    require(model.settings().eq_gains_db.front() == 1, "Up did not raise the 31 Hz band");
    model.resetColumn();
    require(model.settings().eq_gains_db.front() == 0 && model.settings().eq_gains_db.back() == music::kEqMaxGainDb,
            "Del did not reset only the selected slider");

    // Esc returns to the rows, which show what the automatic settings chose.
    model.closeEqualizer();
    require(!model.equalizerOpen() && model.rowValue(1) == "On, -12 dB", "the auto preamp row did not show -12 dB");
    require(model.rowValue(2).rfind("On, +", 0) == 0, "EQ loudness match did not raise the volume for a cut preamp");

    // With EQ auto preamp off, the preamp is a slider again.
    model.selectRow(1);
    model.changeRow(1);
    require(!model.settings().eq_auto_preamp && model.rowValue(1) == "Off", "EQ auto preamp did not turn off");
    model.selectRow(-1);
    model.activateRow();
    model.selectColumn(-1);
    require(model.selectedColumn() == music::kEqPreampColumn, "the preamp was not selectable with EQ auto preamp off");
    for (int i = 0; i < 20; ++i) {
        model.adjustColumn(-1);
    }
    require(model.settings().eq_preamp_db == music::kEqMinPreampDb, "preamp was not clamped at -12 dB");

    model.closeEqualizer();
    model.changeRow(1);
    require(!model.settings().eq_enabled && model.rowValue(0) == "Off", "Right did not turn the equalizer off");
    model.activateRow();
    model.selectColumn(1);
    model.adjustColumn(-1);
    require(model.settings().eq_enabled && model.settings().eq_gains_db.front() == -1,
            "adjusting a band did not turn the equalizer back on");
    model.resetEqualizer();
    require(model.settings().eq_gains_db == music::AppSettings{}.eq_gains_db && model.settings().eq_preamp_db == 0,
            "R did not reset the preamp and every band");

    model.nextTab();
    require(model.tab() == music::SettingsTab::Browse && model.rowCount() == 4, "Tab did not open Browse");
    require(model.rowName(0) == "Show" && model.rowValue(0) == "Albums and playlists",
            "Cover Flow should show albums and playlists by default");
    model.changeRow(1);
    require(model.settings().browse_show == music::BrowseShow::Albums, "Show did not step to albums only");
    model.changeRow(-1);
    model.selectRow(1);
    model.changeRow(1);
    require(model.settings().album_sort == music::AlbumSort::Artist, "Right did not change the sort");
    model.changeRow(1);
    model.changeRow(1);
    require(model.settings().album_sort == music::AlbumSort::RecentlyPlayed && model.settings().album_sort_descending,
            "recency sort did not default to newest first");
    require(model.rowValue(2) == "Newest first", "order label does not match the sort");
    model.selectRow(1);
    model.changeRow(1);
    require(!model.settings().album_sort_descending && model.rowValue(2) == "Oldest first", "order did not flip");
    model.selectRow(-1);
    model.changeRow(-1);
    require(model.settings().album_sort == music::AlbumSort::Year && !model.settings().album_sort_descending,
            "Left did not step back to Release Date");
    model.selectRow(2);
    require(model.rowName(3) == "Tilt and shake" && model.rowValue(3) == "On", "tilt and shake should start on");
    model.changeRow(1);
    require(model.settings().tilt == music::TiltMode::Reversed && model.rowValue(3) == "Reversed",
            "tilt and shake did not step to Reversed");
    model.changeRow(1);
    require(model.settings().tilt == music::TiltMode::Off && model.rowValue(3) == "Off",
            "tilt and shake did not step to Off");
    require(model.note().find("shake") != std::string::npos, "the note does not explain tilt and shake");

    model.nextTab();
    require(model.tab() == music::SettingsTab::App, "Tab did not open App");
    model.changeRow(-1);
    require(model.settings().screen_off_seconds == 30, "the screen should turn off after 1 min by default");
    model.changeRow(-1);
    model.changeRow(-1);
    model.changeRow(-1);
    require(model.settings().screen_off_seconds == music::kScreenOffChoices.back(), "timeout did not wrap left");
    require(model.rowValue(0) == "10 min", "timeout label is wrong");
    model.changeRow(1);
    model.changeRow(1);
    require(model.settings().screen_off_seconds == 15 && model.rowValue(0) == "15 s", "timeout did not step right");
    model.selectRow(1);
    model.changeRow(1);
    require(model.settings().status_bar == music::StatusBarMode::NowPlaying && model.rowValue(1) == "Now Playing",
            "status bar did not step to Now Playing");
    model.changeRow(1);
    require(model.settings().status_bar == music::StatusBarMode::Hide && model.rowValue(1) == "Hide",
            "status bar did not step to Hide");
    require(model.note().find("Del") != std::string::npos, "the note does not mention Del");
    model.changeRow(1);
    model.changeRow(-1);
    model.selectRow(1);
    require(model.rowName(2) == "Battery saver" && model.rowValue(2) == "Off", "battery saver should start off");
    require(model.note().find("Wi-Fi off") != std::string::npos, "the note does not say what battery saver does");
    model.changeRow(1);
    require(model.settings().battery_saver && model.rowValue(2) == "On", "battery saver did not toggle");
    music::SettingsLive live;
    live.battery_saver = music::BatterySaverStatus::Waiting;
    model.setLive(live);
    require(model.rowValue(2) == "Waiting for SSH" && model.note().find("SSH") != std::string::npos,
            "waiting for SSH was not shown");

    model.nextTab();
    require(model.tab() == music::SettingsTab::Playback, "Tab did not wrap to Playback");
}

void testRouterReturnsToOpenPage()
{
    music::MusicRouter router;
    router.open(music::PageId::Playback);
    router.open(music::PageId::Settings);
    require(router.closeTo(music::PageId::Playback), "closeTo missed an open page");
    require(router.page() == music::PageId::Playback, "closeTo did not reveal Now Playing");
    router.close();
    require(router.page() == music::PageId::CoverFlow, "Esc after returning did not reach Cover Flow");
    require(!router.closeTo(music::PageId::Settings), "closeTo claimed a closed page");
}

}  // namespace

int main()
{
    testDefaultsAndRoundTrip();
    testTiltFromEarlierVersions();
    testStatusBarFromEarlierVersions();
    testInvalidValuesKeepDefaults();
    testSaveAndLoad();
    testSettingsViewModel();
    testRouterReturnsToOpenPage();
    std::cout << "app settings tests passed\n";
    return 0;
}
