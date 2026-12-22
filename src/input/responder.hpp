#pragma once

#include "input/key_map.hpp"

#include <string_view>
#include <vector>

namespace music {

// One link in the key-handling chain: an overlay, a page, a component, or the app itself.
// Keys go to the topmost responder with a matching, enabled binding.
class Responder {
public:
    virtual ~Responder() = default;

    // Appends this responder's key maps, highest priority first.
    virtual void keyMaps(std::vector<const KeyMap*>& maps) const = 0;
    // A modal responder hides everything below it except bindings marked `always`.
    virtual bool modal() const { return false; }
    // A text field takes printable keys that its own key maps leave unbound,
    // before they can reach shortcuts further down the chain.
    virtual bool acceptsText() const { return false; }
    virtual void insertText(std::string_view text) { (void)text; }
    // Raw key edges, for pressed-state visuals.
    virtual void keyStateChanged(Key key, bool down)
    {
        (void)key;
        (void)down;
    }
};

}  // namespace music
