#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>

#include <lvgl.h>

namespace music {

class MusicGraphicsHal {
public:
    using KeyCallback = std::function<void(std::uint32_t key, bool pressed)>;
    using TextCallback = std::function<void(std::string_view text)>;

    MusicGraphicsHal();
    ~MusicGraphicsHal();

    MusicGraphicsHal(const MusicGraphicsHal&) = delete;
    MusicGraphicsHal& operator=(const MusicGraphicsHal&) = delete;

    bool initialize(int logical_width, int logical_height);
    void shutdown();
    bool shouldClose() const;
    float frameDelta();
    void setKeyCallback(KeyCallback callback);
    void setTextCallback(TextCallback callback);
    void pollKeyboard();

    int logicalWidth() const noexcept;
    int logicalHeight() const noexcept;

private:
    class DesktopKeyboard;
    std::unique_ptr<DesktopKeyboard> _desktop_keyboard;
    int _logical_width = 0;
    int _logical_height = 0;
    std::uint32_t _last_frame_tick = 0;
    lv_display_t* _display = nullptr;
    lv_indev_t* _mouse = nullptr;
    KeyCallback _key_callback;
    TextCallback _text_callback;
    bool _initialized = false;
};

}  // namespace music
