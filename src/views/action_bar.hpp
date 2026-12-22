#pragma once

#include <array>
#include <cstddef>
#include <string>

#include <lvgl.h>

namespace music {

// Five icons along the bottom edge, each above one of the keys 4 to 8, with a light under
// each icon that marks its key. Now Playing and the queue both use it.
class ActionBar {
public:
    static constexpr std::size_t kSlots = 5;

    // With `backdrop`, the bar fades in a solid background so a list can scroll under it.
    ActionBar(lv_obj_t* parent, bool backdrop);
    ~ActionBar();

    ActionBar(const ActionBar&) = delete;
    ActionBar& operator=(const ActionBar&) = delete;

    // Images are file names under images/. An empty badge hides it.
    void setIcon(std::size_t slot, const std::string& image);
    void setBadge(std::size_t slot, const std::string& image);
    void setEnabled(std::size_t slot, bool enabled);
    void setColors(lv_color_t background, lv_color_t accent);
    void setHidden(bool hidden);
    void moveForeground();

private:
    struct Image {
        lv_obj_t* object = nullptr;
        std::string name;
        std::string path;

        void show(const std::string& image_name);
    };

    struct Slot {
        Image icon;
        Image badge;
        lv_obj_t* light = nullptr;
        bool enabled = true;
    };

    lv_obj_t* _root = nullptr;
    std::array<Slot, kSlots> _slots;
};

}  // namespace music
