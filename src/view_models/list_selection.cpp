#include "view_models/list_selection.hpp"

#include <algorithm>

namespace music {

void ListSelection::remember(const IdAt& id_at) { _id = onItem() && id_at ? id_at(item()) : 0; }

void ListSelection::move(int offset, const IdAt& id_at, bool wrap)
{
    int target = _index + offset;
    if (wrap && last() >= _first) {
        if (target > last()) {
            target = _first;
        } else if (target < _first) {
            target = last();
        }
    }
    select(target, id_at);
}

void ListSelection::select(int index, const IdAt& id_at)
{
    _index = std::clamp(index, _first, std::max(_first, last()));
    remember(id_at);
}

void ListSelection::update(std::size_t count, const IdAt& id_at)
{
    _count = count;
    if (_id != 0 && id_at) {
        for (std::size_t row = 0; row < count; ++row) {
            if (id_at(row) == _id) {
                _index = static_cast<int>(row);
                return;
            }
        }
    }
    select(_index, id_at);
}

void ListSelection::reset(std::size_t count, const IdAt& id_at)
{
    _count = count;
    select(0, id_at);
}

}  // namespace music
