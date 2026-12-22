#include "pages/search_page.hpp"

#include "input/music_keys.hpp"
#include "pages/list_keys.hpp"
#include "pages/track_actions.hpp"

#include <vector>

namespace music {

SearchPage::SearchPage(AppContext& app) : _app(app), _view(_view_model)
{
    _keys.bind(music_key::Tab, Trigger::Press, "Change the search field", [this] {
        _view_model.cycleField();
        _view.refresh();
    });
    _keys.bind(music_key::Backspace, Trigger::Repeat, "Delete a character", [this] {
        _view_model.backspace();
        _view.refresh();
    });
    const auto selected = [this] { return _view_model.resultAt(_view_model.selectedIndex()); };
    bindListKeys(_keys, {"Select a result", [this](int offset, bool wrap) { moveSelection(offset, wrap); },
                         "Play the selected track", [this] { playSelected(); },
                         [this, selected] {
                             if (const Track* track = selected()) {
                                 _app.showMenu(displayTitle(*track), trackActions(_app, *track, true));
                             }
                         },
                         [selected] { return selected() != nullptr; }});
#if !MUSIC_USE_SDL
    // The device has no arrow keys; Shift with the F and X arrow letters moves through results.
    _keys.bind('F', Trigger::Press, "Select a result", [this] { moveSelection(-1, true); });
    _keys.bind('F', Trigger::Repeat, "Select a result", [this] { moveSelection(-1, false); });
    _keys.bind('X', Trigger::Press, "Select a result", [this] { moveSelection(1, true); });
    _keys.bind('X', Trigger::Repeat, "Select a result", [this] { moveSelection(1, false); });
#endif
    // Search has no Help, so Fn+H does nothing here.
    _keys.bind(music_key::Help, Trigger::Press, "", [] {});
}

void SearchPage::insertText(std::string_view text)
{
    _view_model.append(text);
    _view.refresh();
}

void SearchPage::enter(lv_obj_t* screen)
{
    _view_model.setSnapshot(_app.library().snapshot());
    _view.onEnter(screen);
}

void SearchPage::leave() { _view.onExit(); }

void SearchPage::update(float delta_seconds)
{
    (void)delta_seconds;
    if (_view_model.setSnapshot(_app.library().snapshot())) {
        _view.refresh();
    }
}

void SearchPage::moveSelection(int offset, bool wrap)
{
    _view_model.moveSelection(offset, wrap);
    _view.refresh();
}

void SearchPage::playSelected()
{
    const Track* selected = _view_model.resultAt(_view_model.selectedIndex());
    if (!selected) {
        return;
    }
    std::vector<Track> tracks;
    tracks.reserve(_view_model.resultCount());
    for (std::size_t i = 0; i < _view_model.resultCount(); ++i) {
        tracks.push_back(*_view_model.resultAt(i));
    }
    _app.playSong(std::move(tracks), _view_model.selectedIndex(), "Search results", false,
                  [this] { _app.openNowPlaying(); });
}

}  // namespace music
