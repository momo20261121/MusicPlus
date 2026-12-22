#include "core/music_app.hpp"

#include "assets/font_assets.hpp"
#include "audio/graphic_equalizer.hpp"
#include "core/power_plan.hpp"
#include "input/music_keys.hpp"
#include "pages/track_actions.hpp"
#include "ui/widgets.hpp"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <ctime>
#include <memory>
#include <random>
#include <utility>

namespace music {
namespace {

#if MUSIC_USE_SDL
constexpr bool kDesktop = true;
#else
constexpr bool kDesktop = false;
#endif
constexpr int kVolumeStepPercent = 1;

// The keyboard profile, applied outside text fields. Shortcuts ignore case, F/X/Z/C double
// as arrows, and the Fn-layer media keys also work without Fn, from their plain letters.
Key keyboardAlias(Key key)
{
    if (key >= 'A' && key <= 'Z') {
        key = key - 'A' + 'a';
    }
    switch (key) {
        case 'f':
            return music_key::Up;
        case 'x':
            return music_key::Down;
        case 'z':
            return music_key::Left;
        case 'c':
            return music_key::Right;
        case '4':
            return music_key::Key4;
        case '5':
            return music_key::Key5;
        case '6':
            return music_key::Key6;
        case '7':
            return music_key::Key7;
        case '8':
            return music_key::Key8;
        case ' ':
            return music_key::Space;
        case 'q':
            return music_key::PlayPause;
        case 'w':
            return music_key::Previous;
        case 'e':
            return music_key::Next;
        case 'a':
            return music_key::Mute;
        case 's':
            return music_key::VolumeDown;
        case 'd':
            return music_key::VolumeUp;
        default:
            break;
    }
    return key;
}

}  // namespace

MusicApp::MusicApp(MusicConfig config)
    : _config(std::move(config)),
      _library(_config.library),
      _play_history(_config.play_history_path),
      _battery_saver(_config.queue_path.parent_path() / "wifi_off_by_battery_saver"),
      _cover_flow_page(*this),
      _track_list_page(*this),
      _playback_page(*this),
      _queue_page(*this),
      _search_page(*this),
      _settings_page(*this),
      _help([this] { toggleHelp(); }),
      _dispatcher({
                      [this] { return responderChain(); },
                      keyboardAlias,
                      [this](bool always) { return admitKey(always); },
                      [this](const std::string& text) { showHoldHint(text); },
                      [this] { hideHoldHint(); },
                  },
                  !kDesktop)
{
    bindAppKeys();
}

MusicApp::~MusicApp() { stop(); }

void MusicApp::bindAppKeys()
{
    _keys.bind(music_key::Escape, Trigger::Tap, "Back", [this] { closePage(); });
    _keys.bind(music_key::Tab, Trigger::Press, "Settings", [this] { openOrReturnTo(PageId::Settings); });
    _keys.bind('p', Trigger::Press, "Now Playing or Queue", [this] { toggleNowPlaying(); });
    _keys.bind('o', Trigger::Press, "Now Playing or Queue", [this] { toggleQueue(); });
    // Search and the equalizer use Del for their own work first.
    _keys.bind(music_key::Backspace, Trigger::Press, "Show or hide the status bar", [this] { toggleStatusBar(); });

    // Media and volume keys work everywhere, even under Help and with the screen off.
    // Toggles run on release so a held key acts once.
    const auto media = [this](Key key, Trigger trigger, const char* label, std::function<void()> run) {
        _keys.bind(key, trigger, label, std::move(run)).always = true;
    };
    constexpr const char* kTransport = "Play or pause, previous, next";
    constexpr const char* kVolume = "Mute, volume down or up";
    media(music_key::PlayPause, Trigger::Tap, kTransport, [this] { _playback.toggleCurrent(); });
    media(music_key::Previous, Trigger::Tap, kTransport, [this] { _playback.previous(); });
    media(music_key::Next, Trigger::Tap, kTransport, [this] { _playback.next(); });
    media(music_key::Mute, Trigger::Tap, kVolume, [this] { toggleMute(); });
    media(music_key::VolumeDown, Trigger::Repeat, kVolume, [this] { adjustVolume(-kVolumeStepPercent); });
    media(music_key::VolumeUp, Trigger::Repeat, kVolume, [this] { adjustVolume(kVolumeStepPercent); });
    if (!kDesktop) {
        _keys.note({"F", "X", "Z", "C"}, "Arrow keys ↑ ↓ ← →");
    }
    _keys.bind('h', Trigger::Press, "Show or hide shortcuts", [this] { toggleHelp(); });
    _keys.bind(music_key::Help, Trigger::Press, "", [this] { toggleHelp(); });  // Fn+H
}

void MusicApp::start()
{
    if (_started) {
        return;
    }
    _started = true;
    spdlog::info("MusicApp: starting library at {}", _config.library.database_path.string());
    for (const auto& root : _config.library.roots) {
        spdlog::info("MusicApp: music root {}", root.string());
    }
    _library.start();
    initFontAssets();
    createHints();
#if !MUSIC_USE_SDL
    _system_volume.refresh();
#endif
    _status_bar.start(lv_layer_top(), volumeState());
    _volume_hud.start(lv_layer_top());
    _play_history.load();
    applySettings(loadAppSettings(_config.settings_path));
    spdlog::info("MusicApp: settings from {}", _config.settings_path.string());
    if (auto saved = loadQueue(_config.queue_path)) {
        _playback.restoreQueue(std::move(*saved));
    }
    _saved_queue_revision = _playback.queue().revision();
    _queue_saved_at = lv_tick_get();
    _last_input_at = lv_tick_get();
    _history_track_id = 0;
    _cover_flow_page.viewModel().focusCenter();
    currentPage().enter(lv_screen_active());
}

void MusicApp::stop()
{
    if (!_started) {
        return;
    }
    _dispatcher.reset();
    _menu.hide();
    _help.hide();
    hideHoldHint();
    for (lv_obj_t** hint : {&_hold_hint, &_note}) {
        if (*hint && lv_obj_is_valid(*hint)) {
            lv_obj_delete(*hint);
        }
        *hint = nullptr;
    }
    currentPage().leave();
    _router.reset();
    _display_power.shutdown();
    _battery_saver.shutdown();
    _volume_hud.shutdown();
    _status_bar.shutdown();
    saveQueue(true);
    _playback.stop();
#if !MUSIC_USE_SDL
    // Leave the system volume as shown, without Music+'s loudness offset, for other apps.
    _system_volume.setVolumeOffsetDb(0.0);
#endif
    _palettes.clear();
    shutdownFontAssets();
    _library.stop();
    _started = false;
}

void MusicApp::onKey(std::uint32_t key, bool pressed)
{
    if (pressed) {
        _dispatcher.press(key, lv_tick_get());
    } else {
        _dispatcher.release(key, lv_tick_get());
    }
}

void MusicApp::onText(std::string_view text) { _dispatcher.text(text); }

std::vector<Responder*> MusicApp::responderChain()
{
    std::vector<Responder*> chain;
    if (_help.active()) {
        chain.push_back(&_help);
    }
    if (_menu.active()) {
        chain.push_back(&_menu);
    }
    chain.push_back(&currentPage());
    chain.push_back(this);
    return chain;
}

Page& MusicApp::page(PageId id)
{
    switch (id) {
        case PageId::CoverFlow:
            return _cover_flow_page;
        case PageId::AlbumList:
            return _track_list_page;
        case PageId::Playback:
            return _playback_page;
        case PageId::Info:
            return _info_page;
        case PageId::Search:
            return _search_page;
        case PageId::Settings:
            return _settings_page;
        case PageId::Queue:
            return _queue_page;
    }
    return _cover_flow_page;
}

bool MusicApp::admitKey(bool always)
{
    // Screen timeout: the first key only wakes the screen. Media and volume keys work while
    // it is off, so playback can be controlled from a pocket.
    if (!_display_power.on()) {
        if (always) {
            return true;
        }
        _display_power.setOn(true);
        _last_input_at = lv_tick_get();
        return false;
    }
    _last_input_at = lv_tick_get();
    return true;
}

void MusicApp::update(float delta_seconds)
{
    _dispatcher.update(lv_tick_get());
    // Only the queue's playback button shows the spectrum, and only while it is on screen.
    _playback.setSpectrumShown(_router.page() == PageId::Queue && pageInFront());
    _playback.update(delta_seconds);
    const PlaybackSnapshot playback = _playback.snapshot();
    if (playback.state == PlaybackState::Playing && playback.track_id != _history_track_id) {
        _history_track_id = playback.track_id;
        recordPlayedAlbum(playback);
    }
    updatePower(playback);
    _battery_saver.update(lv_tick_get());
    saveQueue(false);
    CoverFlowViewModel& covers = _cover_flow_page.viewModel();
    if (hasCurrentPlayback(playback)) {
        covers.setNowPlayingTitle(playback.title.empty() ? "Unknown Title" : playback.title);
        covers.setNowPlayingAvailable(true);
    } else {
        covers.setNowPlayingAvailable(false);
    }
    _volume_hud.update(delta_seconds);
    updateNote();
    updateSleepTimer();
    updateStatusBar();
    _status_bar.update(volumeState());
    if (_help.active()) {
        _help.update();
        return;
    }
    currentPage().update(delta_seconds);
}

void MusicApp::setSleepTimer(std::size_t choice)
{
    _sleep_timer.choose(choice, lv_tick_get());
    _playback.setStopAfterCurrent(_sleep_timer.endOfSong());
    _playback.setFadeVolume(1.0f);
    updateSleepTimer();
}

void MusicApp::updateSleepTimer()
{
    const std::uint32_t now = lv_tick_get();
    if (_sleep_timer.endOfSong() && !_playback.stopAfterCurrent()) {
        _sleep_timer.cancel();  // the song ended and playback paused
    } else if (_sleep_timer.active() && !_sleep_timer.endOfSong()) {
        _playback.setFadeVolume(_sleep_timer.volume(now));
        if (_sleep_timer.expired(now)) {
            _playback.pause();
            _playback.setFadeVolume(1.0f);
            _sleep_timer.cancel();
            spdlog::info("MusicApp: the sleep timer paused playback");
        }
    }
    _status_bar.setSleeping(_sleep_timer.active());
}

void MusicApp::draw()
{
    if (!displaySleeping() && !_help.active()) {
        currentPage().draw();
    }
}

bool MusicApp::quitRequested() const noexcept { return _quit_requested; }

bool MusicApp::displaySleeping() const noexcept { return _display_power.skipDrawing(); }

void MusicApp::toggleHelp()
{
    if (_help.active()) {
        _help.hide();
        return;
    }
    const std::string title = currentPage().helpTitle();
    if (!title.empty()) {
        _help.show(buildHelp(title, {&currentPage(), this}), lv_screen_active());
    }
}

void MusicApp::toggleNowPlaying()
{
    if (_router.page() == PageId::Playback) {
        closePage();
    } else {
        openOrReturnTo(PageId::Playback);
    }
}

void MusicApp::toggleQueue()
{
    if (_router.page() == PageId::Queue) {
        closePage();
    } else {
        openOrReturnTo(PageId::Queue);
    }
}

void MusicApp::switchPage(const std::function<void()>& route)
{
    _menu.hide();
    currentPage().leave();
    route();
    // Closing a track list that Go to Song stacked brings back the one under it.
    _track_list_page.syncHistory(_router.count(PageId::AlbumList));
    currentPage().enter(lv_screen_active());
}

void MusicApp::openPage(PageId id)
{
    switchPage([this, id] { _router.open(id); });
}

void MusicApp::openOrReturnTo(PageId id)
{
    if (_router.page() == id) {
        return;
    }
    // Going back to an open page instead of stacking a copy keeps Esc predictable
    // when P and Tab bounce between Now Playing and Settings.
    switchPage([this, id] {
        if (!_router.closeTo(id)) {
            _router.open(id);
        }
    });
}

void MusicApp::closePage()
{
    switchPage([this] { _router.close(); });
}

void MusicApp::openNowPlaying() { openPage(PageId::Playback); }

void MusicApp::openAlbum(const Album& album)
{
    switchPage([this, &album] {
        _track_list_page.setAlbum(album);
        if (!_router.closeTo(PageId::AlbumList)) {
            _router.open(PageId::AlbumList);
        }
    });
}

void MusicApp::goToSong(const Track& track)
{
    const auto snapshot = _library.snapshot();
    if (!snapshot) {
        return;
    }
    const std::string album_id = albumIdForTrack(track);
    const auto album = std::find_if(snapshot->albums.begin(), snapshot->albums.end(),
                                    [&album_id](const Album& candidate) { return candidate.id == album_id; });
    if (!album_id.empty() && album != snapshot->albums.end()) {
        // A new track list over wherever this came from, so Esc goes back there: Search, the
        // queue, or another track list, such as All Music.
        switchPage([this, &album] {
            if (_router.contains(PageId::AlbumList)) {
                _track_list_page.pushAlbum(*album);
            } else {
                _track_list_page.setAlbum(*album);
            }
            _router.open(PageId::AlbumList);
        });
        _track_list_page.selectTrack(track.id);
    }
}

void MusicApp::goToAlbum(const Track& track)
{
    const std::string album_id = albumIdForTrack(track);
    if (album_id.empty()) {
        return;
    }
    switchPage([this, &album_id] {
        _router.reset();
        CoverFlowViewModel& covers = _cover_flow_page.viewModel();
        covers.setNowPlayingAvailable(hasCurrentPlayback(_playback.snapshot()));
        covers.focusAlbum(album_id);
    });
}

void MusicApp::showInfo(InfoPageContent content, ui::PageTheme theme)
{
    _info_page.show(std::move(content), theme);
    openPage(PageId::Info);
}

void MusicApp::playSong(std::vector<Track> list, std::size_t index, std::string source, bool toggle_current,
                        std::function<void()> then)
{
    if (index >= list.size()) {
        return;
    }
    const Track track = list[index];
    const PlayQueue& queue = _playback.queue();
    // The song that's playing, picked from any list.
    const QueueEntry* current = queue.current();
    if (current && current->track.id == track.id && current->track.path == track.path) {
        if (toggle_current || _playback.snapshot().state != PlaybackState::Playing) {
            _playback.toggleCurrent();
        }
        if (then) {
            then();
        }
        return;
    }
    // Shared, not copied, while the question is open: All Music can be thousands of tracks.
    auto shared = std::make_shared<std::vector<Track>>(std::move(list));
    auto replace = [this, shared, index, source = std::move(source), toggle_current, then] {
        _playback.playList(std::move(*shared), index, source, toggle_current);
        if (then) {
            then();
        }
    };
    // In the list the queue came from, it jumps within the queue, keeping its edits.
    if (queue.empty() || queue.hasSource(*shared)) {
        replace();
        return;
    }
    showMenu(displayTitle(track), {
                                      {"Play now",
                                       [this, track, then] {
                                           _playback.playNow(track);
                                           if (then) {
                                               then();
                                           }
                                       },
                                       {}},
                                      {"Play next", [this, track] { queueTrack(*this, track, true); }, {}},
                                      {"Add to queue", [this, track] { queueTrack(*this, track, false); }, {}},
                                      {"Replace the queue", std::move(replace), {}},
                                  });
}

void MusicApp::playAlbum(std::vector<Track> tracks, std::string name, bool shuffle, std::function<void()> then)
{
    if (tracks.empty()) {
        return;
    }
    auto list = std::make_shared<const std::vector<Track>>(std::move(tracks));
    auto replace = [this, list, name, shuffle, then] {
        if (shuffle) {
            _playback.playShuffled(*list, name);
        } else {
            _playback.playList(*list, 0, name, false);
        }
        if (then) {
            then();
        }
    };
    // Into an empty queue, or the album the queue came from: Play starts it from the top, within
    // the queue, and Shuffle reshuffles it.
    const PlayQueue& queue = _playback.queue();
    if (queue.empty() || queue.hasSource(*list)) {
        replace();
        return;
    }
    // Kept as a block: in album order, or shuffled once as it goes in.
    const auto block = [list, shuffle] {
        std::vector<Track> ordered = *list;
        if (shuffle) {
            std::shuffle(ordered.begin(), ordered.end(), std::mt19937{std::random_device{}()});
        }
        return ordered;
    };
    showMenu(shuffle ? "Shuffle: " + name : name,
             {
                 {"Play now",
                  [this, block, name, then] {
                      _playback.playNow(block(), name);
                      if (then) {
                          then();
                      }
                  },
                  {}},
                 {"Play next", [this, block, name] { queueTracks(*this, block(), name, true); }, {}},
                 {"Add to queue", [this, block, name] { queueTracks(*this, block(), name, false); }, {}},
                 {"Replace the queue", std::move(replace), {}},
             });
}

void MusicApp::playEverything(std::vector<Track> tracks, std::string source, bool shuffle, std::string title,
                              std::function<void()> then)
{
    if (tracks.empty()) {
        return;
    }
    auto list = std::make_shared<std::vector<Track>>(std::move(tracks));
    auto replace = [this, list, source = std::move(source), shuffle, then] {
        if (shuffle) {
            _playback.playShuffled(std::move(*list), source);
        } else {
            _playback.playList(std::move(*list), 0, source, false);
        }
        if (then) {
            then();
        }
    };
    const PlayQueue& queue = _playback.queue();
    if (queue.empty() || queue.hasSource(*list)) {
        replace();
        return;
    }
    showMenu(std::move(title), {{"Replace the queue", std::move(replace), {}}, {"Cancel", [] {}, {}}});
}

void MusicApp::showMenu(std::string title, std::vector<Command> items, std::size_t selected)
{
    _menu.show(std::move(title), std::move(items), lv_layer_top(), selected);
}

void MusicApp::adjustVolume(int delta_percent)
{
#if MUSIC_USE_SDL
    // SDL has no CardputerZero Fn layer. Keep desktop testing side-effect free:
    // simulate the volume state instead of changing the host system volume.
    _desktop_volume_percent = SystemVolumeModel::clampPercent(_desktop_volume_percent + delta_percent);
    _desktop_volume_muted = false;
    _volume_hud.showVolume(_desktop_volume_percent);
#else
    const SystemVolumeResult result = _system_volume.adjustVolume(delta_percent);
    if (!result.success) {
        spdlog::warn("MusicApp: system volume shortcut failed (delta={}%)", delta_percent);
    } else {
        _volume_hud.showVolume(result.state.percent);
    }
#endif
}

void MusicApp::toggleMute()
{
#if MUSIC_USE_SDL
    _desktop_volume_muted = !_desktop_volume_muted;
    _volume_hud.showMute(_desktop_volume_muted, _desktop_volume_percent);
#else
    const SystemVolumeResult result = _system_volume.toggleMute();
    if (!result.success) {
        spdlog::warn("MusicApp: system mute shortcut failed");
    } else {
        _volume_hud.showMute(result.state.muted, result.state.percent);
    }
#endif
}

SystemVolumeState MusicApp::volumeState() const noexcept
{
#if MUSIC_USE_SDL
    return {_desktop_volume_percent, _desktop_volume_muted, true, true};
#else
    return _system_volume.state();
#endif
}

void MusicApp::changeSettings(const AppSettings& settings)
{
    applySettings(settings);
    if (!saveAppSettings(_config.settings_path, _settings)) {
        spdlog::warn("MusicApp: cannot save settings to {}", _config.settings_path.string());
    }
}

void MusicApp::applySettings(const AppSettings& settings)
{
    _settings = settings;
    _playback.setEqualizer(_settings.eq_gains_db, audio::effectivePreampDb(_settings), _settings.eq_enabled);
#if !MUSIC_USE_SDL
    _system_volume.setVolumeOffsetDb(audio::loudnessMatchDb(_settings));
#endif
    updateStatusBar();
    _battery_saver.setEnabled(_settings.battery_saver);
    _cover_flow_page.viewModel().setAlbumOrder(_settings.album_sort, _settings.album_sort_descending, &_play_history);
    _cover_flow_page.viewModel().setShown(_settings.browse_show);
    _library.setMeasureLoudness(_settings.loudness_levelling);
    _playback.setLevelling(_settings.loudness_levelling, [this](const std::filesystem::path& path) {
        const auto loudness = _library.loudnessOf(path);
        return loudness ? std::optional<TrackLoudness>(TrackLoudness{loudness->lufs, loudness->peak}) : std::nullopt;
    });
}

void MusicApp::updatePower(const PlaybackSnapshot& playback)
{
    const PowerPlan plan =
        planPower(_settings.screen_off_seconds, lv_tick_elaps(_last_input_at),
                  _display_power.on(), playback.state == PlaybackState::Playing, _dispatcher.holding());
    if (plan.screen_off && _display_power.on()) {
        _display_power.setOn(false);
    }
    _rest_ms = plan.rest_ms;
}

void MusicApp::toggleStatusBar()
{
    AppSettings settings = _settings;
    settings.status_bar = _status_bar.visible() ? StatusBarMode::Hide : StatusBarMode::Show;
    changeSettings(settings);
}

void MusicApp::updateStatusBar()
{
    bool visible = _settings.status_bar == StatusBarMode::Show;
    if (_settings.status_bar == StatusBarMode::NowPlaying) {
        visible = _router.page() == PageId::Playback && !_playback_page.lyricsVisible();
    }
    if (visible != _status_bar.visible()) {
        _status_bar.setVisible(visible);
    }
}

void MusicApp::recordPlayedAlbum(const PlaybackSnapshot& playback)
{
    const auto snapshot = _library.snapshot();
    if (!snapshot) {
        return;
    }
    const auto track = std::find_if(snapshot->tracks.begin(), snapshot->tracks.end(),
                                    [&playback](const Track& candidate) { return candidate.id == playback.track_id; });
    if (track != snapshot->tracks.end()) {
        _play_history.record(albumIdForTrack(*track), static_cast<std::int64_t>(std::time(nullptr)));
    }
}

void MusicApp::saveQueue(bool force)
{
    // Save when the queue changes, and now and then while playing so the position survives
    // a power cut.
    constexpr std::uint32_t kPositionSaveMs = 15000;
    const bool changed = _playback.queue().revision() != _saved_queue_revision;
    const bool playing = _playback.snapshot().state == PlaybackState::Playing;
    if (!force && !changed && !(playing && lv_tick_elaps(_queue_saved_at) >= kPositionSaveMs)) {
        return;
    }
    if (!music::saveQueue(_config.queue_path, _playback.savedQueue())) {
        spdlog::warn("MusicApp: cannot save the queue to {}", _config.queue_path.string());
    }
    _saved_queue_revision = _playback.queue().revision();
    _queue_saved_at = lv_tick_get();
}

namespace {

// A pill over everything on the top layer, above the action bar: the hold hint and notes.
lv_obj_t* createHint()
{
    lv_obj_t* hint = lv_label_create(lv_layer_top());
    lv_obj_set_size(hint, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_text_font(hint, font(FontFamily::Sans, FontSize::Px12), LV_PART_MAIN);
    lv_obj_set_style_text_color(hint, lv_color_hex(ui::palette::kAccent), LV_PART_MAIN);
    lv_obj_set_style_bg_color(hint, lv_color_hex(0x474747), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(hint, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(hint, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(hint, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(hint, 5, LV_PART_MAIN);
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_remove_flag(hint, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(hint, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(hint, LV_OBJ_FLAG_HIDDEN);
    return hint;
}

void showHint(lv_obj_t* hint, const std::string& text)
{
    if (!hint || !lv_obj_is_valid(hint)) {
        return;
    }
    lv_label_set_text(hint, text.c_str());
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -38);
    lv_obj_remove_flag(hint, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(hint);
}

}  // namespace

void MusicApp::createHints()
{
    if (!_hold_hint) {
        _hold_hint = createHint();
    }
    if (!_note) {
        _note = createHint();
    }
}

void MusicApp::showNote(const std::string& text)
{
    constexpr std::uint32_t kNoteMs = 1500;
    showHint(_note, text);
    _note_hide_at = lv_tick_get() + kNoteMs;
}

void MusicApp::updateNote()
{
    if (_note && lv_obj_is_valid(_note) && !lv_obj_has_flag(_note, LV_OBJ_FLAG_HIDDEN) &&
        static_cast<std::int32_t>(lv_tick_get() - _note_hide_at) >= 0) {
        lv_obj_add_flag(_note, LV_OBJ_FLAG_HIDDEN);
    }
}

void MusicApp::showHoldHint(const std::string& text)
{
    showHint(_hold_hint, text);
    // The hint takes the note's place.
    if (_note && lv_obj_is_valid(_note)) {
        lv_obj_add_flag(_note, LV_OBJ_FLAG_HIDDEN);
    }
}

void MusicApp::hideHoldHint()
{
    if (_hold_hint && lv_obj_is_valid(_hold_hint)) {
        lv_obj_add_flag(_hold_hint, LV_OBJ_FLAG_HIDDEN);
    }
}

}  // namespace music
