#pragma once

#include "core/help_content.hpp"

#include <cstdint>

#include <lvgl.h>

namespace music {

// Full-screen shortcut sheet: a fixed title, then keycaps and actions in two aligned columns.
class HelpView {
public:
    ~HelpView();

    void setContent(HelpContent content);
    void onEnter(lv_obj_t* parent);
    void onExit();
    void update();
    void scrollBy(int offset);

private:
    HelpContent _content;
    lv_obj_t* _root = nullptr;
    lv_obj_t* _viewport = nullptr;
    lv_obj_t* _top_fade = nullptr;
    lv_obj_t* _bottom_fade = nullptr;
    lv_obj_t* _scroll_track = nullptr;
    lv_obj_t* _scroll_thumb = nullptr;
    std::int32_t _last_scroll_top = -1;
    std::int32_t _last_scroll_bottom = -1;

    void buildRows();
    void refreshScrollbar();
};

}  // namespace music
