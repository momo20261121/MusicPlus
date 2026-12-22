#include "view_models/search_view_model.hpp"

#include "core/text_fold.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace music {
namespace {

constexpr std::size_t kMaxQueryBytes = 192;

bool contains(const std::string& field, const std::string& query) { return field.find(query) != std::string::npos; }

}  // namespace

bool SearchViewModel::setSnapshot(std::shared_ptr<const LibrarySnapshot> snapshot)
{
    if (snapshot == _snapshot) {
        return false;
    }
    _snapshot = std::move(snapshot);
    _folded.clear();
    if (_snapshot) {
        _folded.reserve(_snapshot->tracks.size());
        for (const Track& track : _snapshot->tracks) {
            // A track without a title shows, and is found by, its file name.
            _folded.push_back({foldForSearch(displayTitle(track)),
                               foldForSearch(track.artist) + '\n' + foldForSearch(track.album_artist),
                               foldForSearch(track.album)});
        }
    }
    updateResults();
    _selection.update(_results.size(), resultIdAt());  // keeps the selected track
    return true;
}

void SearchViewModel::append(std::string_view text)
{
    if (!text.empty() && text.size() <= kMaxQueryBytes - _query.size()) {
        _query.append(text);
        updateResults();
        _selection.reset(_results.size(), resultIdAt());
    }
}

void SearchViewModel::backspace()
{
    if (_query.empty()) {
        return;
    }
    auto last = _query.size() - 1;
    while (last > 0 && (static_cast<unsigned char>(_query[last]) & 0xc0) == 0x80) {
        --last;
    }
    _query.erase(last);
    updateResults();
    _selection.reset(_results.size(), resultIdAt());
}

void SearchViewModel::cycleField()
{
    static constexpr std::array fields{Field::All, Field::Title, Field::Artist, Field::Album};
    _field = fields[(static_cast<std::size_t>(_field) + 1) % fields.size()];
    updateResults();
    _selection.reset(_results.size(), resultIdAt());
}

void SearchViewModel::moveSelection(int offset, bool wrap) { _selection.move(offset, resultIdAt(), wrap); }

ListSelection::IdAt SearchViewModel::resultIdAt() const
{
    return [this](std::size_t row) { return _snapshot->tracks[_results[row]].id; };
}

const std::string& SearchViewModel::query() const noexcept { return _query; }

const char* SearchViewModel::fieldName() const noexcept
{
    static constexpr std::array names{"All fields", "Title", "Artist", "Album"};
    return names[static_cast<std::size_t>(_field)];
}

std::size_t SearchViewModel::fieldIndex() const noexcept { return static_cast<std::size_t>(_field); }

std::size_t SearchViewModel::resultCount() const noexcept { return _results.size(); }

std::size_t SearchViewModel::selectedIndex() const noexcept { return _selection.onItem() ? _selection.item() : 0; }

const Track* SearchViewModel::resultAt(std::size_t index) const noexcept
{
    return index < _results.size() ? &_snapshot->tracks[_results[index]] : nullptr;
}

void SearchViewModel::updateResults()
{
    _results.clear();
    const auto first = _query.find_first_not_of(' ');
    if (!_snapshot || first == std::string::npos) {
        return;
    }
    const std::string query = foldForSearch(_query.substr(first, _query.find_last_not_of(' ') - first + 1));

    for (std::size_t i = 0; i < _folded.size(); ++i) {
        const FoldedTrack& track = _folded[i];
        const bool title = (_field == Field::All || _field == Field::Title) && contains(track.title, query);
        const bool artist = (_field == Field::All || _field == Field::Artist) && contains(track.artist, query);
        const bool album = (_field == Field::All || _field == Field::Album) && contains(track.album, query);
        if (title || artist || album) {
            _results.push_back(i);
        }
    }
}

}  // namespace music
