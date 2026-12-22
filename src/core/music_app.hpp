#pragma once

#include "core/help_overlay.hpp"
#include "core/menu_overlay.hpp"
#include "core/music_config.hpp"
#include "core/music_router.hpp"
#include "hal/display_power.hpp"
#include "input/key_dispatcher.hpp"
#include "models/app_settings.hpp"
#include "models/battery_saver.hpp"
#include "models/music_library_model.hpp"
#include "models/play_history.hpp"
#include "models/playback_model.hpp"
#include "models/system_volume_model.hpp"
#include "pages/app_context.hpp"
#include "pages/cover_flow_page.hpp"
#include "pages/info_page.hpp"
#include "pages/playback_page.hpp"
#include "pages/queue_page.hpp"
#include "pages/search_page.hpp"
#include "pages/settings_page.hpp"
#include "pages/track_list_page.hpp"
#include "rendering/artwork_palette.hpp"
#include "views/music_volume_hud.hpp"
#include "views/status_bar.hpp"

#include <cstdint>
#include <string_view>
#include <vector>

#include <lvgl.h>

namespace music {

// Owns the models and pages, routes keys through overlay → page → app, and holds the
// shortcuts that work on every screen.
class MusicApp final : public AppContext, public Responder {
public:
    explicit MusicApp(MusicConfig config);
    ~MusicApp() override;

    MusicApp(const MusicApp&) = delete;
    MusicApp& operator=(const MusicApp&) = delete;

    void start();
    void stop();
    void onKey(std::uint32_t key, bool pressed);
    void onText(std::string_view text);
    void update(float delta_seconds);
    void draw();
    bool quitRequested() const noexcept;
    // True while the screen timeout has turned the backlight off.
    bool displaySleeping() const noexcept;
    // How long the main loop may rest before calling update() again: longer with Battery
    // saver, and longest with the screen off and nothing playing.
    std::uint32_t restMs() const noexcept { return _rest_ms; }

    // AppContext
    MusicLibraryModel& library() override { return _library; }
    PlaybackModel& playback() override { return _playback; }
    rendering::ArtworkPaletteCache& palettes() override { return _palettes; }
    const AppSettings& settings() const override { return _settings; }
    void changeSettings(const AppSettings& settings) override;
    void openPage(PageId page) override;
    void openOrReturnTo(PageId page) override;
    void closePage() override;
    void openNowPlaying() override;
    void openAlbum(const Album& album) override;
    void goToSong(const Track& track) override;
    void goToAlbum(const Track& track) override;
    void showInfo(InfoPageContent content, ui::PageTheme theme) override;
    void playSong(std::vector<Track> list, std::size_t index, std::string source, bool toggle_current,
                  std::function<void()> then) override;
    void playAlbum(std::vector<Track> tracks, std::string name, bool shuffle, std::function<void()> then) override;
    void playEverything(std::vector<Track> tracks, std::string source, bool shuffle, std::string title,
                        std::function<void()> then) override;
    void showMenu(std::string title, std::vector<Command> items, std::size_t selected = 0) override;
    void showNote(const std::string& text) override;
    void adjustVolume(int delta_percent) override;
    const SleepTimer& sleepTimer() const override { return _sleep_timer; }
    void setSleepTimer(std::size_t choice) override;
    bool pageInFront() const override { return !displaySleeping() && !_help.active() && !_menu.active(); }
    BatterySaverStatus batterySaverStatus() const override { return _battery_saver.status(); }
    bool statusBarShown() const override { return _status_bar.visible(); }
    void quit() override { _quit_requested = true; }

    // Responder: the shortcuts that work on every screen
    void keyMaps(std::vector<const KeyMap*>& maps) const override { maps.push_back(&_keys); }

private:
    MusicConfig _config;
    MusicRouter _router;
    MusicLibraryModel _library;
    PlaybackModel _playback;
    SystemVolumeModel _system_volume;
    rendering::ArtworkPaletteCache _palettes;
    AppSettings _settings;
    PlayHistory _play_history;
    DisplayPower _display_power;
    MusicVolumeHud _volume_hud;
    StatusBar _status_bar;
    SleepTimer _sleep_timer;
    BatterySaver _battery_saver;

    CoverFlowPage _cover_flow_page;
    TrackListPage _track_list_page;
    PlaybackPage _playback_page;
    QueuePage _queue_page;
    InfoPage _info_page;
    SearchPage _search_page;
    SettingsPage _settings_page;
    HelpOverlay _help;
    MenuOverlay _menu;

    KeyMap _keys{"On every screen"};
    KeyDispatcher _dispatcher;
    lv_obj_t* _hold_hint = nullptr;
    lv_obj_t* _note = nullptr;
    std::uint32_t _note_hide_at = 0;

    std::uint32_t _last_input_at = 0;
    std::uint32_t _rest_ms = 10;
    std::int64_t _history_track_id = 0;
    std::uint64_t _saved_queue_revision = 0;
    std::uint32_t _queue_saved_at = 0;
    bool _started = false;
    bool _quit_requested = false;
    int _desktop_volume_percent = 50;
    bool _desktop_volume_muted = false;

    Page& page(PageId id);
    Page& currentPage() { return page(_router.page()); }
    std::vector<Responder*> responderChain();
    void bindAppKeys();
    void toggleHelp();
    void toggleNowPlaying();
    void toggleQueue();
    void toggleMute();
    bool admitKey(bool always);
    SystemVolumeState volumeState() const noexcept;
    void applySettings(const AppSettings& settings);
    void updatePower(const PlaybackSnapshot& playback);
    // Shows the status bar where its setting asks for it.
    void updateStatusBar();
    void toggleStatusBar();
    void recordPlayedAlbum(const PlaybackSnapshot& playback);
    void saveQueue(bool force);
    void switchPage(const std::function<void()>& route);
    void updateSleepTimer();
    void createHints();
    void updateNote();
    void showHoldHint(const std::string& text);
    void hideHoldHint();
};

}  // namespace music
