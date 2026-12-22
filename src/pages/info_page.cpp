#include "pages/info_page.hpp"

#include "input/music_keys.hpp"

#include <utility>

namespace music {
namespace {

constexpr int kScrollStep = 28;

}  // namespace

InfoPage::InfoPage() : _view(_view_model)
{
    _keys.setEnabled([this] { return !_view_model.magicActive(); });
    _keys.bind(music_key::Up, Trigger::Repeat, "Scroll", [this] { _view.scrollBy(-kScrollStep); });
    _keys.bind(music_key::Down, Trigger::Repeat, "Scroll", [this] { _view.scrollBy(kScrollStep); });
    _keys.bind(music_key::Space, Trigger::Press, "", [this] { _view_model.onSpace(); });  // a secret

    _game_keys.setEnabled([this] { return _view_model.magicActive(); });
    _game_keys.bind(music_key::Left, Trigger::Press, "Move", [this] { _view_model.moveLeft(); });
    _game_keys.bind(music_key::Right, Trigger::Press, "Move", [this] { _view_model.moveRight(); });
    _game_keys.bind(music_key::Escape, Trigger::Tap, "Back to the info page", [this] { _view_model.leaveMagic(); });
}

void InfoPage::show(InfoPageContent content, ui::PageTheme theme)
{
    _view.setContent(std::move(content));
    _view.setTheme(theme);
}

void InfoPage::keyMaps(std::vector<const KeyMap*>& maps) const
{
    maps.push_back(&_game_keys);
    maps.push_back(&_keys);
}

void InfoPage::enter(lv_obj_t* screen)
{
    _view_model.onEnter();
    _view.onEnter(screen);
}

void InfoPage::leave()
{
    _view.onExit();
    _view_model.onExit();
}

void InfoPage::update(float delta_seconds)
{
    _view_model.update(delta_seconds);
    _view.update(delta_seconds);
}

void InfoPage::draw() { _view.draw(); }

}  // namespace music
