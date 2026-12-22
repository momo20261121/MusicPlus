#pragma once

#include "input/responder.hpp"

#include <string>
#include <vector>

namespace music {

struct HelpRow {
    std::vector<std::string> keys;  // each key is drawn as its own keycap
    std::string action;
};

struct HelpSection {
    std::string heading;  // empty for the screen's own shortcuts
    std::vector<HelpRow> rows;
};

struct HelpContent {
    std::string title;
    std::vector<HelpSection> sections;
};

// Builds the shortcut sheet from the bindings the chain would use right now, so Help always
// matches the keys. Each key map becomes a section; bindings in it with the same label share a
// row, such as ← → for "Browse covers".
HelpContent buildHelp(std::string title, const std::vector<Responder*>& chain);

}  // namespace music
