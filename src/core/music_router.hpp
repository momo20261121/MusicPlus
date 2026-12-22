#pragma once

#include "core/music_types.hpp"

#include <algorithm>
#include <vector>

namespace music {

class MusicRouter {
public:
    PageId page() const noexcept;
    void open(PageId page);
    void close() noexcept;
    bool contains(PageId page) const noexcept;
    // How many copies of the page are open, such as track lists stacked by Go to Song.
    std::size_t count(PageId page) const noexcept;
    // Closes pages above the topmost copy of page. Returns false when page is not open.
    bool closeTo(PageId page) noexcept;
    void reset() noexcept;

private:
    std::vector<PageId> _pages{PageId::CoverFlow};
};

}  // namespace music
