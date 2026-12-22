#pragma once

#include "assets/runtime_assets.hpp"
#include "core/music_types.hpp"
#include "rendering/artwork_palette.hpp"
#include "ui/page_theme.hpp"

#include <filesystem>
#include <optional>

namespace music {

// The colours of the playing track's cover, which Now Playing and the queue take on.
class CoverTheme {
public:
    // Returns the new theme when the shown cover changes, and nothing otherwise. With no
    // track, the page takes the plain default theme.
    std::optional<ui::PageTheme> update(rendering::ArtworkPaletteCache& palettes, const Track* track)
    {
        const bool playing = track != nullptr;
        const std::filesystem::path shown = playing ? displayCoverPath(track->cover_path) : std::filesystem::path{};
        if (_valid && shown == _shown && playing == _playing) {
            return std::nullopt;
        }
        _valid = true;
        _shown = shown;
        _playing = playing;
        return playing ? palettes.themeFor(track->cover_path) : ui::defaultPageTheme();
    }

    // The next update() returns a theme even when the cover is the same.
    void reset() { _valid = false; }

private:
    std::filesystem::path _shown;
    bool _playing = false;
    bool _valid = false;
};

}  // namespace music
