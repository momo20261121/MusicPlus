#include "input/key_map.hpp"

#include "input/music_keys.hpp"

#include <utility>

namespace music {

Binding& KeyMap::bind(Key key, Trigger trigger, Command command)
{
    Binding& binding = _bindings.emplace_back();
    binding.key = key;
    binding.trigger = trigger;
    binding.command = std::move(command);
    return binding;
}

Binding& KeyMap::bind(Key key, Trigger trigger, std::string label, std::function<void()> run)
{
    return bind(key, trigger, Command{std::move(label), std::move(run), {}});
}

Binding& KeyMap::note(std::vector<std::string> caps, std::string label)
{
    Binding& binding = _bindings.emplace_back();
    binding.command.label = std::move(label);
    binding.caps = std::move(caps);
    return binding;
}

bool isPrintable(Key key) noexcept { return key >= ' ' && key <= '~'; }

std::vector<std::string> keyCaps(Key key)
{
#if MUSIC_USE_SDL
    // The desktop build has no Fn layer.
    constexpr const char* kFn = nullptr;
#else
    // The Fn layer's media keys also work without Fn.
    constexpr const char* kFn = "(Fn)";
#endif
    const auto fn = [kFn](const char* letter) {
        return kFn ? std::vector<std::string>{kFn, letter} : std::vector<std::string>{letter};
    };
    switch (key) {
        case music_key::Up:
            return {"↑"};
        case music_key::Down:
            return {"↓"};
        case music_key::Left:
            return {"←"};
        case music_key::Right:
            return {"→"};
        case music_key::Enter:
            return {"Enter"};
        case music_key::Escape:
            return {"Esc"};
        case music_key::Tab:
            return {"Tab"};
        case music_key::Backspace:
            return {"Del"};
        case music_key::Space:
            return {"Space"};
        case music_key::Key4:
            return {"4"};
        case music_key::Key5:
            return {"5"};
        case music_key::Key6:
            return {"6"};
        case music_key::Key7:
            return {"7"};
        case music_key::Key8:
            return {"8"};
        case music_key::PlayPause:
            return fn("Q");
        case music_key::Previous:
            return fn("W");
        case music_key::Next:
            return fn("E");
        case music_key::Mute:
            return fn("A");
        case music_key::VolumeDown:
            return fn("S");
        case music_key::VolumeUp:
            return fn("D");
        case music_key::Help:
            return fn("H");
        default:
            break;
    }
    if (isPrintable(key)) {
        const char letter = key >= 'a' && key <= 'z' ? static_cast<char>(key - 'a' + 'A') : static_cast<char>(key);
        return {std::string(1, letter)};
    }
    return {};
}

}  // namespace music
