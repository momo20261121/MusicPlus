#include "models/play_queue.hpp"

#include <algorithm>
#include <utility>

namespace music {

PlayQueue::PlayQueue() : _random(std::random_device{}()) {}

QueueEntry PlayQueue::makeEntry(Track track, std::size_t source_index)
{
    return QueueEntry{_next_id++, std::move(track), source_index};
}

void PlayQueue::replace(std::vector<Track> tracks, std::size_t start, std::string source_name)
{
    _entries.clear();
    _source_ids.clear();
    _entries.reserve(tracks.size());
    _source_ids.reserve(tracks.size());
    for (std::size_t index = 0; index < tracks.size(); ++index) {
        _source_ids.push_back(tracks[index].id);
        _entries.push_back(makeEntry(std::move(tracks[index]), index));
    }
    _source_name = std::move(source_name);
    _current = _entries.empty() ? kNone : std::min(start, _entries.size() - 1);
    if (_shuffle) {
        shuffleUpcoming();
    }
    changed();
}

void PlayQueue::replaceShuffled(std::vector<Track> tracks, std::string source_name)
{
    _shuffle = true;
    const std::size_t start =
        tracks.empty() ? 0 : std::uniform_int_distribution<std::size_t>(0, tracks.size() - 1)(_random);
    replace(std::move(tracks), start, std::move(source_name));
}

void PlayQueue::clear()
{
    _entries.clear();
    _source_ids.clear();
    _source_name.clear();
    _current = kNone;
    changed();
}

void PlayQueue::keepOnlyCurrent()
{
    const QueueEntry* playing = current();
    if (!playing) {
        clear();
        return;
    }
    QueueEntry kept = *playing;
    kept.source_index = 0;
    _source_ids = {kept.track.id};
    _source_name.clear();
    _entries = {std::move(kept)};
    _current = 0;
    changed();
}

void PlayQueue::insertAdded(std::size_t position, Track track)
{
    if (_entries.empty()) {
        replace({std::move(track)}, 0, {});
        _entries.front().source_index = QueueEntry::kAdded;
        _source_ids.clear();
        return;
    }
    position = std::min(position, _entries.size());
    _entries.insert(_entries.begin() + static_cast<std::ptrdiff_t>(position),
                    makeEntry(std::move(track), QueueEntry::kAdded));
    if (_current != kNone && position <= _current) {
        ++_current;
    }
    changed();
}

void PlayQueue::playNext(Track track) { insertAdded(_current == kNone ? 0 : _current + 1, std::move(track)); }

void PlayQueue::playNext(const std::vector<Track>& tracks)
{
    // Each goes right after the current track, so the last goes in first.
    for (auto track = tracks.rbegin(); track != tracks.rend(); ++track) {
        playNext(*track);
    }
}

void PlayQueue::addToQueue(const std::vector<Track>& tracks)
{
    for (const Track& track : tracks) {
        addToQueue(track);
    }
}

void PlayQueue::addToQueue(Track track)
{
    std::size_t position = _current == kNone ? 0 : _current + 1;
    while (position < _entries.size() && _entries[position].added()) {
        ++position;
    }
    insertAdded(position, std::move(track));
}

bool PlayQueue::remove(std::uint64_t entry_id)
{
    const std::size_t index = indexOf(entry_id);
    if (index == kNone) {
        return false;
    }
    _entries.erase(_entries.begin() + static_cast<std::ptrdiff_t>(index));
    const bool was_current = index == _current;
    if (was_current) {
        // The next entry takes its place; past the end, nothing is current.
        _current = index < _entries.size() ? index : kNone;
    } else if (_current != kNone && index < _current) {
        --_current;
    }
    if (_entries.empty()) {
        _source_ids.clear();
        _source_name.clear();
    }
    changed();
    return was_current;
}

bool PlayQueue::moveToNext(std::uint64_t entry_id)
{
    const std::size_t index = indexOf(entry_id);
    if (index == kNone || index == _current) {
        return false;
    }
    QueueEntry entry = std::move(_entries[index]);
    _entries.erase(_entries.begin() + static_cast<std::ptrdiff_t>(index));
    if (_current != kNone && index < _current) {
        --_current;
    }
    const std::size_t target = _current == kNone ? 0 : _current + 1;
    _entries.insert(_entries.begin() + static_cast<std::ptrdiff_t>(target), std::move(entry));
    changed();
    return true;
}

bool PlayQueue::move(std::uint64_t entry_id, int offset)
{
    const std::size_t index = indexOf(entry_id);
    if (index == kNone || _entries.empty()) {
        return false;
    }
    const auto last = static_cast<std::ptrdiff_t>(_entries.size()) - 1;
    const auto target =
        static_cast<std::size_t>(std::clamp(static_cast<std::ptrdiff_t>(index) + offset, std::ptrdiff_t{0}, last));
    if (target == index) {
        return false;
    }
    QueueEntry entry = std::move(_entries[index]);
    _entries.erase(_entries.begin() + static_cast<std::ptrdiff_t>(index));
    _entries.insert(_entries.begin() + static_cast<std::ptrdiff_t>(target), std::move(entry));
    // The current entry stays current, wherever it now is.
    if (_current == index) {
        _current = target;
    } else if (_current != kNone && index < _current && target >= _current) {
        --_current;
    } else if (_current != kNone && index > _current && target <= _current) {
        ++_current;
    }
    changed();
    return true;
}

bool PlayQueue::jump(std::uint64_t entry_id)
{
    const std::size_t index = indexOf(entry_id);
    if (index == kNone) {
        return false;
    }
    _current = index;
    changed();
    return true;
}

void PlayQueue::setShuffle(bool shuffle)
{
    if (shuffle == _shuffle) {
        return;
    }
    _shuffle = shuffle;
    if (shuffle) {
        shuffleUpcoming();
    } else {
        restoreOrder();
    }
    changed();
}

void PlayQueue::setRepeat(RepeatMode repeat)
{
    if (repeat != _repeat) {
        _repeat = repeat;
        changed();
    }
}

void PlayQueue::cycleRepeat()
{
    switch (_repeat) {
        case RepeatMode::Off:
            setRepeat(RepeatMode::All);
            break;
        case RepeatMode::All:
            setRepeat(RepeatMode::One);
            break;
        case RepeatMode::One:
            setRepeat(RepeatMode::Off);
            break;
    }
}

// New order: the current entry, then every other entry in random order.
void PlayQueue::shuffleUpcoming()
{
    if (_current == kNone) {
        return;
    }
    std::swap(_entries[0], _entries[_current]);
    _current = 0;
    std::shuffle(_entries.begin() + 1, _entries.end(), _random);
}

// New order: the source list in its own order with the current entry in its place, and the
// added entries around it: those already played just before it, the rest just after it.
// A current entry that was itself added goes first, and the source list follows from its start.
void PlayQueue::restoreOrder()
{
    if (_current == kNone) {
        return;
    }
    QueueEntry current = std::move(_entries[_current]);
    std::vector<QueueEntry> played_added;
    std::vector<QueueEntry> upcoming_added;
    std::vector<QueueEntry> source;
    for (std::size_t index = 0; index < _entries.size(); ++index) {
        if (index == _current) {
            continue;
        }
        QueueEntry& entry = _entries[index];
        if (!entry.added()) {
            source.push_back(std::move(entry));
        } else if (index < _current) {
            played_added.push_back(std::move(entry));
        } else {
            upcoming_added.push_back(std::move(entry));
        }
    }
    std::sort(source.begin(), source.end(),
              [](const QueueEntry& a, const QueueEntry& b) { return a.source_index < b.source_index; });

    const auto insert_at = current.added()
                               ? source.begin()
                               : std::find_if(source.begin(), source.end(), [&current](const QueueEntry& entry) {
                                     return entry.source_index > current.source_index;
                                 });
    std::vector<QueueEntry> order;
    order.reserve(_entries.size());
    const auto append = [&order](auto first, auto last) {
        order.insert(order.end(), std::make_move_iterator(first), std::make_move_iterator(last));
    };
    append(source.begin(), insert_at);
    append(played_added.begin(), played_added.end());
    _current = order.size();
    order.push_back(std::move(current));
    append(upcoming_added.begin(), upcoming_added.end());
    append(insert_at, source.end());
    _entries = std::move(order);
}

std::size_t PlayQueue::advanceIndex(bool automatic) const noexcept
{
    if (_entries.empty()) {
        return kNone;
    }
    if (_current == kNone) {
        return 0;
    }
    if (automatic && _repeat == RepeatMode::One) {
        return _current;  // Same entry again.
    }
    if (_current + 1 < _entries.size()) {
        return _current + 1;
    }
    if (automatic && _repeat == RepeatMode::Off) {
        return kNone;  // Without Repeat, playback stops after the last track
    }
    return 0;
}

const QueueEntry* PlayQueue::advance(bool automatic)
{
    const std::size_t next = advanceIndex(automatic);
    if (next == kNone) {
        return nullptr;
    }
    _current = next;
    changed();
    return current();
}

const QueueEntry* PlayQueue::peekAdvance(bool automatic) const noexcept
{
    const std::size_t next = advanceIndex(automatic);
    return next == kNone ? nullptr : &_entries[next];
}

const QueueEntry* PlayQueue::retreat()
{
    if (_entries.empty()) {
        return nullptr;
    }
    _current = _current == kNone || _current == 0 ? _entries.size() - 1 : _current - 1;
    changed();
    return current();
}

bool PlayQueue::previousRestarts(std::int64_t position_ms) const noexcept
{
    if (!current()) {
        return false;
    }
    return position_ms >= kRestartAfterMs || (_current == 0 && _repeat == RepeatMode::Off);
}

const QueueEntry* PlayQueue::current() const noexcept
{
    return _current < _entries.size() ? &_entries[_current] : nullptr;
}

std::size_t PlayQueue::indexOf(std::uint64_t entry_id) const noexcept
{
    for (std::size_t index = 0; index < _entries.size(); ++index) {
        if (_entries[index].id == entry_id) {
            return index;
        }
    }
    return kNone;
}

bool PlayQueue::hasSource(const std::vector<Track>& tracks) const
{
    if (_source_ids.empty() || tracks.size() != _source_ids.size()) {
        return false;
    }
    for (std::size_t index = 0; index < tracks.size(); ++index) {
        if (tracks[index].id != _source_ids[index]) {
            return false;
        }
    }
    return true;
}

const QueueEntry* PlayQueue::sourceEntry(std::size_t source_index) const
{
    for (const QueueEntry& entry : _entries) {
        if (entry.source_index == source_index) {
            return &entry;
        }
    }
    return nullptr;
}

PlayQueue::State PlayQueue::state() const { return {_entries, _source_ids, _current, _shuffle, _repeat, _source_name}; }

void PlayQueue::restore(State state)
{
    _entries = std::move(state.entries);
    for (QueueEntry& entry : _entries) {
        entry.id = _next_id++;
    }
    _source_ids = std::move(state.source_ids);
    _current = state.current < _entries.size() ? state.current : (_entries.empty() ? kNone : 0);
    _shuffle = state.shuffle;
    _repeat = state.repeat;
    _source_name = std::move(state.source_name);
    changed();
}

const char* repeatModeName(RepeatMode repeat) noexcept
{
    switch (repeat) {
        case RepeatMode::Off:
            return "Repeat Off";
        case RepeatMode::All:
            return "Repeat All";
        case RepeatMode::One:
            return "Repeat One";
    }
    return "";
}

}  // namespace music
