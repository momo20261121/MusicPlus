#include "view_models/cover_flow_view_model.hpp"

#include "assets/runtime_assets.hpp"
#include "models/album_sort.hpp"
#include "models/play_history.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace music {
namespace {

constexpr float kSpringStiffness = 145.0f;
constexpr float kSpringDamping = 20.0f;
// A random cover arrives after spinning past this many covers.
constexpr int kRandomSpinCards = 6;
// The most speed a glide carries into settling, in cards per second.
constexpr float kSettleSpeed = 4.0f;
// A slow frame still moves the covers as far as the time it took, up to this long; a longer
// gap is a stall, such as loading covers. The spring settles in steps no longer than kSpringStep,
// so it stays stable however long the frame.
constexpr float kLongestFrame = 0.1f;
constexpr float kSpringStep = 1.0f / 60.0f;

int wrapIndex(int index, int count)
{
    const int remainder = index % count;
    return remainder < 0 ? remainder + count : remainder;
}

}  // namespace

CoverFlowViewModel::CoverFlowViewModel(MusicLibraryModel& library)
    : _library(library), _snapshot(std::make_shared<LibrarySnapshot>())
{
    _now_playing.id = "now-playing";
    _now_playing.title = "Now Playing";
    _now_playing.cover_path = assetPath("covers/now-playing.png");
    refreshSnapshot();
}

void CoverFlowViewModel::setAlbumOrder(AlbumSort sort, bool descending, const PlayHistory* history)
{
    if (sort == _sort && descending == _descending && history == _history) {
        return;
    }
    _sort = sort;
    _descending = descending;
    _history = history;
    _order_dirty = true;
}

void CoverFlowViewModel::setShown(BrowseShow show)
{
    if (show != _show) {
        _show = show;
        _order_dirty = true;
    }
}

void CoverFlowViewModel::onEnter() { refreshSnapshot(); }

void CoverFlowViewModel::browse(int offset) { selectRelative(offset); }

void CoverFlowViewModel::setGlideSpeed(float cards_per_second, bool settle_forward)
{
    if (cards_per_second != 0.0f && _glide_speed == 0.0f) {
        _glide_offset = _animated_position - static_cast<float>(_selected_index);  // start where the covers are
    } else if (cards_per_second == 0.0f && _glide_speed != 0.0f) {
        if (settle_forward) {
            // Settle forward, on the next card in the direction of travel, without bouncing back.
            if (_glide_speed > 0.0f && _glide_offset > 0.0f) {
                selectRelative(1);
            } else if (_glide_speed < 0.0f && _glide_offset < 0.0f) {
                selectRelative(-1);
            }
            _selection_velocity = std::clamp(_selection_velocity, -kSettleSpeed, kSettleSpeed);
        } else {
            // Settle on the card nearest the center, which is the selection while gliding.
            _selection_velocity = 0.0f;
        }
        _glide_offset = 0.0f;
    }
    _glide_speed = cards_per_second;
}

bool CoverFlowViewModel::selectRandomCover(std::uint32_t random)
{
    std::vector<int> candidates;
    for (int index = 0; index < coverCount(); ++index) {
        const Album& album = coverAt(index);
        if (index != _selected_index && !(_now_playing_available && index == 0) && !album.shuffle_all &&
            !album.all_music && album.guide_topic == GuideTopic::None) {
            candidates.push_back(index);
        }
    }
    if (candidates.empty()) {
        return false;
    }
    _glide_speed = 0.0f;
    _glide_offset = 0.0f;
    _selected_index = candidates[random % candidates.size()];
    _animated_position = static_cast<float>(_selected_index - kRandomSpinCards);
    _selection_velocity = 0.0f;
    return true;
}

void CoverFlowViewModel::setNowPlayingTitle(const std::string& title)
{
    if (title != _now_playing.artist) {
        _now_playing.artist = title;
    }
}

void CoverFlowViewModel::setNowPlayingAvailable(bool available) noexcept
{
    if (available == _now_playing_available) {
        return;
    }
    _now_playing_available = available;
    if (!centerSelected()) {
        _selected_index += available ? 1 : -1;
    }
    _animated_position = static_cast<float>(_selected_index);
    _selection_velocity = 0.0f;
}

void CoverFlowViewModel::focusCenter() noexcept
{
    _selected_index = 0;
    _animated_position = 0.0f;
    _selection_velocity = 0.0f;
}

bool CoverFlowViewModel::focusAlbum(const std::string& album_id)
{
    refreshSnapshot();
    if (!_snapshot || album_id.empty()) {
        return false;
    }
    const auto& albums = _snapshot->albums;
    const auto found =
        std::find_if(albums.begin(), albums.end(), [&album_id](const Album& album) { return album.id == album_id; });
    if (found == albums.end()) {
        return false;
    }
    _glide_speed = 0.0f;
    _glide_offset = 0.0f;
    _selected_index = static_cast<int>(std::distance(albums.begin(), found)) + _now_playing_available;
    _animated_position = static_cast<float>(_selected_index);
    _selection_velocity = 0.0f;
    return true;
}

