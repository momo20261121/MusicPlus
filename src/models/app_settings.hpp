#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace music {

constexpr std::size_t kEqBandCount = 10;
constexpr int kEqMinGainDb = -12;
constexpr int kEqMaxGainDb = 12;
// The preamp uses the same range as the bands.
constexpr int kEqMinPreampDb = -12;
constexpr int kEqMaxPreampDb = 12;
// The automatic preamp may go lower than the slider: every band at +12 dB peaks at +18.4 dB.
constexpr int kEqMinAutoPreampDb = -20;

enum class AlbumSort : std::uint8_t {
    Title = 0,
    Artist,
    Year,
    RecentlyPlayed,
    RecentlyAdded,
};

// How All Music orders its tracks. Tab steps through them in this order.
enum class TrackSort : std::uint8_t {
    Title = 0,
    Artist,
    Album,
    ReleaseDate,
    DateAdded,     // when Music+ first found the file
    DateModified,  // when the file last changed
};
constexpr int kTrackSortCount = 6;

// What Cover Flow shows besides Shuffle All and All Music.
enum class BrowseShow : std::uint8_t {
    Both = 0,
    Albums,
    Playlists,
};

// Tilt and shake in Cover Flow. Reversed flips which way a tilt slides the covers.
enum class TiltMode : std::uint8_t {
    Off = 0,
    On,
    Reversed,
};

// Where the status bar shows.
enum class StatusBarMode : std::uint8_t {
    Show = 0,
    NowPlaying,  // only on Now Playing, not over its lyrics
    Hide,
};

struct AppSettings {
    // Playback
    bool eq_enabled = true;
    int eq_preamp_db = 0;
    std::array<int, kEqBandCount> eq_gains_db{};
    // The preamp follows the bands: just low enough that boosts can't clip.
    bool eq_auto_preamp = true;
    // Music+ offsets the system volume so music sounds as loud as with the equalizer off,
    // while the volume shown stays the same.
    bool eq_loudness_match = true;
    // Every track plays at the same loudness; albums in order move as one.
    bool loudness_levelling = false;

    // Browse
    BrowseShow browse_show = BrowseShow::Both;
    AlbumSort album_sort = AlbumSort::Title;
    bool album_sort_descending = false;
    // All Music's order, changed with Tab there and reversed by holding Tab.
    TrackSort track_sort = TrackSort::Title;
    bool track_sort_descending = false;
    TiltMode tilt = TiltMode::On;  // tilt to slide through Cover Flow, shake for a random cover

    // App
    int screen_off_seconds = 60;  // 0 keeps the screen on.
    StatusBarMode status_bar = StatusBarMode::Show;
    bool battery_saver = false;  // turns Wi-Fi off; ends when Music+ quits, resumes when it starts

    bool operator==(const AppSettings& other) const noexcept;
    bool operator!=(const AppSettings& other) const noexcept { return !(*this == other); }
};

// Screen timeout choices shown in Settings, in seconds. 0 means never.
constexpr std::array<int, 7> kScreenOffChoices{0, 15, 30, 60, 120, 300, 600};

AppSettings parseAppSettings(std::string_view text);
std::string serializeAppSettings(const AppSettings& settings);

AppSettings loadAppSettings(const std::filesystem::path& path);
bool saveAppSettings(const std::filesystem::path& path, const AppSettings& settings);

const char* albumSortName(AlbumSort sort) noexcept;
const char* browseShowName(BrowseShow show) noexcept;
const char* tiltModeName(TiltMode mode) noexcept;
const char* statusBarModeName(StatusBarMode mode) noexcept;
const char* albumSortOrderName(AlbumSort sort, bool descending) noexcept;
// Recency sorts default to newest first; text and year sorts default to ascending.
bool defaultDescendingFor(AlbumSort sort) noexcept;
const char* trackSortName(TrackSort sort) noexcept;
// Such as "A to Z" or "Newest first".
const char* trackSortOrderName(TrackSort sort, bool descending) noexcept;
// Date Added and Date Modified default to newest first; the others to ascending.
bool defaultDescendingFor(TrackSort sort) noexcept;
std::string screenOffName(int seconds);

// Writes text to a temporary file and renames it over the destination.
bool writeTextFileAtomically(const std::filesystem::path& path, std::string_view text);

}  // namespace music
