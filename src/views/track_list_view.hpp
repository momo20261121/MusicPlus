#pragma once

#include "rendering/cover_image_loader.hpp"
#include "ui/page_theme.hpp"
#include "view_models/track_list_source.hpp"
#include "views/action_bar.hpp"
#include "views/view.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <string>

#include <lvgl.h>
#include <lvgl/lvgl_cpp/image.hpp>
#include <lvgl/lvgl_cpp/label.hpp>
#include <lvgl/lvgl_cpp/obj.hpp>

namespace music {

// A cover, title, and subtitle over a list of tracks, as the original app shows an album.
// The queue looks the same, with an action bar.
class TrackListView final : public View {
public:
    // Plain for browsing; the queue adds buttons over keys 4 to 7 and the playback bars on 8.
    enum class Style : std::uint8_t { Plain, WithActionBar };

    TrackListView(TrackListSource& source, Style style);
    // How many rows fit on screen below the header, the distance Left/Right page by.
    static int pageRows(Style style);
    ~TrackListView() override;

    void setTheme(ui::PageTheme theme);
    // The buttons over keys 4 to 8, while shown with Style::WithActionBar.
    ActionBar* actionBar() { return _action_bar.get(); }
    void onEnter(lv_obj_t* parent) override;
    void onExit() override;
    void update(float delta_seconds) override;
    void draw() override;

private:
    class TrackMenu;

    TrackListSource& _source;
    Style _style;
    lv_obj_t* _parent = nullptr;
    ui::PageTheme _theme = ui::defaultPageTheme();
    std::unique_ptr<TrackMenu> _menu;
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Container> _root;
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Container> _header;
    lv_obj_t* _top_fade = nullptr;  // owned by _root
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Image> _cover;
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Label> _title;
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Label> _subtitle;
    // Play, Shuffle, and Info under an album's title.
    struct HeaderButtonWidgets {
        std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Container> pill;
        std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Label> icon;
        std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Label> text;
    };
    std::vector<HeaderButtonWidgets> _header_buttons;
    int _shown_header_button = -2;  // forces the first styling
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Label> _footer;
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Image> _cursor;
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Container> _playback_bubble;
    std::array<std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Container>, 6> _spectrum_bars;
    std::array<int, 6> _shown_bar_heights{};  // so steady bars aren't resized every frame
    std::unique_ptr<ActionBar> _action_bar;
    rendering::CoverImage _cover_image;
    lv_image_dsc_t _cover_descriptor{};
    std::string _cursor_hover_path;
    std::string _cursor_pressed_path;
    std::string _shown_id;
    std::string _saved_id;
    float _saved_scroll_y = 0.0f;
    std::uint64_t _shown_revision = 0;
    std::size_t _row_count = 0;
    bool _cursor_pressed = false;

    void createUi(lv_obj_t* parent);
    void rebuildContent();
    void updateHeaderPosition();
    void updateCursor();
    void updatePlayback();
    void buildHeaderButtons(const std::vector<HeaderButton>& buttons);
    void updateHeaderButtons();
};

}  // namespace music
