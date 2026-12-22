#pragma once

#include "core/glide.hpp"
#include "hal/motion_sensor.hpp"
#include "pages/app_context.hpp"
#include "pages/page.hpp"
#include "view_models/cover_flow_view_model.hpp"
#include "views/cover_flow_view.hpp"

namespace music {

class CoverFlowPage final : public Page {
public:
    explicit CoverFlowPage(AppContext& app);

    CoverFlowViewModel& viewModel() noexcept { return _view_model; }

    std::string helpTitle() const override { return "Cover Flow"; }
    void enter(lv_obj_t* screen) override;
    void leave() override;
    void update(float delta_seconds) override;
    void draw() override;
    void keyStateChanged(Key key, bool down) override;

private:
    AppContext& _app;
    CoverFlowViewModel _view_model;
    CoverFlowView _view;
    // Shuffle All waits for the library scan to finish.
    bool _shuffle_all_requested = false;
    MotionSensor _motion;
    bool _sensing = false;
    std::uint32_t _seen_shakes = 0;
    TiltGesture _tilt;
    bool _key_slide = false;  // the current or last slide came from a held arrow, not a tilt
    int _held_direction = 0;  // -1 or 1 while a held arrow slides the covers
    std::uint32_t _held_since = 0;

    void openSelectedCard();
    // The selected album's tracks in play order; empty for Shuffle All, Now Playing, and the guides.
    std::vector<Track> selectedTracks() const;
    bool albumSelected() const;
    void showAlbumMenu();
    void startShuffleAll();
    void jumpToRandomCover();
    void updateGlide();
};

}  // namespace music
