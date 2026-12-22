#pragma once

#include "models/music_library_model.hpp"
#include "models/playback_model.hpp"
#include "view_models/list_selection.hpp"
#include "view_models/track_list_source.hpp"
#include "view_models/view_model.hpp"

#include <cstdint>
#include <memory>

namespace music {

// The play queue as a track list. The selection follows its entry through moves.
class QueueViewModel final : public ViewModel, public TrackListSource {
public:
    QueueViewModel(MusicLibraryModel& library, PlaybackModel& playback);

    // Selects the current entry.
    void onEnter() override;
    void update(float delta_seconds) override;

    void moveSelection(int offset, bool wrap = false);
    // While a song is being moved, the header says how to move it and its row shows ↕.
    void setMoving(std::uint64_t entry_id);
    bool moving() const noexcept { return _moving != 0; }
    void setEnterPressed(bool pressed) noexcept { _enter_pressed = pressed; }
    const QueueEntry* selectedEntry() const;
    void selectCurrent();
    bool currentSelected() const;
    // The library's copy of the current track, for the page's colours, or nullptr.
    const Track* currentTrack() const;

    // TrackListSource
    std::uint64_t contentRevision() const override { return _content_revision; }
    TrackListContent content() const override;
    bool headerSelectable() const override { return false; }
    int selectedIndex() const override { return _selection.index(); }
    bool enterPressed() const override { return _enter_pressed; }
    std::uint64_t playingKey() const override;
    PlaybackSnapshot playbackSnapshot() const override { return _playback.snapshot(); }

private:
    MusicLibraryModel& _library;
    PlaybackModel& _playback;
    ListSelection _selection;
    std::uint64_t _queue_revision = 0;
    std::uint64_t _library_revision = 0;
    std::uint64_t _content_revision = 0;
    std::uint64_t _moving = 0;
    std::shared_ptr<const LibrarySnapshot> _library_snapshot;
    std::size_t _current_track = 0;  // index into _library_snapshot->tracks, or kNoTrack
    static constexpr std::size_t kNoTrack = static_cast<std::size_t>(-1);
    bool _enter_pressed = false;

    ListSelection::IdAt entryIdAt() const;
    // Returns true when the queue or the library changed.
    bool refresh();
};

}  // namespace music
