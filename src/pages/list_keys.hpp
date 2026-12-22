#pragma once

#include "input/key_map.hpp"

#include <functional>
#include <string>

namespace music {

// The keys every list shares, so lists behave alike: Up/Down wrap around from one end to the
// other on a fresh press, held arrows repeat and stop at the ends, and Enter acts on release so a
// long press can open the row's menu instead.
struct ListKeys {
    std::string select_label;  // such as "Select a track"
    // Moves the selection by `offset` rows; with `wrap`, past one end to the other.
    std::function<void(int offset, bool wrap)> move;
    std::string activate_label;  // such as "Play the selected track"
    std::function<void()> activate;
    // Optional: a long press on Enter opens the selected row's menu instead.
    std::function<void()> menu = {};
    std::function<bool()> menu_enabled = {};
    // Optional: Left/Right move a page of this many rows, stopping at the ends.
    int page_rows = 0;
    // Optional: Left/Right go here first, such as to choose a button on a header row. Returning
    // true means it used the key, so the list doesn't page.
    std::function<bool(int direction)> sideways = {};
};

void bindListKeys(KeyMap& keys, ListKeys list);

}  // namespace music
