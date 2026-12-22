#pragma once

#include "input/key_map.hpp"
#include "input/responder.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace music {

// A key map as the current chain sees it.
struct ActiveKeyMap {
    Responder* responder = nullptr;
    const KeyMap* map = nullptr;
    bool always_only = false;  // below a modal responder, only `always` bindings apply
};

// The enabled key maps of a chain (topmost responder first), in the order keys search them.
std::vector<ActiveKeyMap> activeKeyMaps(const std::vector<Responder*>& chain);

// Turns raw key edges into binding runs: picks the binding through the responder chain,
// recognizes taps, holds, and repeats, and sends text to a text field.
class KeyDispatcher {
public:
    static constexpr std::uint32_t kRepeatDelayMs = 320;
    static constexpr std::uint32_t kRepeatIntervalMs = 90;

    struct Hooks {
        std::function<std::vector<Responder*>()> chain;  // topmost first
        // Rewrites keys outside text fields, for example the device's F/X/Z/C arrows.
        std::function<Key(Key)> alias;
        // Called on each key down with whether its binding works while the screen is off.
        // Returning false swallows the key, press and release, to wake the screen.
        std::function<bool(bool always)> admit;
        std::function<void(const std::string&)> show_hold_hint;
        std::function<void()> hide_hold_hint;
    };

    // `text_from_keys` makes printable keys type into text fields. The device needs it;
    // the desktop build gets text from separate text events instead.
    KeyDispatcher(Hooks hooks, bool text_from_keys);

    void press(Key raw, std::uint32_t now_ms);
    void release(Key raw, std::uint32_t now_ms);
    void text(std::string_view text);
    void update(std::uint32_t now_ms);
    // Forgets held keys without running their release bindings.
    void reset();
    // True while a key is down, so holds and repeats need timely update() calls.
    bool holding() const noexcept { return !_held.empty(); }

private:
    struct Held {
        Key raw = 0;
        Key key = 0;  // after aliasing
        Responder* owner = nullptr;
        std::optional<Binding> tap;
        std::optional<Binding> hold;
        std::optional<Binding> repeat;
        std::uint32_t pressed_at = 0;
        std::uint32_t next_repeat_at = 0;
        bool hold_done = false;
        bool swallowed = false;
    };

    Hooks _hooks;
    bool _text_from_keys;
    std::vector<Held> _held;

    std::vector<Responder*> chain() const;
    Held* findHeld(Key raw);
    // Forgets the held key's hold and repeat once its owner can no longer take keys.
    void dropUnreachable(Held& held, const std::vector<Responder*>& responders);
    void hideHint(const Held& held);
};

}  // namespace music
