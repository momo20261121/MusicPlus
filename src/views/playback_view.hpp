#pragma once

#include "rendering/cover_image_loader.hpp"
#include "ui/page_theme.hpp"
#include "view_models/playback_view_model.hpp"
#include "views/action_bar.hpp"
#include "views/view.hpp"

#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <string>

#include <lvgl.h>
#include <lvgl/lvgl_cpp/image.hpp>
#include <lvgl/lvgl_cpp/label.hpp>
#include <lvgl/lvgl_cpp/obj.hpp>

namespace music {

class PlaybackView final : public View {
public:
    explicit PlaybackView(PlaybackViewModel& view_model);
    ~PlaybackView() override;

    void setTheme(ui::PageTheme theme);
    void scrollLyricsBy(int offset);
    // The lyrics view uses the room the status bar leaves when it is hidden.
    void setStatusBarShown(bool shown);
    // The buttons over keys 4 to 8, while the page is shown.
    ActionBar* actionBar() { return _action_bar.get(); }
    void onEnter(lv_obj_t* parent) override;
    void onExit() override;
    void update(float delta_seconds) override;
    void draw() override;

private:
    class LyricsPanel;

    PlaybackViewModel& _view_model;
    ui::PageTheme _theme = ui::defaultPageTheme();
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Container> _root;
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Image> _cover;
    std::unique_ptr<LyricsPanel> _lyrics_panel;
    std::unique_ptr<ActionBar> _action_bar;
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Label> _track_title;
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Label> _track_artist;
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Label> _track_album;
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Label> _empty_title;
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Label> _empty_hint;
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Container> _progress_track;
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Container> _progress_fill;
    // The time played and the track's length, such as "0:05/0:48", at the bar's right end.
    std::unique_ptr<smooth_ui_toolkit::lvgl_cpp::Label> _time_label;
    rendering::CoverImage _cover_image;
    lv_image_dsc_t _cover_descriptor{};
    std::filesystem::path _shown_cover_path;
    std::int64_t _shown_track_id = 0;
    bool _shown_detailed = false;
    bool _shown_empty = false;
    bool _status_bar_shown = true;
    std::uint64_t _shown_lyrics_revision = 0;
    std::size_t _shown_lyric_index = std::numeric_limits<std::size_t>::max();
    int _shown_progress_width = -1;
    bool _shown_progress_visible = false;
    std::string _shown_time;
    std::string _shown_duration;
    int _progress_x = 0;
    int _progress_width = 0;

    void createUi(lv_obj_t* parent);
    void applyTheme();
    void refreshContent();
    void updateCover(const Track* track);
    void updateLyrics();
    void updateMetadata(const PlaybackSnapshot& playback);
    void updateProgress(const PlaybackSnapshot& playback);
    void placeProgress();
    void updateLayout();
    void updateEmpty();
};

}  // namespace music
