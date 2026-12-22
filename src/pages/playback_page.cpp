#include "pages/playback_page.hpp"

#include "input/music_keys.hpp"

#include <cmath>
#include <cstdint>
#include <utility>

namespace music {
namespace {

constexpr int kLyricsScrollStep = 28;
constexpr int kVolumeStepPercent = 1;
constexpr std::uint32_t kSeekHoldMs = 400;
constexpr float kSeekStepMs = 1500.0f;

}  // namespace

PlaybackPage::PlaybackPage(AppContext& app) : _app(app), _view_model(app.library(), app.playback()), _view(_view_model)
{
    PlaybackModel& playback = _app.playback();
    // Without a track, previous, play, and next have nothing to do.
    const auto loaded = [&playback] { return playback.snapshot().hasTrack(); };
    // Previous and next, and holding them to rewind or fast-forward, share one Help row.
    constexpr const char* kPreviousNext = "Previous or next; hold to seek";
    _buttons = {{
        // Lyrics are a preference that waits for a track with lyrics, so the key always works.
        // The icon tells whether this track has lyrics: framed text, or an empty frame.
        {{"Lyrics on or off", [this] { _view_model.toggleDetailed(); }},
         [this] { return _view_model.hasLyrics() ? "playback_fullscreen.png" : "playback_lyrics_none.png"; }},
        // While held, previous and next show rewind and fast-forward.
        {{kPreviousNext, [&playback] { playback.previous(); }},
         [this] { return _seek_direction < 0 ? "playback_rewind.png" : "playback_previous.png"; },
         {},
         loaded},
        {{"Play or pause", [&playback] { playback.toggleCurrent(); }},
         [&playback] {
             return playback.snapshot().state == PlaybackState::Playing ? "playback_pause.png" : "playback_play.png";
         },
         {},
         loaded},
        {{kPreviousNext, [&playback] { playback.next(); }},
         [this] { return _seek_direction > 0 ? "playback_fast_forward.png" : "playback_next.png"; },
         {},
         loaded},
        // The queue, badged with Shuffle or Repeat when either is on.
        {{"Queue", [this] { _app.openOrReturnTo(PageId::Queue); }},
         [] { return "queue.png"; },
         [&playback] { return queueModeBadge(playback.queue()); }},
    }};
    bindActionBar(_keys, _buttons);
    // Left and Right work like 5 and 7.
    _keys.bind(music_key::Left, Trigger::Tap, {kPreviousNext, [&playback] { playback.previous(); }, loaded});
    _keys.bind(music_key::Right, Trigger::Tap, {kPreviousNext, [&playback] { playback.next(); }, loaded});
    // Holding previous or next scrubs through the track instead, until the key is let go.
    for (const auto& [key, direction] : {std::pair{music_key::Key5, -1}, std::pair{music_key::Key7, 1},
                                         std::pair{music_key::Left, -1}, std::pair{music_key::Right, 1}}) {
        Binding& hold =
            _keys.bind(key, Trigger::Hold, {kPreviousNext, [this, d = direction] { startSeeking(d); }, loaded});
        hold.hold_ms = kSeekHoldMs;
    }

    const auto lyrics = [this] { return lyricsVisible(); };
    // Esc leaves the lyrics view first, then the page.
    _keys.bind(music_key::Escape, Trigger::Tap,
               {"Back to Now Playing", [this] { _view_model.toggleDetailed(); }, lyrics});
    // In the lyrics view Up and Down scroll the lyrics; otherwise they work like D and S.
    const auto no_lyrics = [this] { return !lyricsVisible(); };
    _keys.bind(music_key::Up, Trigger::Repeat,
               {"Scroll the lyrics", [this] { _view.scrollLyricsBy(-kLyricsScrollStep); }, lyrics});
    _keys.bind(music_key::Down, Trigger::Repeat,
               {"Scroll the lyrics", [this] { _view.scrollLyricsBy(kLyricsScrollStep); }, lyrics});
    _keys.bind(music_key::Up, Trigger::Repeat,
               {"Volume up or down", [this] { _app.adjustVolume(kVolumeStepPercent); }, no_lyrics});
    _keys.bind(music_key::Down, Trigger::Repeat,
               {"Volume up or down", [this] { _app.adjustVolume(-kVolumeStepPercent); }, no_lyrics});
}

bool PlaybackPage::lyricsVisible() const { return _view_model.detailed() && _view_model.hasLyrics(); }

void PlaybackPage::enter(lv_obj_t* screen)
{
    _view_model.onEnter();
    _theme.reset();
    updateTheme();
    _view.onEnter(screen);
    showActionBar(_view.actionBar(), _buttons);
}

void PlaybackPage::keyStateChanged(Key key, bool down)
{
    if (!down &&
        (key == music_key::Key5 || key == music_key::Key7 || key == music_key::Left || key == music_key::Right)) {
        _seek_direction = 0;
    }
}

void PlaybackPage::startSeeking(int direction)
{
    _seek_direction = direction;
    _seek_started_at = lv_tick_get();
    _seek_pending_ms = 0.0f;
}

void PlaybackPage::updateSeeking(float delta_seconds)
{
    if (_seek_direction == 0) {
        return;
    }
    // 10x speed, then 30x after two seconds. Seeks go out in steps, so audio keeps playing
    // between them instead of stuttering every frame.
    const float speed = lv_tick_elaps(_seek_started_at) < 2000 ? 10.0f : 30.0f;
    _seek_pending_ms += delta_seconds * 1000.0f * speed * static_cast<float>(_seek_direction);
    if (std::abs(_seek_pending_ms) >= kSeekStepMs) {
        _app.playback().seekBy(static_cast<std::int64_t>(_seek_pending_ms));
        _seek_pending_ms = 0.0f;
    }
}

void PlaybackPage::leave()
{
    _seek_direction = 0;
    _view.onExit();
    _view_model.onExit();
}

void PlaybackPage::update(float delta_seconds)
{
    _view_model.update(delta_seconds);
    updateSeeking(delta_seconds);
    updateTheme();
    _view.setStatusBarShown(_app.statusBarShown());
    _view.update(delta_seconds);
    showActionBar(_view.actionBar(), _buttons);
}

void PlaybackPage::draw() { _view.draw(); }

void PlaybackPage::updateTheme()
{
    const Track* track = _view_model.track();
    if (auto theme = _theme.update(_app.palettes(), track)) {
        _view.setTheme(*theme);
    }
}

}  // namespace music
