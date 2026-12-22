#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace music {

// A music_key code or a printable ASCII character.
using Key = std::uint32_t;

// When a binding runs.
enum class Trigger : std::uint8_t {
    Press,   // on key down
    Tap,     // on key up, unless a Hold binding on the same key already ran
    Hold,    // once, after the key has been held for Binding::hold_ms
    // On key down, then again and again while the key stays down. With a Press binding on
    // the same key, the Press binding runs on key down instead, and Repeat only repeats.
    Repeat,
};

// Something the user can do: its Help or menu label, and what it does.
struct Command {
    std::string label;
    std::function<void()> run;
    std::function<bool()> enabled;  // empty means always available
};

struct Binding {
    Key key = 0;
    Trigger trigger = Trigger::Press;
    Command command;
    // Keeps working under a modal overlay and while the screen is off (media and volume keys).
    bool always = false;
    std::uint32_t hold_ms = 500;
    std::string hold_hint;          // shown while the user holds the key for this binding
    std::vector<std::string> caps;  // Help keycaps; empty uses keyCaps(key)

    bool isEnabled() const { return !command.enabled || command.enabled(); }
};

// The bindings one responder contributes, under an optional Help heading.
// A key map can be switched off as a whole, for example the equalizer keys outside its tab.
class KeyMap {
public:
    explicit KeyMap(std::string heading = {}) : _heading(std::move(heading)) {}

    Binding& bind(Key key, Trigger trigger, Command command);
    Binding& bind(Key key, Trigger trigger, std::string label, std::function<void()> run);
    // A Help row with no key behind it, such as the device's arrow-key letters.
    Binding& note(std::vector<std::string> caps, std::string label);
    void setEnabled(std::function<bool()> enabled) { _enabled = std::move(enabled); }

    const std::string& heading() const noexcept { return _heading; }
    bool isEnabled() const { return !_enabled || _enabled(); }
    const std::deque<Binding>& bindings() const noexcept { return _bindings; }

private:
    std::string _heading;
    std::function<bool()> _enabled;
    std::deque<Binding> _bindings;  // a deque keeps references from bind() valid
};

// The keycaps Help shows for a key, such as {"Enter"}, {"↑"}, or {"(Fn)", "Q"} on the device.
std::vector<std::string> keyCaps(Key key);
bool isPrintable(Key key) noexcept;

}  // namespace music
