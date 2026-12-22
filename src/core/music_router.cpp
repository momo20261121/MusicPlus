#include "core/music_router.hpp"

namespace music {

PageId MusicRouter::page() const noexcept { return _pages.back(); }

void MusicRouter::open(PageId page) { _pages.push_back(page); }

void MusicRouter::close() noexcept
{
    if (_pages.size() > 1) {
        _pages.pop_back();
    }
}

bool MusicRouter::contains(PageId page) const noexcept
{
    return std::find(_pages.begin(), _pages.end(), page) != _pages.end();
}

std::size_t MusicRouter::count(PageId page) const noexcept
{
    return static_cast<std::size_t>(std::count(_pages.begin(), _pages.end(), page));
}

bool MusicRouter::closeTo(PageId page) noexcept
{
    if (!contains(page)) {
        return false;
    }
    while (_pages.back() != page) {
        _pages.pop_back();
    }
    return true;
}

void MusicRouter::reset() noexcept { _pages.resize(1); }

}  // namespace music
