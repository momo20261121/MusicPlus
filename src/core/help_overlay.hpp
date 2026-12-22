#pragma once

#include "core/help_content.hpp"
#include "input/responder.hpp"
#include "views/help_view.hpp"

#include <functional>

namespace music {

// The shortcut sheet over the current page. Modal: only media and volume keys reach below.
class HelpOverlay final : public Responder {
public:
    explicit HelpOverlay(std::function<void()> close);

    bool active() const noexcept { return _active; }
    void show(HelpContent content, lv_obj_t* screen);
    void hide();
    void update();

    void keyMaps(std::vector<const KeyMap*>& maps) const override { maps.push_back(&_keys); }
    bool modal() const override { return true; }

private:
    HelpView _view;
    KeyMap _keys;
    bool _active = false;
};

}  // namespace music
