#include "core/help_content.hpp"

#include "input/key_dispatcher.hpp"

#include <algorithm>
#include <utility>

namespace music {

HelpContent buildHelp(std::string title, const std::vector<Responder*>& chain)
{
    HelpContent content;
    content.title = std::move(title) + " shortcuts";
    // A key that an earlier map handles never reaches later maps, so their bindings for it
    // stay out of Help, as the dispatcher would skip them.
    std::vector<Key> claimed;
    for (const ActiveKeyMap& active : activeKeyMaps(chain)) {
        HelpSection section{active.map->heading(), {}};
        std::vector<Key> claimed_here;
        for (const Binding& binding : active.map->bindings()) {
            const bool usable = binding.isEnabled() && (!active.always_only || binding.always);
            const bool runs = usable && binding.command.run;
            if (runs) {
                claimed_here.push_back(binding.key);
            }
            if (binding.command.label.empty() || !usable ||
                (runs && std::find(claimed.begin(), claimed.end(), binding.key) != claimed.end())) {
                continue;
            }
            std::vector<std::string> caps = binding.caps.empty() ? keyCaps(binding.key) : binding.caps;
            // Bindings with the same label share a row, so related keys read as one shortcut.
            const auto same = std::find_if(section.rows.begin(), section.rows.end(), [&binding](const HelpRow& row) {
                return row.action == binding.command.label;
            });
            if (same != section.rows.end()) {
                auto& keys = same->keys;
                for (auto& cap : caps) {
                    if (std::find(keys.begin(), keys.end(), cap) == keys.end()) {
                        keys.push_back(std::move(cap));
                    }
                }
                continue;
            }
            section.rows.push_back({std::move(caps), binding.command.label});
        }
        claimed.insert(claimed.end(), claimed_here.begin(), claimed_here.end());
        if (section.rows.empty()) {
            continue;
        }
        // Key maps without a heading that follow one another read as one section.
        if (!content.sections.empty() && section.heading.empty() && content.sections.back().heading.empty()) {
            auto& rows = content.sections.back().rows;
            rows.insert(rows.end(), section.rows.begin(), section.rows.end());
        } else {
            content.sections.push_back(std::move(section));
        }
    }
    return content;
}

}  // namespace music
