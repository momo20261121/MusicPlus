#pragma once

#include "input/key_map.hpp"
#include "input/responder.hpp"

#include <string>
#include <vector>

#include <lvgl.h>

namespace music {

// A full-screen page: its lifecycle, and the keys it handles while it is on top.
class Page : public Responder {
public:
    // The Help title without " shortcuts"; empty means the page has no Help.
    virtual std::string helpTitle() const = 0;
    virtual void enter(lv_obj_t* screen) = 0;
    virtual void leave() = 0;
    virtual void update(float delta_seconds) { (void)delta_seconds; }
    virtual void draw() {}

    void keyMaps(std::vector<const KeyMap*>& maps) const override { maps.push_back(&_keys); }

protected:
    KeyMap _keys;
};

}  // namespace music
