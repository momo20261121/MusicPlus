#pragma once

#include "input/responder.hpp"
#include "views/menu_view.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace music {

// A modal list of commands, such as a track's long-press menu or a question with its
// answers. Enter runs the selected command and Esc closes the menu.
class MenuOverlay final : public Responder {
public:
    MenuOverlay();

    bool active() const noexcept { return !_items.empty(); }
    // Commands that are disabled now are left out. Showing a menu replaces any open one.
    // Opens on item `selected`, counted among the items that are shown.
    void show(std::string title, std::vector<Command> items, lv_obj_t* layer, std::size_t selected = 0);
    void hide();

    void keyMaps(std::vector<const KeyMap*>& maps) const override { maps.push_back(&_keys); }
    bool modal() const override { return true; }

private:
    MenuView _view;
    KeyMap _keys;
    std::vector<Command> _items;
    std::size_t _selected = 0;

    void move(int direction, bool wrap);
    void activate();
};

}  // namespace music
