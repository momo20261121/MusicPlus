#include "pages/cover_flow_page.hpp"

#include "core/glide.hpp"
#include "core/music_guides.hpp"
#include "input/music_keys.hpp"

#include <algorithm>
#include <cmath>
#include <random>

namespace music {

CoverFlowPage::CoverFlowPage(AppContext& app) : _app(app), _view_model(app.library()), _view(_view_model)
{
    constexpr const char* kBrowse = "Browse covers; hold to go faster";
    _keys.bind(music_key::Left, Trigger::Press, kBrowse, [this] { _view_model.browse(-1); });
    _keys.bind(music_key::Right, Trigger::Press, kBrowse, [this] { _view_model.browse(1); });
    for (const auto& [key, direction] : {std::pair{music_key::Left, -1}, std::pair{music_key::Right, 1}}) {
        Binding& hold = _keys.bind(key, Trigger::Hold, kBrowse, [this, d = direction] {
            _held_direction = d;
            _held_since = lv_tick_get();
        });
        hold.hold_ms = kKeyGlide.after_ms;
    }
    const auto motion_on = [this] { return _app.settings().tilt != TiltMode::Off; };
    _keys.bind('r', Trigger::Press, "Random album or playlist", [this] { jumpToRandomCover(); });
    _keys.note({"Tilt", "Shake"}, "Tilt to move; shake for a random album or playlist")
        .command.enabled = motion_on;
    // Enter acts on release, so holding it on an album or playlist can offer Play or Shuffle instead.
    _keys.bind(music_key::Enter, Trigger::Tap, "Open the selected card", [this] { openSelectedCard(); });
    _keys.bind(music_key::Enter, Trigger::Hold,
               {"Hold to play or shuffle an album", [this] { showAlbumMenu(); }, [this] { return albumSelected(); }});
    _keys.bind(music_key::Up, Trigger::Press, "Search", [this] { _app.openPage(PageId::Search); });
    constexpr const char* kCenter = "Back to center; hold to exit";
    _keys.bind(music_key::Escape, Trigger::Tap, kCenter, [this] {
        _shuffle_all_requested = false;
        _view_model.focusCenter();
    });
    Binding& exit = _keys.bind(music_key::Escape, Trigger::Hold,
                               {kCenter, [this] { _app.quit(); }, [this] { return _view_model.centerSelected(); }});
    exit.hold_ms = 700;
    exit.hold_hint = "Hold ESC to exit";
}

void CoverFlowPage::enter(lv_obj_t* screen)
{
    _view_model.setNowPlayingAvailable(hasCurrentPlayback(_app.playback().snapshot()));
    _view_model.onEnter();
    _view.onEnter(screen);
    _seen_shakes = 0;
    _tilt.reset();
}

void CoverFlowPage::leave()
{
    _shuffle_all_requested = false;
    _motion.setActive(false);
    _sensing = false;
    _held_direction = 0;
    _tilt.reset();
    _view_model.setGlideSpeed(0.0f);
    _view.onExit();
    _view_model.onExit();
}

void CoverFlowPage::update(float delta_seconds)
{
    updateGlide();
    _view_model.update(delta_seconds);
    _view.update(delta_seconds);
    if (_shuffle_all_requested) {
        startShuffleAll();
    }
}

void CoverFlowPage::draw() { _view.draw(); }

void CoverFlowPage::keyStateChanged(Key key, bool down)
{
    if (!down && (key == music_key::Left || key == music_key::Right)) {
        _held_direction = 0;
    }
}

void CoverFlowPage::updateGlide()
{
    // The sensor reads only while Cover Flow is on screen, not with the screen off or under a
    // menu. A restarted sensor counts shakes from zero.
    const bool in_front = _app.pageInFront();
    const bool sensing = in_front && _app.settings().tilt != TiltMode::Off;
    if (sensing != _sensing) {
        _sensing = sensing;
        _motion.setActive(sensing);
        _seen_shakes = 0;
    }
    const MotionReading motion = _motion.reading();
    if (motion.shakes != _seen_shakes) {
        _seen_shakes = motion.shakes;
        if (in_front && _held_direction == 0) {
            jumpToRandomCover();
        }
    }

    // A fresh tilt moves one card, like an arrow press; a held arrow takes precedence.
    const bool usable = sensing && motion.available && motion.steady;
    const TiltGesture::Step tilt =
        _tilt.update(motion.tilt_degrees, usable, _app.settings().tilt == TiltMode::Reversed, lv_tick_get());
    if (tilt.move != 0 && _held_direction == 0) {
        _shuffle_all_requested = false;
        _view_model.browse(tilt.move);
    }
    float speed = tilt.speed;
    if (_held_direction != 0) {
        speed = static_cast<float>(_held_direction) * glideSpeed(kKeyGlide, lv_tick_elaps(_held_since));
    }
    if (speed != 0.0f) {
        _key_slide = _held_direction != 0;
    }
    // A released arrow settles on the next card; a tilt stops on the card it is showing.
    _view_model.setGlideSpeed(in_front ? speed : 0.0f, _key_slide);
}

void CoverFlowPage::jumpToRandomCover()
{
    _shuffle_all_requested = false;
    _held_direction = 0;
    _view_model.selectRandomCover(static_cast<std::uint32_t>(std::random_device{}()));
}

void CoverFlowPage::openSelectedCard()
{
    if (_view_model.nowPlayingSelected()) {
        _app.openNowPlaying();
        return;
    }
    const Album& cover = _view_model.selectedCover();
    if (cover.shuffle_all) {
        _shuffle_all_requested = true;
        startShuffleAll();
        return;
    }
    if (const MusicGuide* guide = findMusicGuide(cover.guide_topic)) {
        _app.showInfo({guide->page_title, guide->page_body}, _app.palettes().themeFor(cover.cover_path));
        return;
    }
    _app.openAlbum(cover);
}

bool CoverFlowPage::albumSelected() const
{
    if (_view_model.nowPlayingSelected() || _view_model.coverCount() == 0) {
        return false;
    }
    // Albums and playlists; All Music and Shuffle All are too big to play now or next.
    const Album& cover = _view_model.selectedCover();
    return !cover.shuffle_all && !cover.all_music && cover.guide_topic == GuideTopic::None && cover.track_count > 0;
}

std::vector<Track> CoverFlowPage::selectedTracks() const
{
    std::vector<Track> tracks;
    const auto snapshot = _app.library().snapshot();
    if (!snapshot || _view_model.nowPlayingSelected()) {
        return tracks;
    }
    const Album& cover = _view_model.selectedCover();
    const std::vector<std::size_t> indices = albumTrackIndices(*snapshot, cover);
    tracks.reserve(indices.size());
    for (const std::size_t index : indices) {
        tracks.push_back(snapshot->tracks[index]);
    }
    return tracks;
}

void CoverFlowPage::showAlbumMenu()
{
    auto tracks = std::make_shared<const std::vector<Track>>(selectedTracks());
    if (tracks->empty()) {
        return;
    }
    const std::string name = _view_model.selectedCover().title;
    // Each then asks whether to play the album now, next, or last, or to replace the queue.
    // Playing now goes on to Now Playing, as Shuffle All does.
    const auto play = [this, tracks, name](bool shuffle) {
        return [this, tracks, name, shuffle] { _app.playAlbum(*tracks, name, shuffle, [this] { _app.openNowPlaying(); }); };
    };
    _app.showMenu(name, {{"Play", play(false), {}}, {"Shuffle", play(true), {}}});
}

void CoverFlowPage::startShuffleAll()
{
    if (!_view_model.selectedCover().shuffle_all) {
        _shuffle_all_requested = false;
        return;
    }
    const ScanPhase phase = _app.library().scanState().phase;
    if (phase != ScanPhase::Complete && phase != ScanPhase::Error) {
        return;
    }
    _shuffle_all_requested = false;
    const auto snapshot = _app.library().snapshot();
    if (snapshot && !snapshot->tracks.empty()) {
        _app.playEverything(snapshot->tracks, "Shuffle All", true, "Shuffle All", [this] { _app.openNowPlaying(); });
    }
}

}  // namespace music
