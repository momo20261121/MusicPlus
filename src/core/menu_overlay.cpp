#include "core/menu_overlay.hpp"

#include "input/music_keys.hpp"

#include <algorithm>
#include <utility>

namespace music {

MenuOverlay::MenuOverlay()
{
    // Like every list: a fresh press wraps around, and a held key stops at the ends.
    _keys.bind(music_key::Up, Trigger::Press, "", [this] { move(-1, true); });
    _keys.bind(music_key::Up, Trigger::Repeat, "", [this] { move(-1, false); });
    _keys.bind(music_key::Down, Trigger::Press, "", [this] { move(1, true); });
    _keys.bind(music_key::Down, Trigger::Repeat, "", [this] { move(1, false); });
    _keys.bind(music_key::Enter, Trigger::Tap, "", [this] { activate(); });
    _keys.bind(music_key::Escape, Trigger::Tap, "", [this] { hide(); });
}

void MenuOverlay::show(std::string title, std::vector<Command> items, lv_obj_t* layer, std::size_t selected)
{
    items.erase(std::remove_if(items.begin(), items.end(),
                               [](const Command& item) { return !item.run || (item.enabled && !item.enabled()); }),
                items.end());
    if (items.empty()) {
        hide();
        return;
    }
    _items = std::move(items);
    _selected = std::min(selected, _items.size() - 1);
    std::vector<std::string> labels;
    labels.reserve(_items.size());
    for (const Command& item : _items) {
        labels.push_back(item.label);
    }
    _view.show(layer, title, labels, _selected);
}

void MenuOverlay::hide()
{
    _view.hide();
    _items.clear();
}

void MenuOverlay::move(int direction, bool wrap)
{
    const int last = static_cast<int>(_items.size()) - 1;
    int target = static_cast<int>(_selected) + direction;
    if (wrap) {
        target = target > last ? 0 : target < 0 ? last : target;
    }
    _selected = static_cast<std::size_t>(std::clamp(target, 0, std::max(last, 0)));
    _view.select(_selected);
}

void MenuOverlay::activate()
{
    if (_selected >= _items.size()) {
        return;
    }
    // Close first: the command may open another menu or page.
    const std::function<void()> run = std::move(_items[_selected].run);
    hide();
    run();
}

}  // namespace music
