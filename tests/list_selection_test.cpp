#include "view_models/list_selection.hpp"

#include <cstdlib>
#include <iostream>
#include <vector>

namespace {

void require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

}  // namespace

int main()
{
    std::vector<music::ListSelection::ItemId> ids{10, 20, 30};
    const auto id_at = [&ids](std::size_t row) { return ids[row]; };

    music::ListSelection list;
    list.update(ids.size(), id_at);
    require(list.index() == 0 && list.onItem(), "a new list did not select its first row");
    list.move(5, id_at);
    require(list.index() == 2, "moving past the end did not stop at the last row");
    list.move(-9, id_at);
    require(list.index() == 0, "moving past the start did not stop at the first row");

    list.select(1, id_at);
    ids = {5, 10, 20, 30};
    list.update(ids.size(), id_at);
    require(list.index() == 2 && ids[list.item()] == 20, "the selected item was lost when rows were inserted");
    ids = {5, 30};
    list.update(ids.size(), id_at);
    require(list.index() == 1, "a removed item did not leave the selection at its clamped position");
    ids.clear();
    list.update(0, id_at);
    require(!list.onItem(), "an empty list still reported an item");

    music::ListSelection with_header(1);
    ids = {10, 20};
    with_header.update(ids.size(), id_at);
    require(with_header.index() == -1 && !with_header.onItem(), "a list with a header did not start on it");
    with_header.move(1, id_at);
    require(with_header.index() == 0 && with_header.onItem(), "moving down from the header did not reach item 0");
    with_header.move(-3, id_at);
    require(with_header.index() == -1, "moving up did not stop at the header");

    music::ListSelection results;
    ids = {1, 2, 3};
    results.reset(ids.size(), id_at);
    results.move(1, id_at);
    require(results.index() == 1, "a reset list did not learn its new row count");

    music::ListSelection wrapping;
    ids = {1, 2, 3};
    wrapping.update(ids.size(), id_at);
    wrapping.move(-1, id_at, true);
    require(wrapping.index() == 2, "moving up from the first row with wrap did not select the last");
    wrapping.move(1, id_at, true);
    require(wrapping.index() == 0, "moving down from the last row with wrap did not select the first");
    wrapping.move(1, id_at, true);
    require(wrapping.index() == 1, "a wrapping move in the middle did not move by one");
    wrapping.move(-5, id_at);
    require(wrapping.index() == 0, "a page move without wrap did not stop at the first row");

    music::ListSelection header_wrap(1);
    header_wrap.update(ids.size(), id_at);
    header_wrap.move(-1, id_at, true);
    require(header_wrap.index() == 2, "moving up from the header with wrap did not select the last row");
    header_wrap.move(1, id_at, true);
    require(header_wrap.index() == -1, "moving down from the last row with wrap did not select the header");

    std::cout << "list selection tests passed\n";
    return 0;
}
