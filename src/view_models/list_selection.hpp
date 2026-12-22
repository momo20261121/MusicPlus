#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

namespace music {

// The selected row of a list whose items can change underneath it, such as a track list
// while the library rescans. Rows are items 0 to count-1, plus optional header rows above
// them at negative indices (the track list's album header is row -1).
class ListSelection {
public:
    using ItemId = std::int64_t;  // 0 means no item, such as a header row
    using IdAt = std::function<ItemId(std::size_t)>;

    explicit ListSelection(int header_rows = 0) : _first(-header_rows), _index(-header_rows) {}

    int index() const noexcept { return _index; }
    // The selected item, or nothing on a header row or in an empty list.
    bool onItem() const noexcept { return _index >= 0 && static_cast<std::size_t>(_index) < _count; }
    std::size_t item() const noexcept { return static_cast<std::size_t>(_index); }

    // Moves by `offset` rows, stopping at the first and last rows. With `wrap`, moving past
    // the last row selects the first, and moving before the first selects the last.
    void move(int offset, const IdAt& id_at, bool wrap = false);
    void select(int index, const IdAt& id_at);
    // Call after the items change. The same item stays selected while it is still listed;
    // otherwise the selection keeps its position, clamped to the new rows.
    void update(std::size_t count, const IdAt& id_at);
    // Call when the list is replaced, such as new search results: selects the first item.
    void reset(std::size_t count, const IdAt& id_at);

private:
    int _first;
    int _index;
    std::size_t _count = 0;
    ItemId _id = 0;

    int last() const noexcept { return static_cast<int>(_count) - 1; }
    void remember(const IdAt& id_at);
};

}  // namespace music
