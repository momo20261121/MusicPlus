#pragma once

#include "pages/action_bar_keys.hpp"
#include "pages/app_context.hpp"
#include "pages/cover_theme.hpp"
#include "pages/page.hpp"
#include "view_models/playback_view_model.hpp"
#include "views/playback_view.hpp"

namespace music {

class PlaybackPage final : public Page {
public:
    explicit PlaybackPage(AppContext& app);

    std::string helpTitle() const override { return "Now Playing"; }
    void enter(lv_obj_t* screen) override;
    void leave() override;
    void update(float delta_seconds) override;
    void draw() override;
    void keyStateChanged(Key key, bool down) override;
    // True while the lyrics fill the page.
    bool lyricsVisible() const;

private:
    AppContext& _app;
    PlaybackViewModel _view_model;
    PlaybackView _view;
    BarButtons _buttons;
    CoverTheme _theme;

    int _seek_direction = 0;  // -1 rewinding, 1 fast-forwarding, 0 not seeking
    std::uint32_t _seek_started_at = 0;
    float _seek_pending_ms = 0.0f;

    void startSeeking(int direction);
    void updateSeeking(float delta_seconds);
    void updateTheme();
};

}  // namespace music
