#pragma once

#include "models/music_library_model.hpp"
#include "models/playback_model.hpp"
#include "view_models/list_selection.hpp"
#include "view_models/track_list_source.hpp"
#include "view_models/view_model.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace music {

// An album's tracks, under the album header (row -1).
class AlbumListViewModel final : public ViewModel, public TrackListSource {
public:
    AlbumListViewModel(MusicLibraryModel& library, PlaybackModel& playback);

    void setAlbumId(std::string album_id);
    // All Music's order. A new order selects the first track.
    void setTrackSort(TrackSort sort, bool descending);
    bool allMusic() const noexcept;
    // Selects the track, once the album's tracks are known.
    void selectTrack(std::int64_t track_id);
    void onEnter() override;
    void update(float delta_seconds) override;

    std::shared_ptr<const LibrarySnapshot> snapshot() const;
    const Album* album() const noexcept;
    std::size_t trackCount() const noexcept;
    const Track* trackAt(std::size_t index) const noexcept;
    const Track* selectedTrack() const noexcept;
    void setEnterPressed(bool pressed) noexcept { _enter_pressed = pressed; }
    // Moves the selection; -1 selects the album header above the first track.
    void moveSelection(int offset, bool wrap = false);
    // The header's buttons: Play, Shuffle, and album Info.
    enum class HeaderAction : std::uint8_t { Play = 0, Shuffle, Info };
    bool headerSelected() const noexcept { return _selection.index() < 0; }
    HeaderAction headerAction() const noexcept { return _header_action; }
    // Moves between the header's buttons; returns false when the header isn't selected.
    bool moveHeaderAction(int direction);
    // The album's tracks, in list order.
    std::vector<Track> tracks() const;

    // TrackListSource
    std::uint64_t contentRevision() const override { return _content_revision; }
    TrackListContent content() const override;
    bool headerSelectable() const override { return true; }
    int selectedIndex() const override { return _selection.index(); }
    int headerButton() const override { return headerSelected() ? static_cast<int>(_header_action) : -1; }
    bool enterPressed() const override { return _enter_pressed; }
    std::uint64_t playingKey() const override;
    PlaybackSnapshot playbackSnapshot() const override { return _playback.snapshot(); }

private:
    MusicLibraryModel& _library;
    PlaybackModel& _playback;
    std::shared_ptr<const LibrarySnapshot> _snapshot;
    std::vector<std::size_t> _track_indices;
    std::string _album_id;
    std::uint64_t _snapshot_revision = 0;
    std::uint64_t _content_revision = 0;
    ListSelection _selection{1};  // row -1 is the album header
    bool _enter_pressed = false;
    bool _select_first_track_pending = false;
    std::int64_t _select_track_pending = 0;
    HeaderAction _header_action = HeaderAction::Play;
    TrackSort _track_sort = TrackSort::Title;
    bool _track_sort_descending = false;

    void refreshSnapshot();
    void rebuildTrackIndices();
    ListSelection::IdAt trackIdAt() const;
};

}  // namespace music
