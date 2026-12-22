#pragma once

#include <cstdint>

namespace music {

class ViewModel {
public:
    virtual ~ViewModel() = default;
    virtual void onEnter() {}
    virtual void onExit() {}
    virtual void update(float delta_seconds) = 0;
};

}  // namespace music
