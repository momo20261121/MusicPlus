#pragma once

#include "core/music_types.hpp"
#include "input/key_map.hpp"
#include "models/app_settings.hpp"
#include "models/battery_saver_status.hpp"
#include "models/music_library_model.hpp"
#include "models/playback_model.hpp"
#include "models/sleep_timer.hpp"
#include "rendering/artwork_palette.hpp"
#include "ui/page_theme.hpp"
#include "views/info_page_view.hpp"

#include <functional>
#include <string>
#include <vector>

namespace music {

// What pages may ask of the app: shared models and navigation.
class AppContext {
public:
    virtual ~AppContext() = default;

    virtual MusicLibraryModel& library() = 0;
    virtual PlaybackModel& playback() = 0;
    virtual rendering::ArtworkPaletteCache& palettes() = 0;
    virtual const AppSettings& settings() const = 0;
    // Applies and saves new settings.
    virtual void changeSettings(const AppSettings& settings) = 0;

    virtual void openPage(PageId page) = 0;
    // Returns to an open copy of the page instead of stacking another one.
    virtual void openOrReturnTo(PageId page) = 0;
    virtual void closePage() = 0;
    virtual void openNowPlaying() = 0;
    // Returns to the track list if it is open, now showing `album`.
    virtual void openAlbum(const Album& album) = 0;
    // Go to Song: opens the track's album with the track selected.
    virtual void goToSong(const Track& track) = 0;
    // Go to Album: returns to Cover Flow with the track's album in the middle.
    virtual void goToAlbum(const Track& track) = 0;
    virtual void showInfo(InfoPageContent content, ui::PageTheme theme) = 0;
    // Everything that plays music goes through these three, so a queue with tracks is never
    // replaced without asking. A question's answer may come later, or never; `then` runs once
    // the music plays now, such as going to Now Playing.
    //
    // A song picked from `list`, the list named `source`. The song that's playing pauses or
    // resumes with `toggle_current`, and otherwise keeps playing. From the list the queue came
    // from, it plays from there. Otherwise it asks: play the song now, next, or last, or replace
    // the queue with `list` from the song.
    virtual void playSong(std::vector<Track> list, std::size_t index, std::string source, bool toggle_current,
                          std::function<void()> then = {}) = 0;
    // Play or Shuffle for a whole album or playlist. It asks: play the album now, next, or last
    // (shuffled once, for Shuffle), or replace the queue with it.
    virtual void playAlbum(std::vector<Track> tracks, std::string name, bool shuffle,
                           std::function<void()> then = {}) = 0;
    // All Music and Shuffle All, too big to insert: they replace the queue, after asking under `title`.
    virtual void playEverything(std::vector<Track> tracks, std::string source, bool shuffle, std::string title,
                                std::function<void()> then = {}) = 0;
    // A small menu over the page; disabled commands are left out.
    virtual void showMenu(std::string title, std::vector<Command> items, std::size_t selected = 0) = 0;
    // A short note near the bottom of the screen that fades by itself, such as "Added to the queue".
    virtual void showNote(const std::string& text) = 0;
    virtual void adjustVolume(int delta_percent) = 0;
    virtual const SleepTimer& sleepTimer() const = 0;
    // Starts a SleepTimer::kChoices choice afresh; 0 turns the timer off.
    virtual void setSleepTimer(std::size_t choice) = 0;
    // True while the screen is on and no menu or Help covers the page.
    virtual bool pageInFront() const = 0;
    virtual BatterySaverStatus batterySaverStatus() const = 0;
    // Whether the status bar shows over the page right now.
    virtual bool statusBarShown() const = 0;
    virtual void quit() = 0;
};

// Playing or paused, so Now Playing has something to show.
inline bool hasCurrentPlayback(const PlaybackSnapshot& playback)
{
    return playback.hasTrack() && (playback.state == PlaybackState::Playing || playback.state == PlaybackState::Paused);
}

}  // namespace music
