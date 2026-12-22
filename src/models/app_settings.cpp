#include "models/app_settings.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <system_error>

namespace music {
namespace {

constexpr std::array<std::pair<BrowseShow, std::string_view>, 3> kBrowseShowKeys{{
    {BrowseShow::Both, "both"},
    {BrowseShow::Albums, "albums"},
    {BrowseShow::Playlists, "playlists"},
}};

constexpr std::array<std::pair<TiltMode, std::string_view>, 3> kTiltKeys{{
    {TiltMode::Off, "off"},
    {TiltMode::On, "on"},
    {TiltMode::Reversed, "reversed"},
}};

constexpr std::array<std::pair<StatusBarMode, std::string_view>, 3> kStatusBarKeys{{
    {StatusBarMode::Show, "show"},
    {StatusBarMode::NowPlaying, "now_playing"},
    {StatusBarMode::Hide, "hide"},
}};

constexpr std::array<std::pair<AlbumSort, std::string_view>, 5> kSortKeys{{
    {AlbumSort::Title, "title"},
    {AlbumSort::Artist, "artist"},
    {AlbumSort::Year, "year"},
    {AlbumSort::RecentlyPlayed, "recently_played"},
    {AlbumSort::RecentlyAdded, "recently_added"},
}};

constexpr std::array<std::pair<TrackSort, std::string_view>, kTrackSortCount> kTrackSortKeys{{
    {TrackSort::Title, "title"},
    {TrackSort::Artist, "artist"},
    {TrackSort::Album, "album"},
    {TrackSort::ReleaseDate, "release_date"},
    {TrackSort::DateAdded, "date_added"},
    {TrackSort::DateModified, "date_modified"},
}};

std::string_view trim(std::string_view value)
{
    const auto first = value.find_first_not_of(" \t\r");
    if (first == std::string_view::npos) {
        return {};
    }
    const auto last = value.find_last_not_of(" \t\r");
    return value.substr(first, last - first + 1);
}

std::optional<int> parseInt(std::string_view value)
{
    value = trim(value);
    int result = 0;
    const auto* end = value.data() + value.size();
    const auto [pointer, error] = std::from_chars(value.data(), end, result);
    if (error != std::errc{} || pointer != end || value.empty()) {
        return std::nullopt;
    }
    return result;
}

std::optional<bool> parseBool(std::string_view value)
{
    value = trim(value);
    if (value == "1" || value == "true" || value == "on") {
        return true;
    }
    if (value == "0" || value == "false" || value == "off") {
        return false;
    }
    return std::nullopt;
}

void applySetting(AppSettings& settings, std::string_view key, std::string_view value)
{
    if (key == "eq_enabled") {
        settings.eq_enabled = parseBool(value).value_or(settings.eq_enabled);
    } else if (key == "eq_preamp") {
        if (const auto preamp = parseInt(value)) {
            settings.eq_preamp_db = std::clamp(*preamp, kEqMinPreampDb, kEqMaxPreampDb);
        }
    } else if (key == "eq_gains") {
        std::array<int, kEqBandCount> gains{};
        std::size_t index = 0;
        while (index < gains.size()) {
            const auto comma = value.find(',');
            const auto gain = parseInt(value.substr(0, comma));
            if (!gain) {
                return;
            }
            gains[index++] = std::clamp(*gain, kEqMinGainDb, kEqMaxGainDb);
            if (comma == std::string_view::npos) {
                break;
            }
            value.remove_prefix(comma + 1);
        }
        if (index == gains.size()) {
            settings.eq_gains_db = gains;
        }
    } else if (key == "eq_auto_preamp") {
        settings.eq_auto_preamp = parseBool(value).value_or(settings.eq_auto_preamp);
    } else if (key == "eq_loudness_match") {
        settings.eq_loudness_match = parseBool(value).value_or(settings.eq_loudness_match);
    } else if (key == "loudness_levelling") {
        settings.loudness_levelling = parseBool(value).value_or(settings.loudness_levelling);
    } else if (key == "browse_show") {
        value = trim(value);
        for (const auto& [show, name] : kBrowseShowKeys) {
            if (name == value) {
                settings.browse_show = show;
            }
        }
    } else if (key == "album_sort") {
        value = trim(value);
        for (const auto& [sort, name] : kSortKeys) {
            if (name == value) {
                settings.album_sort = sort;
            }
        }
    } else if (key == "album_sort_descending") {
        settings.album_sort_descending = parseBool(value).value_or(settings.album_sort_descending);
    } else if (key == "track_sort") {
        value = trim(value);
        for (const auto& [sort, name] : kTrackSortKeys) {
            if (name == value) {
                settings.track_sort = sort;
            }
        }
    } else if (key == "track_sort_descending") {
        settings.track_sort_descending = parseBool(value).value_or(settings.track_sort_descending);
    } else if (key == "screen_off_seconds") {
        const auto seconds = parseInt(value);
        if (seconds && std::find(kScreenOffChoices.begin(), kScreenOffChoices.end(), *seconds) !=
                           kScreenOffChoices.end()) {
            settings.screen_off_seconds = *seconds;
        }
    } else if (key == "status_bar") {
        // Earlier versions wrote 1 or 0.
        if (const auto shown = parseBool(value)) {
            settings.status_bar = *shown ? StatusBarMode::Show : StatusBarMode::Hide;
        }
        value = trim(value);
        for (const auto& [mode, name] : kStatusBarKeys) {
            if (name == value) {
                settings.status_bar = mode;
            }
        }
    } else if (key == "battery_saver") {
        settings.battery_saver = parseBool(value).value_or(settings.battery_saver);
    } else if (key == "tilt_and_shake") {
        // Earlier versions saved 0 or 1; 1 reads as On.
        value = trim(value);
        if (const auto on = parseBool(value)) {
            settings.tilt = *on ? TiltMode::On : TiltMode::Off;
        }
        for (const auto& [mode, name] : kTiltKeys) {
            if (name == value) {
                settings.tilt = mode;
            }
        }
    }
}

}  // namespace

bool AppSettings::operator==(const AppSettings& other) const noexcept
{
    return eq_enabled == other.eq_enabled && eq_preamp_db == other.eq_preamp_db && eq_gains_db == other.eq_gains_db &&
           eq_auto_preamp == other.eq_auto_preamp && eq_loudness_match == other.eq_loudness_match &&
           loudness_levelling == other.loudness_levelling &&
           browse_show == other.browse_show && album_sort == other.album_sort && album_sort_descending == other.album_sort_descending &&
           track_sort == other.track_sort &&
           track_sort_descending == other.track_sort_descending && screen_off_seconds == other.screen_off_seconds &&
           status_bar == other.status_bar && battery_saver == other.battery_saver &&
           tilt == other.tilt;
}

AppSettings parseAppSettings(std::string_view text)
{
    AppSettings settings;
    while (!text.empty()) {
        const auto newline = text.find('\n');
        const std::string_view line = trim(text.substr(0, newline));
        text.remove_prefix(newline == std::string_view::npos ? text.size() : newline + 1);
        if (line.empty() || line.front() == '#') {
            continue;
        }
        const auto equals = line.find('=');
        if (equals == std::string_view::npos) {
            continue;
        }
        applySetting(settings, trim(line.substr(0, equals)), line.substr(equals + 1));
    }
    return settings;
}

std::string serializeAppSettings(const AppSettings& settings)
{
    std::ostringstream text;
    text << "# Music+ settings\n";
    text << "eq_enabled=" << (settings.eq_enabled ? 1 : 0) << '\n';
    text << "eq_preamp=" << settings.eq_preamp_db << '\n';
    text << "eq_gains=";
    for (std::size_t i = 0; i < settings.eq_gains_db.size(); ++i) {
        text << (i == 0 ? "" : ",") << settings.eq_gains_db[i];
    }
    text << '\n';
    text << "eq_auto_preamp=" << (settings.eq_auto_preamp ? 1 : 0) << '\n';
    text << "eq_loudness_match=" << (settings.eq_loudness_match ? 1 : 0) << '\n';
    text << "loudness_levelling=" << (settings.loudness_levelling ? 1 : 0) << '\n';
    for (const auto& [show, name] : kBrowseShowKeys) {
        if (show == settings.browse_show) {
            text << "browse_show=" << name << '\n';
        }
    }
    for (const auto& [sort, name] : kSortKeys) {
        if (sort == settings.album_sort) {
            text << "album_sort=" << name << '\n';
        }
    }
    text << "album_sort_descending=" << (settings.album_sort_descending ? 1 : 0) << '\n';
    for (const auto& [sort, name] : kTrackSortKeys) {
        if (sort == settings.track_sort) {
            text << "track_sort=" << name << '\n';
        }
    }
    text << "track_sort_descending=" << (settings.track_sort_descending ? 1 : 0) << '\n';
    text << "screen_off_seconds=" << settings.screen_off_seconds << '\n';
    for (const auto& [mode, name] : kStatusBarKeys) {
        if (mode == settings.status_bar) {
            text << "status_bar=" << name << '\n';
        }
    }
    text << "battery_saver=" << (settings.battery_saver ? 1 : 0) << '\n';
    for (const auto& [mode, name] : kTiltKeys) {
        if (mode == settings.tilt) {
            text << "tilt_and_shake=" << name << '\n';
        }
    }
    return text.str();
}

AppSettings loadAppSettings(const std::filesystem::path& path)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return {};
    }
    const std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    return parseAppSettings(text);
}