bool CoverFlowViewModel::centerSelected() const noexcept { return _selected_index == 0; }

bool CoverFlowViewModel::nowPlayingSelected() const noexcept
{
    return _now_playing_available && centerSelected();
}

void CoverFlowViewModel::update(float delta_seconds)
{
    refreshSnapshot();

    const float elapsed = std::clamp(delta_seconds, 0.0f, kLongestFrame);
    if (_glide_speed != 0.0f && coverCount() > 1) {
        // The covers follow the glide exactly; the selection is the card nearest the center.
        _glide_offset += _glide_speed * elapsed;
        while (_glide_offset >= 0.5f) {
            selectRelative(1);
            _glide_offset -= 1.0f;
        }
        while (_glide_offset < -0.5f) {
            selectRelative(-1);
            _glide_offset += 1.0f;
        }
        _animated_position = static_cast<float>(_selected_index) + _glide_offset;
        _selection_velocity = _glide_speed;
        return;
    }
    _glide_offset = 0.0f;

    const float target = static_cast<float>(_selected_index);
    for (float left = elapsed; left > 0.0f; left -= kSpringStep) {
        const float dt = std::min(left, kSpringStep);
        const float acceleration =
            (target - _animated_position) * kSpringStiffness - _selection_velocity * kSpringDamping;
        _selection_velocity += acceleration * dt;
        _animated_position += _selection_velocity * dt;
    }

    const float displacement = target - _animated_position;
    if (std::abs(displacement) < 0.0005f && std::abs(_selection_velocity) < 0.002f) {
        _animated_position = target;
        _selection_velocity = 0.0f;
    }
}

std::shared_ptr<const LibrarySnapshot> CoverFlowViewModel::snapshot() const { return _snapshot; }

ScanState CoverFlowViewModel::scanState() const { return _library.scanState(); }

int CoverFlowViewModel::coverCount() const noexcept
{
    return static_cast<int>(_snapshot->albums.size()) + _now_playing_available;
}

float CoverFlowViewModel::animatedPosition() const noexcept { return _animated_position; }

const Album& CoverFlowViewModel::coverAt(int index) const noexcept
{
    const int wrapped = wrapIndex(index, coverCount());
    if (_now_playing_available && wrapped == 0) {
        return _now_playing;
    }
    return _snapshot->albums[static_cast<std::size_t>(wrapped - _now_playing_available)];
}

const Album& CoverFlowViewModel::selectedCover() const noexcept { return coverAt(_selected_index); }

void CoverFlowViewModel::refreshSnapshot()
{
    auto source = _library.snapshot();
    const std::uint64_t history_revision =
        _sort == AlbumSort::RecentlyPlayed && _history ? _history->revision() : 0;
    if (!source || (source == _source && !_order_dirty && history_revision == _sorted_history_revision)) {
        return;
    }
    auto sorted = std::make_shared<LibrarySnapshot>();
    sorted->albums = source->albums;
    sortAlbums(sorted->albums, _sort, _descending, _history);
    auto& albums = sorted->albums;
    albums.erase(std::remove_if(albums.begin(), albums.end(),
                                [this](const Album& album) {
                                    const bool plain = !album.playlist && !album.shuffle_all && !album.all_music &&
                                                       album.guide_topic == GuideTopic::None;
                                    return (_show == BrowseShow::Albums && album.playlist) ||
                                           (_show == BrowseShow::Playlists && plain);
                                }),
                 albums.end());
    sorted->revision = ++_revision;
    _source = std::move(source);
    _order_dirty = false;
    _sorted_history_revision = history_revision;
    std::shared_ptr<const LibrarySnapshot> next = std::move(sorted);

    const int last = static_cast<int>(next->albums.size()) + _now_playing_available - 1;
    int next_index = std::min(_selected_index, last);
    if (!centerSelected()) {
        const auto& id = selectedCover().id;
        const auto selected = std::find_if(next->albums.begin(), next->albums.end(),
                                           [&id](const Album& album) { return album.id == id; });
        if (selected != next->albums.end()) {
            next_index = static_cast<int>(std::distance(next->albums.begin(), selected)) + _now_playing_available;
        }
    }
    _snapshot = std::move(next);
    if (next_index != _selected_index) {
        _selected_index = next_index;
        _animated_position = static_cast<float>(next_index);
        _selection_velocity = 0.0f;
    }
}

void CoverFlowViewModel::selectRelative(int offset)
{
    const int count = coverCount();
    if (count < 2) {
        return;
    }

    const int next = _selected_index + offset;
    _selected_index = wrapIndex(next, count);
    // Shift both coordinates by one turn at the seam so the spring still moves one card.
    _animated_position += static_cast<float>(_selected_index - next);
}

}  // namespace music
