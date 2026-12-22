#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace music {

struct SystemVolumeState {
    // The volume shown. With a volume offset the sink plays louder or softer than this.
    int percent = 50;
    bool muted = false;
    bool volume_known = false;
    bool mute_known = false;
};

struct SystemVolumeResult {
    SystemVolumeState state;
    bool success = false;
};

class SystemVolumeModel {
public:
    struct CommandResult {
        int exit_code = -1;
        std::string output;
        std::string error;

        bool succeeded() const noexcept { return exit_code == 0; }
    };

    using Command = std::vector<std::string>;
    using CommandRunner = std::function<CommandResult(const Command&)>;

    explicit SystemVolumeModel(CommandRunner command_runner = {});

    SystemVolumeResult adjustVolume(int delta_percent);
    SystemVolumeResult toggleMute();
    void refresh();
    // Plays the sink `offset_db` louder (or softer, when negative) than the volume shown, as far
    // as 0% to 100% allows. 0 puts the sink back at the volume shown, as when Music+ quits.
    bool setVolumeOffsetDb(double offset_db);

    const SystemVolumeState& state() const noexcept;

    static int clampPercent(int percent) noexcept;
    // The sink volume for `shown` with `offset_db` applied. PulseAudio volumes are cubic, so a
    // change of d dB scales the percentage by 10^(d/60).
    static int offsetPercent(int shown, double offset_db) noexcept;
    static bool parseVolumeOutput(const std::string& output, int& percent);
    static bool parseMuteOutput(const std::string& output, bool& muted);

private:
    CommandRunner _command_runner;
    SystemVolumeState _state;
    double _offset_db = 0.0;
    // The offset the sink's volume currently includes, and that volume.
    double _applied_offset_db = 0.0;
    int _sink_percent = -1;

    bool writeSinkVolume(int sink_percent);

    bool readVolume();
    bool readMute();
    bool ensureUnmuted();
    CommandResult run(const Command& command) const;
    static CommandResult runCommand(const Command& command);
};

}  // namespace music
