#include "pages/track_list_page.hpp"

#include "input/music_keys.hpp"
#include "models/album_sort.hpp"
#include "models/track_order.hpp"
#include "pages/list_keys.hpp"
#include "pages/track_actions.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>

namespace music {
namespace {

std::string albumInfoBody(const Album& album, const Track* representative_track)
{
    std::ostringstream body;
    body << (album.artist.empty() ? "Various Artists" : album.artist) << "\n\n";
    body << album.track_count << (album.track_count == 1 ? " song" : " songs");
    if (album.duration_ms > 0) {
        const auto total_seconds = album.duration_ms / 1000;
        body << "  •  " << total_seconds / 60 << ':' << std::setw(2) << std::setfill('0') << total_seconds % 60;
    }
    if (album.playlist) {
        if (album.missing_count > 0) {
            body << "\n" << album.missing_count << (album.missing_count == 1 ? " song" : " songs")
                 << " in the playlist file aren't in the library.";
        }
        return body.str();
    }
    const std::string released = formatReleaseDate(albumReleaseDate(album));
    if (!released.empty()) {
        body << "\nReleased " << released;
    }
    if (representative_track) {
        if (!representative_track->genre.empty()) {
            body << "\n" << representative_track->genre;
        }
    }
    body << "\n\n" << (album.description.empty() ? "No album description is available." : album.description);
    return body.str();
}

}  // namespace

TrackListPage::TrackListPage(AppContext& app)
    : _app(app), _view_model(app.library(), app.playback()), _view(_view_model, TrackListView::Style::Plain)
{
    bindListKeys(_keys, {"Select a track", [this](int offset, bool wrap) { _view_model.moveSelection(offset, wrap); },
                         "Play or pause; on the header, Play, Shuffle, or Info", [this] { activateSelected(); },
                         [this] {
                             if (const Track* track = _view_model.selectedTrack()) {
                                 // All Music and playlists mix albums, so a track can lead to its own.
                                 const Album* shown = _view_model.album();
                                 const bool go_to = shown && (shown->all_music || shown->playlist);
                                 _app.showMenu(displayTitle(*track), trackActions(_app, *track, go_to));
                             }
                         },
                         [this] { return _view_model.selectedTrack() != nullptr; },
                         TrackListView::pageRows(TrackListView::Style::Plain),
                         [this](int direction) { return _view_model.moveHeaderAction(direction); }});

    // All Music only; elsewhere Tab still opens Settings.
    _keys.bind(music_key::Tab, Trigger::Press,
               {"Sort", [this] { showSortMenu(); }, [this] { return _view_model.allMusic(); }});
}

// Title, Artist, Album, Release date, Date added, or Date modified, with the current one ticked,
// then the order, which flips.
void TrackListPage::showSortMenu()
{
    const AppSettings& current = _app.settings();
    std::vector<Command> items;
    for (int index = 0; index < kTrackSortCount; ++index) {
        const auto sort = static_cast<TrackSort>(index);
        const bool chosen = sort == current.track_sort;
        items.push_back({std::string(chosen ? "✓  " : "     ") + trackSortName(sort), [this, sort, chosen] {
                             if (chosen) {
                                 return;
                             }
                             AppSettings settings = _app.settings();
                             settings.track_sort = sort;
                             settings.track_sort_descending = defaultDescendingFor(sort);
                             changeTrackSort(settings);
                         },
                         {}});
    }
    items.push_back({std::string("Order: ") + trackSortOrderName(current.track_sort, current.track_sort_descending),
                     [this] {
                         AppSettings settings = _app.settings();
                         settings.track_sort_descending = !settings.track_sort_descending;
                         changeTrackSort(settings);
                     },
                     {}});
    _app.showMenu("Sort All Music", std::move(items), static_cast<std::size_t>(current.track_sort));
}

void TrackListPage::changeTrackSort(const AppSettings& settings)
{
    _app.changeSettings(settings);
    _view_model.setTrackSort(settings.track_sort, settings.track_sort_descending);
}

void TrackListPage::pushAlbum(const Album& album)
{
    if (const Album* shown = _view_model.album()) {
        const Track* track = _view_model.selectedTrack();
        _history.push_back({shown->id, track ? track->id : 0});
    }
    setAlbum(album);
}

void TrackListPage::syncHistory(std::size_t open_lists)
{
    const std::size_t remembered = open_lists > 0 ? open_lists - 1 : 0;
    if (_history.size() <= remembered) {
        return;
    }
    // Lists were closed: the newest one still open shows what it showed before.
    _history.resize(remembered + 1);
    const Shown shown = _history.back();
    _history.pop_back();
    const auto snapshot = _app.library().snapshot();
    if (!snapshot || open_lists == 0) {
        return;
    }
    const auto album = std::find_if(snapshot->albums.begin(), snapshot->albums.end(),
                                    [&shown](const Album& candidate) { return candidate.id == shown.album_id; });
    if (album != snapshot->albums.end()) {
        setAlbum(*album);
        if (shown.track_id != 0) {
            _view_model.selectTrack(shown.track_id);
        }
    }
}

void TrackListPage::setAlbum(const Album& album)
{
    _view_model.setTrackSort(_app.settings().track_sort, _app.settings().track_sort_descending);
    _view_model.setAlbumId(album.id);
    _view.setTheme(_app.palettes().themeFor(album.cover_path));
}

void TrackListPage::enter(lv_obj_t* screen)
{
    _view_model.onEnter();
    _view.onEnter(screen);
}

void TrackListPage::leave()
{
    _view.onExit();
    _view_model.onExit();
}

void TrackListPage::update(float delta_seconds)
{
    _view_model.update(delta_seconds);
    _view.update(delta_seconds);
}

void TrackListPage::draw() { _view.draw(); }

void TrackListPage::keyStateChanged(Key key, bool down)
{
    if (key == music_key::Enter) {
        _view_model.setEnterPressed(down);  // the pressed-hand cursor
    }
}

void TrackListPage::activateSelected()
{
    const Album* album = _view_model.album();
    if (!album) {
        return;
    }
    if (_view_model.selectedTrack()) {
        _app.playSong(_view_model.tracks(), static_cast<std::size_t>(_view_model.selectedIndex()), album->title,
                      true);
        return;
    }
    using Action = AlbumListViewModel::HeaderAction;
    const Action action = _view_model.trackCount() == 0 ? Action::Info : _view_model.headerAction();
    switch (action) {
        case Action::Play:
        case Action::Shuffle: {
            // The whole album or playlist; All Music only replaces the queue.
            const bool shuffle = action == Action::Shuffle;
            if (album->all_music) {
                _app.playEverything(_view_model.tracks(), album->title, shuffle,
                                    shuffle ? "Shuffle: " + album->title : album->title);
            } else {
                _app.playAlbum(_view_model.tracks(), album->title, shuffle);
            }
            break;
        }
        case Action::Info:
            _app.showInfo({album->title, albumInfoBody(*album, _view_model.trackAt(0))},
                          _app.palettes().themeFor(album->cover_path));
            break;
    }
}

}  // namespace music
