#pragma once

#include "pages/action_bar_keys.hpp"
#include "pages/app_context.hpp"
#include "pages/cover_theme.hpp"
#include "pages/page.hpp"
#include "view_models/queue_view_model.hpp"
#include "views/track_list_view.hpp"

namespace music {

// What plays next, in the track list's style, with buttons to edit it.
class QueuePage final : public Page {
public:
    explicit QueuePage(AppContext& app);

    std::string helpTitle() const override { return "Queue"; }
    void enter(lv_obj_t* screen) override;
    void leave() override;
    void update(float delta_seconds) override;
    void draw() override;
    void keyStateChanged(Key key, bool down) override;
    void keyMaps(std::vector<const KeyMap*>& maps) const override;

private:
    AppContext& _app;
    QueueViewModel _view_model;
    TrackListView _view;
    BarButtons _buttons;
    CoverTheme _theme;
    // Move: the picked-up song follows Up/Down until Enter or Esc puts it down.
    KeyMap _move_keys{"Moving a song"};
    std::uint64_t _moving = 0;

    void activateSelected();
    void showMenu();
    bool canClear() const;
    void confirmClear();
    void removeSelected();
    void updateTheme();
    void startMoving(std::uint64_t entry_id);
    void stopMoving();
};

}  // namespace music
