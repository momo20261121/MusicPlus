#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include <lvgl.h>

namespace music {

// A small card of choices over a dimmed screen, such as a track's long-press menu. Up to four
// rows show; longer menus scroll with the selection.
class MenuView {
public:
    ~MenuView();

    void show(lv_obj_t* parent, const std::string& title, const std::vector<std::string>& items,
              std::size_t selected = 0);
    void hide();
    void select(std::size_t index);

private:
    struct Row {
        lv_obj_t* background = nullptr;
        lv_obj_t* label = nullptr;
    };

    lv_obj_t* _scrim = nullptr;
    std::vector<Row> _rows;  // the visible slots
    std::vector<std::string> _items;
    std::size_t _first = 0;  // the item in the first slot
    lv_obj_t* _scroll_thumb = nullptr;
    int _scroll_track_top = 0;
    int _scroll_track_height = 0;
};

}  // namespace music
