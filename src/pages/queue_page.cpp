#include "pages/queue_page.hpp"

#include "input/music_keys.hpp"
#include "pages/list_keys.hpp"

#include <utility>
#include <vector>

namespace music {

QueuePage::QueuePage(AppContext& app)
    : _app(app), _view_model(app.library(), app.playback()), _view(_view_model, TrackListView::Style::WithActionBar)
{
    bindListKeys(_keys, {"Select a track", [this](int offset, bool wrap) { _view_model.moveSelection(offset, wrap); },
                         "Play or pause", [this] { activateSelected(); }, [this] { showMenu(); },
                         [this] { return _view_model.selectedEntry() != nullptr; },
                         TrackListView::pageRows(TrackListView::Style::WithActionBar)});

    PlaybackModel& playback = _app.playback();
    const auto selected = [this] { return _view_model.selectedEntry() != nullptr; };
    _buttons = {{
        {{"Shuffle on or off", [&playback] { playback.toggleShuffle(); }},
         [&playback] { return shuffleIcon(playback.queue().shuffle()); }},
        {{"Repeat off, all, or one", [&playback] { playback.cycleRepeat(); }},
         [&playback] { return repeatIcon(playback.queue().repeat()); }},
        {{"Remove from the queue", [this] { removeSelected(); }}, [] { return "queue_remove.png"; }, {}, selected},
        {{"Clear the queue", [this] { confirmClear(); }},
         [] { return "queue_clear.png"; },
         {},
         [this] { return canClear(); }},
        // The view draws the playback bubble over key 8, as on the track list.
        {{"Now Playing", [this] { _app.openOrReturnTo(PageId::Playback); }}, [] { return std::string{}; }},
    }};
    bindActionBar(_keys, _buttons);

    _keys.setEnabled([this] { return _moving == 0; });
    _move_keys.setEnabled([this] { return _moving != 0; });
    const auto move = [this](int offset) {
        return [this, offset] { _app.playback().moveEntry(_moving, offset); };
    };
    _move_keys.bind(music_key::Up, Trigger::Repeat, "Move the song up or down", move(-1));
    _move_keys.bind(music_key::Down, Trigger::Repeat, "Move the song up or down", move(1));
    _move_keys.bind(music_key::Enter, Trigger::Tap, "Put it here", [this] { stopMoving(); });
    _move_keys.bind(music_key::Escape, Trigger::Tap, "Put it here", [this] { stopMoving(); });
}

void QueuePage::keyMaps(std::vector<const KeyMap*>& maps) const
{
    maps.push_back(&_move_keys);
    maps.push_back(&_keys);
}

void QueuePage::startMoving(std::uint64_t entry_id)
{
    _moving = entry_id;
    _view_model.setMoving(entry_id);
}

void QueuePage::stopMoving()
{
    _moving = 0;
    _view_model.setMoving(0);
}

void QueuePage::enter(lv_obj_t* screen)
{
    _view_model.onEnter();
    _theme.reset();
    updateTheme();
    _view.onEnter(screen);
    showActionBar(_view.actionBar(), _buttons);
}

void QueuePage::leave()
{
    stopMoving();
    _view.onExit();
    _view_model.onExit();
}

void QueuePage::update(float delta_seconds)
{
    _view_model.update(delta_seconds);
    updateTheme();
    _view.update(delta_seconds);
    showActionBar(_view.actionBar(), _buttons);
}

void QueuePage::draw() { _view.draw(); }

void QueuePage::keyStateChanged(Key key, bool down)
{
    if (key == music_key::Enter) {
        _view_model.setEnterPressed(down);  // the pressed-hand cursor
    }
}

void QueuePage::activateSelected()
{
    const QueueEntry* entry = _view_model.selectedEntry();
    if (!entry) {
        return;
    }
    PlaybackModel& playback = _app.playback();
    if (entry->id == _view_model.playingKey() && playback.snapshot().hasTrack()) {
        playback.toggleCurrent();
    } else {
        playback.playEntry(entry->id);
    }
}

void QueuePage::showMenu()
{
    const QueueEntry* entry = _view_model.selectedEntry();
    if (!entry) {
        return;
    }
    PlaybackModel& playback = _app.playback();
    const std::uint64_t id = entry->id;
    std::vector<Command> items;
    // The playing track is already where Play Next would put it.
    if (id != _view_model.playingKey()) {
        items.push_back({"Play Next", [&playback, id] { playback.moveEntryToNext(id); }, {}});
    }
    items.push_back({"Move", [this, id] { startMoving(id); }, {}});
    items.push_back({"Remove from the queue", [&playback, id] { playback.removeEntry(id); }, {}});
    items.push_back({"Go to Song", [this, track = entry->track] { _app.goToSong(track); }, {}});
    items.push_back({"Go to Album", [this, track = entry->track] { _app.goToAlbum(track); }, {}});
    _app.showMenu(displayTitle(entry->track), std::move(items));
}

bool QueuePage::canClear() const { return !_app.playback().queue().empty(); }

void QueuePage::confirmClear()
{
    PlaybackModel& playback = _app.playback();
    const PlayQueue& queue = playback.queue();
    std::vector<Command> items;
    // Only worth asking when something besides the playing track would go.
    if (queue.current() && queue.entries().size() > 1) {
        items.push_back({"Keep the playing track", [&playback] { playback.clearQueue(true); }, {}});
    }
    items.push_back({"Clear everything", [&playback] { playback.clearQueue(false); }, {}});
    _app.showMenu("Clear the queue?", std::move(items));
}

void QueuePage::removeSelected()
{
    if (const QueueEntry* entry = _view_model.selectedEntry()) {
        _app.playback().removeEntry(entry->id);
    }
}

void QueuePage::updateTheme()
{
    if (auto theme = _theme.update(_app.palettes(), _view_model.currentTrack())) {
        _view.setTheme(*theme);
    }
}

}  // namespace music