bool saveAppSettings(const std::filesystem::path& path, const AppSettings& settings)
{
    return writeTextFileAtomically(path, serializeAppSettings(settings));
}

bool writeTextFileAtomically(const std::filesystem::path& path, std::string_view text)
{
    if (path.empty()) {
        return false;
    }
    std::error_code error;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), error);
    }
    auto temporary = path;
    temporary += ".tmp";
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        if (!stream) {
            return false;
        }
        stream.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!stream.flush()) {
            return false;
        }
    }
    std::filesystem::rename(temporary, path, error);
    if (error) {
        std::filesystem::remove(temporary, error);
        return false;
    }
    return true;
}

const char* statusBarModeName(StatusBarMode mode) noexcept
{
    switch (mode) {
        case StatusBarMode::Show:
            return "Show";
        case StatusBarMode::NowPlaying:
            return "Now Playing";
        case StatusBarMode::Hide:
            return "Hide";
    }
    return "";
}

const char* albumSortName(AlbumSort sort) noexcept
{
    switch (sort) {
        case AlbumSort::Title: return "Title";
        case AlbumSort::Artist: return "Artist";
        case AlbumSort::Year: return "Release Date";
        case AlbumSort::RecentlyPlayed: return "Recently Played";
        case AlbumSort::RecentlyAdded: return "Recently Added";
    }
    return "Title";
}

