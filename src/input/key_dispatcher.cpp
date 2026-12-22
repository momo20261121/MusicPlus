#include "input/key_dispatcher.hpp"

#include <algorithm>
#include <cctype>
#include <utility>

namespace music {
namespace {

bool textMode(const std::vector<Responder*>& chain)
{
    for (Responder* responder : chain) {
        if (responder->acceptsText()) {
            return true;
        }
        if (responder->modal()) {
            return false;
        }
    }
    return false;
}

void run(const std::optional<Binding>& binding)
{
    // A binding can be switched off while its key is down, such as hold-to-exit once
    // Cover Flow leaves its center card.
    if (binding && binding->command.run && binding->isEnabled()) {
        binding->command.run();
    }
}

// Whether a binding claimed by `owner` may still run: the owner is still in the chain and no
// modal responder has opened above it since, unless the binding is `always`.
bool reachable(const std::vector<Responder*>& chain, const Responder* owner, bool always)
{
    for (const Responder* responder : chain) {
        if (responder == owner) {
            return true;
        }
        if (responder->modal() && !always) {
            return false;
        }
    }
    return false;
}

}  // namespace

std::vector<ActiveKeyMap> activeKeyMaps(const std::vector<Responder*>& chain)
{
    std::vector<ActiveKeyMap> active;
    bool below_modal = false;
    std::vector<const KeyMap*> maps;
    for (Responder* responder : chain) {
        maps.clear();
        responder->keyMaps(maps);
        for (const KeyMap* map : maps) {
            if (map && map->isEnabled()) {
                active.push_back({responder, map, below_modal});
            }
        }
        below_modal = below_modal || responder->modal();
    }
    return active;
}

KeyDispatcher::KeyDispatcher(Hooks hooks, bool text_from_keys)
    : _hooks(std::move(hooks)), _text_from_keys(text_from_keys)
{
}

std::vector<Responder*> KeyDispatcher::chain() const
{
    return _hooks.chain ? _hooks.chain() : std::vector<Responder*>{};
}

KeyDispatcher::Held* KeyDispatcher::findHeld(Key raw)
{
    const auto found = std::find_if(_held.begin(), _held.end(), [raw](const Held& held) { return held.raw == raw; });
    return found == _held.end() ? nullptr : &*found;
}

void KeyDispatcher::press(Key raw, std::uint32_t now_ms)
{
    if (findHeld(raw)) {
        return;  // a hardware auto-repeat; held keys repeat through Trigger::Repeat instead
    }
    const std::vector<Responder*> responders = chain();
    const bool typing = textMode(responders);
    const Key key = !typing && _hooks.alias ? _hooks.alias(raw) : raw;

    Held held;
    held.raw = raw;
    held.key = key;
    held.pressed_at = now_ms;
    std::optional<Binding> on_press;
    Responder* text_target = nullptr;
    bool always = false;

    // The first responder with an enabled binding for the key claims it. A text field claims
    // the printable keys its own maps leave unbound, before responders further down can.
    bool claimed = false;
    bool below_modal = false;
    std::vector<const KeyMap*> maps;
    for (Responder* responder : responders) {
        maps.clear();
        responder->keyMaps(maps);
        for (const KeyMap* map : maps) {
            if (!map || !map->isEnabled()) {
                continue;
            }
            for (const Binding& binding : map->bindings()) {
                if (binding.key != key || !binding.command.run || !binding.isEnabled() ||
                    (below_modal && !binding.always)) {
                    continue;
                }
                claimed = true;
                always = always || binding.always;
                switch (binding.trigger) {
                    case Trigger::Press:
                        on_press = binding;
                        break;
                    case Trigger::Tap:
                        held.tap = binding;
                        break;
                    case Trigger::Hold:
                        held.hold = binding;
                        break;
                    case Trigger::Repeat:
                        held.repeat = binding;
                        break;
                }
            }
            if (claimed) {
                break;
            }
        }
        if (claimed) {
            held.owner = responder;
            break;
        }
        if (!below_modal && responder->acceptsText() && isPrintable(raw)) {
            text_target = responder;
            break;
        }
        below_modal = below_modal || responder->modal();
    }

    if (_hooks.admit && !_hooks.admit(always)) {
        held.swallowed = true;
        held.owner = nullptr;
        held.tap.reset();
        held.hold.reset();
        held.repeat.reset();
        _held.push_back(std::move(held));
        return;
    }
    if (!claimed) {
        if (text_target && _text_from_keys) {
            const char character = static_cast<char>(raw);
            text_target->insertText(std::string_view(&character, 1));
        }
        return;
    }

    held.next_repeat_at = now_ms + kRepeatDelayMs;
    if (held.hold && !held.hold->hold_hint.empty() && _hooks.show_hold_hint) {
        _hooks.show_hold_hint(held.hold->hold_hint);
    }
    Responder* owner = held.owner;
    const std::optional<Binding> repeat = held.repeat;
    _held.push_back(std::move(held));
    owner->keyStateChanged(key, true);
    run(on_press);
    if (!on_press) {
        run(repeat);  // a Press binding on the same key takes the first press, and Repeat the rest
    }
}

void KeyDispatcher::release(Key raw, std::uint32_t now_ms)
{
    (void)now_ms;
    Held* found = findHeld(raw);
    if (!found) {
        return;
    }
    const Held held = std::move(*found);
    _held.erase(_held.begin() + (found - _held.data()));
    if (held.swallowed) {
        return;
    }
    hideHint(held);
    if (held.owner) {
        held.owner->keyStateChanged(held.key, false);
    }
    if (!held.hold_done && held.tap && reachable(chain(), held.owner, held.tap->always)) {
        run(held.tap);
    }
}

void KeyDispatcher::text(std::string_view text)
{
    if (_text_from_keys || text.empty()) {
        return;
    }
    // The key that woke the screen also sends its text, and so does a letter that ran a shortcut, such as F
    // opening Search; drop it, even when the shortcut just opened a text field.
    const auto sent_by = [text](const Held& held) {
        return held.swallowed ||
               (held.owner && isPrintable(held.raw) && text.size() == 1 &&
                std::tolower(static_cast<unsigned char>(text.front())) == std::tolower(static_cast<int>(held.raw)));
    };
    if (std::any_of(_held.begin(), _held.end(), sent_by)) {
        return;
    }
    for (Responder* responder : chain()) {
        if (responder->acceptsText()) {
            responder->insertText(text);
            return;
        }
        if (responder->modal()) {
            return;
        }
    }
}

void KeyDispatcher::update(std::uint32_t now_ms)
{
    if (_held.empty()) {
        return;
    }
    // A held key stops acting once its responder leaves the screen or a menu opens over it,
    // so a hold can't quit from another page and a repeat can't move a hidden list.
    const std::vector<Responder*> responders = chain();
    for (Held& held : _held) {
        if (!held.swallowed) {
            dropUnreachable(held, responders);
        }
    }
    // Collect first, run after: a binding may open a page or reset the dispatcher.
    std::vector<std::pair<Responder*, Binding>> due;
    for (Held& held : _held) {
        if (held.swallowed) {
            continue;
        }
        if (held.hold && !held.hold_done && now_ms - held.pressed_at >= held.hold->hold_ms) {
            held.hold_done = true;
            hideHint(held);
            due.emplace_back(held.owner, *held.hold);
            continue;
        }
        // One repeat per update: after a slow frame, a held arrow moves one row, not a burst.
        if (held.repeat && static_cast<std::int32_t>(now_ms - held.next_repeat_at) >= 0) {
            held.next_repeat_at += kRepeatIntervalMs;
            if (static_cast<std::int32_t>(now_ms - held.next_repeat_at) >= 0) {
                held.next_repeat_at = now_ms + kRepeatIntervalMs;
            }
            due.emplace_back(held.owner, *held.repeat);
        }
    }
    for (std::size_t index = 0; index < due.size(); ++index) {
        // An earlier binding may have changed the page.
        if (index == 0 || reachable(chain(), due[index].first, due[index].second.always)) {
            run(due[index].second);
        }
    }
}

void KeyDispatcher::dropUnreachable(Held& held, const std::vector<Responder*>& responders)
{
    if (held.hold && !held.hold_done && !reachable(responders, held.owner, held.hold->always)) {
        hideHint(held);
        held.hold.reset();
    }
    if (held.repeat && !reachable(responders, held.owner, held.repeat->always)) {
        held.repeat.reset();
    }
}

void KeyDispatcher::reset()
{
    for (const Held& held : _held) {
        hideHint(held);
    }
    _held.clear();
}

void KeyDispatcher::hideHint(const Held& held)
{
    if (held.hold && !held.hold->hold_hint.empty() && _hooks.hide_hold_hint) {
        _hooks.hide_hold_hint();
    }
}

}  // namespace music
