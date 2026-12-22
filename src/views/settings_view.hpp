#pragma once

#include "ui/widgets.hpp"
#include "view_models/settings_view_model.hpp"

#include <array>
#include <lvgl.h>

namespace music {

class SettingsView {
public:
    explicit SettingsView(SettingsViewModel& view_model);
    ~SettingsView();

    void onEnter(lv_obj_t* parent);
    void onExit();
    void refresh();

private:
    struct Band {
        lv_obj_t* highlight;
        lv_obj_t* track;
        lv_obj_t* fill;
        lv_obj_t* label;
    };
    struct Row {
        lv_obj_t* background;
        lv_obj_t* name;
        lv_obj_t* value;
    };

    SettingsViewModel& _view_model;
    lv_obj_t* _root = nullptr;
    ui::Tabs _tabs;
    lv_obj_t* _equalizer = nullptr;
    lv_obj_t* _eq_state = nullptr;
    lv_obj_t* _eq_warning = nullptr;
    lv_obj_t* _eq_detail = nullptr;
    std::array<Band, kEqColumnCount> _bands{};  // the preamp, then the 10 bands
    lv_obj_t* _rows_panel = nullptr;
    std::array<Row, 4> _rows{};  // the rows that fit; longer tabs scroll
    std::size_t _first_row = 0;  // the tab row shown in the first slot
    lv_obj_t* _scroll_track = nullptr;
    lv_obj_t* _scroll_thumb = nullptr;
    lv_obj_t* _note = nullptr;

    void createEqualizer();
    void createRows();
    void refreshEqualizer();
    void refreshRows();
};

}  // namespace music
