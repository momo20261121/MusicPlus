#pragma once

#include "models/app_settings.hpp"
#include "models/music_library_model.hpp"
#include "view_models/view_model.hpp"

#include <memory>
#include <string>

namespace music {

class PlayHistory;

class CoverFlowViewModel final : public ViewModel {
public:
    explicit CoverFlowViewModel(MusicLibraryModel& library);

    void onEnter() override;
    void update(float delta_seconds) override;

    std::shared_ptr<const LibrarySnapshot> snapshot() const;
    ScanState scanState() const;
    int coverCount() const noexcept;
    const Album& coverAt(int index) const noexcept;
    const Album& selectedCover() const noexcept;
    float animatedPosition() const noexcept;
    void setNowPlayingAvailable(bool available) noexcept;
    // The current track's title, shown under the Now Playing card.
    void setNowPlayingTitle(const std::string& title);
    void focusCenter() noexcept;
    // Shows the album's card in the middle at once, without sliding there. Returns false when
    // the library has no such album.
    bool focusAlbum(const std::string& album_id);
    // Moves the selection by `offset` cards, wrapping around.
    void browse(int offset);
    // Slides the covers continuously at `cards_per_second` (negative to the left) until set
    // back to 0. Then they settle on the next card in the direction of travel, as a released
    // arrow key does, or with `settle_forward` false on the card nearest the center, as a tilt does.
    void setGlideSpeed(float cards_per_second, bool settle_forward = true);
    // Spins to a shown album or playlist picked at random, other than the selected one.
    // Returns false when there is no other eligible cover.
    bool selectRandomCover(std::uint32_t random);
    bool centerSelected() const noexcept;
    bool nowPlayingSelected() const noexcept;
    // Re-sorts the albums on the next update. The history must outlive this view model.
    void setAlbumOrder(AlbumSort sort, bool descending, const PlayHistory* history);
    // Albums, playlists, or both, besides Shuffle All and All Music.
    void setShown(BrowseShow show);

private:
    MusicLibraryModel& _library;
    Album _now_playing;
    std::shared_ptr<const LibrarySnapshot> _source;    // the library's snapshot
    std::shared_ptr<const LibrarySnapshot> _snapshot;  // its albums in the chosen order
    std::uint64_t _revision = 0;
    AlbumSort _sort = AlbumSort::Title;
    bool _descending = false;
    BrowseShow _show = BrowseShow::Both;
    const PlayHistory* _history = nullptr;
    std::uint64_t _sorted_history_revision = 0;
    bool _order_dirty = true;
    bool _now_playing_available = false;
    int _selected_index = 0;
    float _animated_position = 0.0f;
    float _selection_velocity = 0.0f;
    float _glide_speed = 0.0f;
    float _glide_offset = 0.0f;  // how far past the selected card the covers are, -0.5 to 0.5

    void refreshSnapshot();
    void selectRelative(int offset);
};

}  // namespace music
