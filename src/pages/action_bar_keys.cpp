#include "pages/action_bar_keys.hpp"

#include "input/music_keys.hpp"

#include <utility>

namespace music {

void bindActionBar(KeyMap& keys, const BarButtons& buttons)
{
    constexpr std::array<Key, ActionBar::kSlots> kKeys{music_key::Key4, music_key::Key5, music_key::Key6,
                                                       music_key::Key7, music_key::Key8};
    for (std::size_t slot = 0; slot < buttons.size(); ++slot) {
        Command command = buttons[slot].command;
        if (const auto& available = buttons[slot].available) {
            command.run = [run = std::move(command.run), available] {
                if (available()) {
                    run();
                }
            };
        }
        keys.bind(kKeys[slot], Trigger::Tap, std::move(command));
    }
}

void showActionBar(ActionBar* bar, const BarButtons& buttons)
{
    if (!bar) {
        return;
    }
    for (std::size_t slot = 0; slot < buttons.size(); ++slot) {
        const BarButton& button = buttons[slot];
        bar->setIcon(slot, button.icon ? button.icon() : std::string{});
        bar->setBadge(slot, button.badge ? button.badge() : std::string{});
        bar->setEnabled(slot, !button.available || button.available());
    }
}

std::string shuffleIcon(bool shuffle) { return shuffle ? "playback_mode_shuffle.png" : "playback_mode_sequential.png"; }

std::string repeatIcon(RepeatMode repeat)
{
    switch (repeat) {
        case RepeatMode::Off:
            return "playback_mode_repeat_off.png";
        case RepeatMode::All:
            return "playback_mode_repeat_all.png";
        case RepeatMode::One:
            return "playback_mode_repeat_one.png";
    }
    return {};
}

std::string queueModeBadge(const PlayQueue& queue)
{
    if (queue.repeat() == RepeatMode::One) {
        return repeatIcon(RepeatMode::One);
    }
    if (queue.shuffle()) {
        return shuffleIcon(true);
    }
    return queue.repeat() == RepeatMode::All ? repeatIcon(RepeatMode::All) : std::string{};
}

}  // namespace music