const char* albumSortOrderName(AlbumSort sort, bool descending) noexcept
{
    switch (sort) {
        case AlbumSort::Title:
        case AlbumSort::Artist: return descending ? "Z to A" : "A to Z";
        case AlbumSort::Year:
        case AlbumSort::RecentlyPlayed:
        case AlbumSort::RecentlyAdded: return descending ? "Newest first" : "Oldest first";
    }
    return descending ? "Descending" : "Ascending";
}

bool defaultDescendingFor(AlbumSort sort) noexcept
{
    return sort == AlbumSort::RecentlyPlayed || sort == AlbumSort::RecentlyAdded;
}

const char* browseShowName(BrowseShow show) noexcept
{
    switch (show) {
        case BrowseShow::Both: return "Albums and playlists";
        case BrowseShow::Albums: return "Albums";
        case BrowseShow::Playlists: return "Playlists";
    }
    return "Albums and playlists";
}

const char* tiltModeName(TiltMode mode) noexcept
{
    switch (mode) {
        case TiltMode::Off: return "Off";
        case TiltMode::On: return "On";
        case TiltMode::Reversed: return "Reversed";
    }
    return "Off";
}

const char* trackSortName(TrackSort sort) noexcept
{
    switch (sort) {
        case TrackSort::Title: return "Title";
        case TrackSort::Artist: return "Artist";
        case TrackSort::Album: return "Album";
        case TrackSort::ReleaseDate: return "Release date";
        case TrackSort::DateAdded: return "Date added";
        case TrackSort::DateModified: return "Date modified";
    }
    return "Title";
}

const char* trackSortOrderName(TrackSort sort, bool descending) noexcept
{
    switch (sort) {
        case TrackSort::Title:
        case TrackSort::Artist:
        case TrackSort::Album: return descending ? "Z to A" : "A to Z";
        case TrackSort::ReleaseDate:
        case TrackSort::DateAdded:
        case TrackSort::DateModified: return descending ? "Newest first" : "Oldest first";
    }
    return descending ? "Descending" : "Ascending";
}

bool defaultDescendingFor(TrackSort sort) noexcept
{
    return sort == TrackSort::DateAdded || sort == TrackSort::DateModified;
}

std::string screenOffName(int seconds)
{
    if (seconds <= 0) {
        return "Never";
    }
    if (seconds < 60) {
        return std::to_string(seconds) + " s";
    }
    return std::to_string(seconds / 60) + " min";
}

}  // namespace music
