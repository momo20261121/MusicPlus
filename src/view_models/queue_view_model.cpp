#include "view_models/queue_view_model.hpp"

#include <string>

namespace music {

QueueViewModel::QueueViewModel(MusicLibraryModel& library, PlaybackModel& playback)
    : _library(library), _playback(playback)
{
}

ListSelection::IdAt QueueViewModel::entryIdAt() const
{
    return [this](std::size_t row) { return static_cast<ListSelection::ItemId>(_playback.queue().entries()[row].id); };
}

void QueueViewModel::onEnter()
{
    _enter_pressed = false;
    refresh();
    const PlayQueue& queue = _playback.queue();
    _selection.reset(queue.entries().size(), entryIdAt());
    selectCurrent();
}

void QueueViewModel::update(float delta_seconds)
{
    (void)delta_seconds;
    if (refresh()) {
        _selection.update(_playback.queue().entries().size(), entryIdAt());
    }
}

bool QueueViewModel::refresh()
{
    const PlayQueue& queue = _playback.queue();
    const auto library = _library.snapshot();
    const std::uint64_t library_revision = library ? library->revision : 0;
    if (queue.revision() == _queue_revision && library_revision == _library_revision && _content_revision != 0) {
        return false;
    }
    _queue_revision = queue.revision();
    _library_revision = library_revision;
    ++_content_revision;
    _library_snapshot = library;
    const QueueEntry* current = queue.current();
    const Track* track = current && library ? findTrack(*library, current->track.id, current->track.path) : nullptr;
    _current_track = track ? static_cast<std::size_t>(track - library->tracks.data()) : kNoTrack;
    return true;
}

const Track* QueueViewModel::currentTrack() const
{
    return _library_snapshot && _current_track < _library_snapshot->tracks.size()
               ? &_library_snapshot->tracks[_current_track]
               : nullptr;
}

void QueueViewModel::setMoving(std::uint64_t entry_id)
{
    if (_moving != entry_id) {
        _moving = entry_id;
        ++_content_revision;
    }
}

void QueueViewModel::moveSelection(int offset, bool wrap) { _selection.move(offset, entryIdAt(), wrap); }

const QueueEntry* QueueViewModel::selectedEntry() const
{
    const auto& entries = _playback.queue().entries();
    return _selection.onItem() && _selection.item() < entries.size() ? &entries[_selection.item()] : nullptr;
}

void QueueViewModel::selectCurrent()
{
    const PlayQueue& queue = _playback.queue();
    if (queue.current()) {
        _selection.select(static_cast<int>(queue.currentIndex()), entryIdAt());
    }
}

bool QueueViewModel::currentSelected() const
{
    const PlayQueue& queue = _playback.queue();
    return queue.current() && _selection.onItem() && _selection.item() == queue.currentIndex();
}

std::uint64_t QueueViewModel::playingKey() const
{
    const QueueEntry* current = _playback.queue().current();
    return current ? current->id : 0;
}

TrackListContent QueueViewModel::content() const
{
    const PlayQueue& queue = _playback.queue();
    const auto& entries = queue.entries();
    TrackListContent content;
    content.id = "queue";
    content.title = "Queue";
    content.empty_text = "Play an album or a song to start a queue";
    content.cover = false;
    // Only what is on: "Shuffle  •  Repeat One  •  4 songs", or "In order  •  4 songs".
    std::string modes = queue.shuffle() ? "Shuffle" : (queue.repeat() == RepeatMode::Off ? "In order" : "");
    if (queue.repeat() != RepeatMode::Off) {
        modes += std::string(modes.empty() ? "" : "  •  ") + repeatModeName(queue.repeat());
    }
    content.subtitle = modes + "  •  " + std::to_string(entries.size()) + (entries.size() == 1 ? " song" : " songs");
    if (_moving != 0) {
        content.subtitle = "Moving: ↑ ↓ to move, Enter to place";
    }
    content.rows.reserve(entries.size());
    for (std::size_t index = 0; index < entries.size(); ++index) {
        const QueueEntry& entry = entries[index];
        content.rows.push_back({entry.id, entry.id == _moving ? "↕" : rowNumber(index + 1),
                                displayTitle(entry.track), entry.track.artist,
                                formatDuration(entry.track.duration_ms),
                                queue.current() && index < queue.currentIndex()});
    }
    return content;
}

}  // namespace music
