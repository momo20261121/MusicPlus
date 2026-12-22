#include "view_models/album_list_view_model.hpp"

#include "models/track_order.hpp"

#include <algorithm>
#include <cctype>
#include <utility>

namespace music {
namespace {

std::string lowerAscii(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    return value;
}

}  // namespace

AlbumListViewModel::AlbumListViewModel(MusicLibraryModel& library, PlaybackModel& playback)
    : _library(library), _playback(playback)
{
}

void AlbumListViewModel::setAlbumId(std::string album_id)
{
    if (_album_id == album_id) {
        return;
    }
    _album_id = std::move(album_id);
    _selection = ListSelection(1);
    _header_action = HeaderAction::Play;
    _select_first_track_pending = true;
    _snapshot.reset();
    _snapshot_revision = 0;
}

bool AlbumListViewModel::moveHeaderAction(int direction)
{
    if (!headerSelected()) {
        return false;
    }
    const int next = std::clamp(static_cast<int>(_header_action) + direction, 0, 2);
    if (next != static_cast<int>(_header_action)) {
        _header_action = static_cast<HeaderAction>(next);
    }
    return true;
}

void AlbumListViewModel::setTrackSort(TrackSort sort, bool descending)
{
    if (_track_sort == sort && _track_sort_descending == descending) {
        return;
    }
    _track_sort = sort;
    _track_sort_descending = descending;
    if (allMusic()) {
        rebuildTrackIndices();
        if (!_track_indices.empty()) {
            _selection.select(0, trackIdAt());
        }
    }
}

void AlbumListViewModel::selectTrack(std::int64_t track_id)
{
    _select_track_pending = track_id;
    if (_snapshot) {
        rebuildTrackIndices();
    }
}

bool AlbumListViewModel::allMusic() const noexcept
{
    const Album* shown = album();
    return shown && shown->all_music;
}

void AlbumListViewModel::onEnter()
{
    _enter_pressed = false;
    refreshSnapshot();
}

void AlbumListViewModel::update(float delta_seconds)
{
    (void)delta_seconds;
    refreshSnapshot();
}

std::shared_ptr<const LibrarySnapshot> AlbumListViewModel::snapshot() const { return _snapshot; }

const Album* AlbumListViewModel::album() const noexcept
{
    if (!_snapshot) {
        return nullptr;
    }
    const auto found = std::find_if(_snapshot->albums.begin(), _snapshot->albums.end(),
                                    [this](const Album& candidate) { return candidate.id == _album_id; });
    return found == _snapshot->albums.end() ? nullptr : &*found;
}

std::size_t AlbumListViewModel::trackCount() const noexcept { return _track_indices.size(); }

const Track* AlbumListViewModel::trackAt(std::size_t index) const noexcept
{
    if (!_snapshot || index >= _track_indices.size() || _track_indices[index] >= _snapshot->tracks.size()) {
        return nullptr;
    }
    return &_snapshot->tracks[_track_indices[index]];
}

const Track* AlbumListViewModel::selectedTrack() const noexcept
{
    return _selection.onItem() ? trackAt(_selection.item()) : nullptr;
}

std::uint64_t AlbumListViewModel::playingKey() const
{
    return static_cast<std::uint64_t>(_playback.snapshot().track_id);
}

TrackListContent AlbumListViewModel::content() const
{
    TrackListContent content;
    content.empty_text = "No tracks";
    const Album* shown = album();
    if (!shown) {
        return content;
    }
    content.id = shown->id;
    content.cover_path = shown->cover_path;
    content.title = shown->title;
    if (shown->all_music) {
        content.subtitle = std::string("By ") + trackSortName(_track_sort) + ", " +
                           trackSortOrderName(_track_sort, _track_sort_descending);
    } else if (shown->playlist && shown->missing_count > 0) {
        const std::size_t listed = shown->track_count + shown->missing_count;
        content.subtitle = std::to_string(shown->track_count) + " of " + std::to_string(listed) + " songs found";
    } else {
        content.subtitle = shown->artist.empty() ? "Various Artists" : shown->artist;
    }
    content.footer = std::to_string(shown->track_count) + (shown->track_count == 1 ? " song" : " songs");
    if (!_track_indices.empty()) {
        using Icon = HeaderButton::Icon;
        content.header_buttons = {{Icon::Play, "Play"}, {Icon::Shuffle, "Shuffle"}, {Icon::None, "Info"}};
    }
    if (shown->duration_ms > 0) {
        content.footer += "  •  " + formatDuration(shown->duration_ms);
    }
    std::vector<const Track*> tracks;
    tracks.reserve(_track_indices.size());
    for (std::size_t row = 0; row < _track_indices.size(); ++row) {
        tracks.push_back(trackAt(row));
    }
    // An album shows its tagged track numbers; All Music and playlists count their rows.
    std::vector<std::string> numbers;
    if (!shown->all_music && !shown->playlist) {
        numbers = albumTrackNumbers(tracks);
    }
    content.rows.reserve(tracks.size());
    const std::string album_artist = lowerAscii(shown->artist);
    for (std::size_t row = 0; row < tracks.size(); ++row) {
        const Track& track = *tracks[row];
        // All Music and playlists name every artist; an album only those other than its own, such as a guest.
        const bool show_artist = shown->all_music || shown->playlist || lowerAscii(track.artist) != album_artist;
        content.rows.push_back({static_cast<std::uint64_t>(track.id),
                                row < numbers.size() ? numbers[row] : rowNumber(row + 1), displayTitle(track),
                                show_artist ? track.artist : std::string{}, formatDuration(track.duration_ms)});
    }
    return content;
}

void AlbumListViewModel::refreshSnapshot()
{
    auto next = _library.snapshot();
    if (!next || (_snapshot && next->revision == _snapshot_revision)) {
        return;
    }

    _snapshot = std::move(next);
    _snapshot_revision = _snapshot->revision;
    rebuildTrackIndices();
}

ListSelection::IdAt AlbumListViewModel::trackIdAt() const
{
    return [this](std::size_t row) { return _snapshot->tracks[_track_indices[row]].id; };
}

void AlbumListViewModel::rebuildTrackIndices()
{
    _track_indices.clear();
    const Album* selected_album = album();
    if (_snapshot && selected_album) {
        _track_indices = albumTrackIndices(*_snapshot, *selected_album);
    }
    if (_snapshot && selected_album && selected_album->all_music) {
        sortTracks(_track_indices, _snapshot->tracks, _track_sort, _track_sort_descending);
    }
    ++_content_revision;
    _selection.update(_track_indices.size(), trackIdAt());
    if (_select_first_track_pending && !_track_indices.empty()) {
        _selection.select(0, trackIdAt());
        _select_first_track_pending = false;
    }
    if (_select_track_pending != 0) {
        for (std::size_t row = 0; row < _track_indices.size(); ++row) {
            if (trackAt(row)->id == _select_track_pending) {
                _selection.select(static_cast<int>(row), trackIdAt());
                _select_track_pending = 0;
                break;
            }
        }
    }
}

void AlbumListViewModel::moveSelection(int offset, bool wrap) { _selection.move(offset, trackIdAt(), wrap); }

std::vector<Track> AlbumListViewModel::tracks() const
{
    std::vector<Track> tracks;
    tracks.reserve(_track_indices.size());
    for (std::size_t row = 0; row < _track_indices.size(); ++row) {
        tracks.push_back(*trackAt(row));
    }
    return tracks;
}

}  // namespace music
