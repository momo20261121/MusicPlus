#pragma once

#include "pages/page.hpp"
#include "view_models/info_page_view_model.hpp"
#include "views/info_page_view.hpp"

namespace music {

// A scrolling text page: album info and the setup guides. Hides a mini game.
class InfoPage final : public Page {
public:
    InfoPage();

    void show(InfoPageContent content, ui::PageTheme theme);

    std::string helpTitle() const override { return _view_model.magicActive() ? "Mini Game" : "Info"; }
    void keyMaps(std::vector<const KeyMap*>& maps) const override;
    void enter(lv_obj_t* screen) override;
    void leave() override;
    void update(float delta_seconds) override;
    void draw() override;

private:
    InfoPageViewModel _view_model;
    InfoPageView _view;
    KeyMap _game_keys;
};

}  // namespace music
