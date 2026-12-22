#pragma once

#include "view_models/search_view_model.hpp"

#include <array>
#include <lvgl.h>

namespace music {

class SearchView {
public:
    explicit SearchView(SearchViewModel& view_model);
    ~SearchView();

    void onEnter(lv_obj_t* parent);
    void onExit();
    void refresh();

private:
    struct Row {
        lv_obj_t* background;
        lv_obj_t* title;
        lv_obj_t* detail;
    };

    SearchViewModel& _view_model;
    lv_obj_t* _root = nullptr;
    lv_obj_t* _box = nullptr;
    lv_obj_t* _query = nullptr;
    lv_obj_t* _field_group = nullptr;
    lv_obj_t* _count = nullptr;
    lv_obj_t* _status = nullptr;
    std::array<Row, 3> _rows{};
    std::size_t _top = 0;
    std::size_t _shown_field = 0;

    void refreshField();
};

}  // namespace music
