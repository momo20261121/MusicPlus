#pragma once

#include "models/music_library_model.hpp"

#include <filesystem>

namespace music {

struct MusicConfig {
    LibraryConfig library;
    std::filesystem::path settings_path;
    std::filesystem::path play_history_path;
    std::filesystem::path queue_path;
    int screen_width = 320;
    int screen_height = 170;
};

// Music+ keeps its settings, history, queue, and index in MusicPlus folders, apart from the
// official Music app, which uses Music folders.
MusicConfig defaultMusicConfig();

// On the first run, copies the settings, play history, and queue that an earlier build left in
// the Music folders, so they carry over. Does nothing once Music+ has its own.
void adoptEarlierState(const MusicConfig& config);

}  // namespace music
