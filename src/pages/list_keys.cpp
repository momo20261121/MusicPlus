#include "pages/list_keys.hpp"

#include "input/music_keys.hpp"

#include <utility>

namespace music {

void bindListKeys(KeyMap& keys, ListKeys list)
{
    // A fresh press wraps around; a held key repeats and stops at the ends, so it never races
    // past the last row back to the top.
    keys.bind(music_key::Up, Trigger::Press, list.select_label, [move = list.move] { move(-1, true); });
    keys.bind(music_key::Up, Trigger::Repeat, list.select_label, [move = list.move] { move(-1, false); });
    keys.bind(music_key::Down, Trigger::Press, list.select_label, [move = list.move] { move(1, true); });
    keys.bind(music_key::Down, Trigger::Repeat, list.select_label, [move = list.move] { move(1, false); });
    if (list.page_rows > 0) {
        constexpr const char* kPage = "Page up or down";
        for (const auto& [key, direction] : {std::pair{music_key::Left, -1}, std::pair{music_key::Right, 1}}) {
            keys.bind(key, Trigger::Repeat, kPage,
                      [move = list.move, sideways = list.sideways, rows = list.page_rows, d = direction] {
                          if (!sideways || !sideways(d)) {
                              move(d * rows, false);
                          }
                      });
        }
    }
    keys.bind(music_key::Enter, Trigger::Tap, std::move(list.activate_label), std::move(list.activate));
    if (list.menu) {
        keys.bind(music_key::Enter, Trigger::Hold,
                  {"Hold for more options", std::move(list.menu), std::move(list.menu_enabled)});
    }
}

}  // namespace music
