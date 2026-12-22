#include "core/help_overlay.hpp"

#include "input/music_keys.hpp"

#include <utility>

namespace music {
namespace {

constexpr int kScrollStep = 40;

}  // namespace

HelpOverlay::HelpOverlay(std::function<void()> close)
{
    _keys.bind('h', Trigger::Press, "", close);
    _keys.bind(music_key::Help, Trigger::Press, "", close);
    _keys.bind(music_key::Escape, Trigger::Tap, "", close);
    _keys.bind(music_key::Up, Trigger::Repeat, "", [this] { _view.scrollBy(-kScrollStep); });
    _keys.bind(music_key::Down, Trigger::Repeat, "", [this] { _view.scrollBy(kScrollStep); });
}

void HelpOverlay::show(HelpContent content, lv_obj_t* screen)
{
    if (_active) {
        return;
    }
    _view.setContent(std::move(content));
    _view.onEnter(screen);
    _active = true;
}

void HelpOverlay::hide()
{
    if (_active) {
        _view.onExit();
        _active = false;
    }
}

void HelpOverlay::update()
{
    if (_active) {
        _view.update();
    }
}

}  // namespace music
