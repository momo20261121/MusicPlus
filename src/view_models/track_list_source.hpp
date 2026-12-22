#pragma once

#include "models/playback_model.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace music {

// One row of a track list.
struct TrackRow {
    std::uint64_t key = 0;  // the row's identity; playingKey() names the playing row
    std::string number;
    std::string title;
    std::string detail;  // dimmer text after the title, such as the artist
    std::string duration;
    bool dimmed = false;  // such as queue entries that already played
};

// A row's number, such as "07".
inline std::string rowNumber(std::size_t number)
{
    return number < 10 ? "0" + std::to_string(number) : std::to_string(number);
}

// A button in the header, under the title, such as Play.
struct HeaderButton {
    enum class Icon : std::uint8_t { None, Play, Shuffle };
    Icon icon = Icon::None;
    std::string text;
};

// Everything a track list shows besides its selection.
struct TrackListContent {
    std::string id;  // the list's scroll position is remembered per id, such as an album id
    bool cover = true;  // without it, a shorter header with just the title and subtitle
    std::filesystem::path cover_path;
    std::string title;
    std::string subtitle;
    std::string footer;  // below the last row
    std::string empty_text;
    std::vector<TrackRow> rows;
    // With a cover: buttons under the subtitle, chosen with Left/Right while the header is selected.
    std::vector<HeaderButton> header_buttons;
};

// What TrackListView draws: a header with a cover, then tracks. An album's tracks and the
// play queue are both track lists.
class TrackListSource {
public:
    virtual ~TrackListSource() = default;

    // Changes whenever content() does.
    virtual std::uint64_t contentRevision() const = 0;
    virtual TrackListContent content() const = 0;
    // True when the header is a row above the tracks, at index -1.
    virtual bool headerSelectable() const = 0;
    virtual int selectedIndex() const = 0;
    // The selected header button while the header is selected, or -1.
    virtual int headerButton() const { return -1; }
    virtual bool enterPressed() const = 0;
    virtual std::uint64_t playingKey() const = 0;
    virtual PlaybackSnapshot playbackSnapshot() const = 0;
};

}  // namespace music
