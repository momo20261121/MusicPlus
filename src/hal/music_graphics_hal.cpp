#include "hal/music_graphics_hal.hpp"

#include "input/music_keys.hpp"

#include <algorithm>
#include <cstdlib>
#include <mutex>
#include <unordered_map>
#include <spdlog/spdlog.h>
#include <utility>
#include <vector>

#if MUSIC_USE_SDL
#include LV_SDL_INCLUDE_PATH
#include "src/drivers/sdl/lv_sdl_mouse.h"
#include "src/drivers/sdl/lv_sdl_window.h"
#elif LV_USE_LINUX_FBDEV
#include "src/drivers/display/fb/lv_linux_fbdev.h"
#endif

namespace music {
namespace {

const char* envOrDefault(const char* name, const char* fallback)
{
    const char* value = std::getenv(name);
    return value && value[0] != '\0' ? value : fallback;
}

#if MUSIC_USE_SDL
float envFloatOrDefault(const char* name, float fallback)
{
    const char* value = std::getenv(name);
    if (!value || value[0] == '\0') {
        return fallback;
    }

    char* end = nullptr;
    const float parsed = std::strtof(value, &end);
    return end && end != value && parsed > 0.0f ? parsed : fallback;
}
#endif

bool displayExists(const lv_display_t* display)
{
    lv_display_t* current = lv_display_get_next(nullptr);
    while (current) {
        if (current == display) {
            return true;
        }
        current = lv_display_get_next(current);
    }
    return false;
}

bool indevExists(const lv_indev_t* indev)
{
    lv_indev_t* current = lv_indev_get_next(nullptr);
    while (current) {
        if (current == indev) {
            return true;
        }
        current = lv_indev_get_next(current);
    }
    return false;
}

}  // namespace

class MusicGraphicsHal::DesktopKeyboard {
public:
#if MUSIC_USE_SDL
    DesktopKeyboard()
    {
        SDL_AddEventWatch(watch, this);
        SDL_StartTextInput();
    }

    ~DesktopKeyboard()
    {
        SDL_StopTextInput();
        SDL_DelEventWatch(watch, this);
    }

    std::vector<SDL_Event> takeEvents()
    {
        const std::lock_guard<std::mutex> lock(_mutex);
        return std::exchange(_events, {});
    }

    std::unordered_map<SDL_Keycode, std::uint32_t> pressed_characters;

private:
    std::mutex _mutex;
    std::vector<SDL_Event> _events;

    static int SDLCALL watch(void* userdata, SDL_Event* event)
    {
        if (event->type == SDL_KEYDOWN || event->type == SDL_KEYUP || event->type == SDL_TEXTINPUT) {
            // LVGL also polls the SDL queue. Save keyboard events and dispatch
            // them on the main thread, even when SDL receives them elsewhere.
            auto& keyboard = *static_cast<DesktopKeyboard*>(userdata);
            const std::lock_guard<std::mutex> lock(keyboard._mutex);
            keyboard._events.push_back(*event);
        }
        return 1;
    }
#endif
};

MusicGraphicsHal::MusicGraphicsHal() = default;
MusicGraphicsHal::~MusicGraphicsHal() { shutdown(); }

bool MusicGraphicsHal::initialize(int logical_width, int logical_height)
{
    if (logical_width <= 0 || logical_height <= 0) {
        spdlog::error("Music graphics: invalid logical display {}x{}", logical_width, logical_height);
        return false;
    }

    _logical_width = logical_width;
    _logical_height = logical_height;

#if MUSIC_USE_SDL
    _display = lv_sdl_window_create(logical_width, logical_height);
    if (!_display) {
        spdlog::error("Music graphics: failed to create the LVGL SDL display");
        return false;
    }

    const float zoom = envFloatOrDefault("MUSIC_SDL_ZOOM", 1.0f);
    lv_sdl_window_set_resizeable(_display, false);
    lv_sdl_window_set_zoom(_display, zoom);
    lv_sdl_window_set_title(_display, envOrDefault("LV_SDL_WINDOW_TITLE", "Music+"));

    _mouse = lv_sdl_mouse_create();
    if (_mouse) {
        lv_indev_set_display(_mouse, _display);
    }

    _desktop_keyboard = std::make_unique<DesktopKeyboard>();

    spdlog::info("Music graphics: LVGL SDL display {}x{} (zoom {})", logical_width, logical_height, zoom);
#elif LV_USE_LINUX_FBDEV
    _display = lv_linux_fbdev_create();
    if (!_display) {
        spdlog::error("Music graphics: failed to create the LVGL framebuffer display");
        return false;
    }

    const char* device = envOrDefault("LV_LINUX_FBDEV_DEVICE", "/dev/fb0");
    if (lv_linux_fbdev_set_file(_display, device) != LV_RESULT_OK) {
        spdlog::error("Music graphics: failed to open framebuffer {}", device);
        lv_display_delete(_display);
        _display = nullptr;
        return false;
    }
    spdlog::info("Music graphics: LVGL framebuffer display {}x{} on {}", logical_width, logical_height, device);
#else
    spdlog::error("Music graphics: no LVGL display driver enabled");
    return false;
#endif

    lv_display_set_default(_display);
    _last_frame_tick = lv_tick_get();
    _initialized = true;
    return true;
}

void MusicGraphicsHal::shutdown()
{
    if (!_initialized) {
        return;
    }
    _initialized = false;
    _desktop_keyboard.reset();

    if (_mouse && indevExists(_mouse)) {
        lv_indev_delete(_mouse);
    }
    _mouse = nullptr;

    if (_display && displayExists(_display)) {
        lv_display_delete(_display);
    }
    _display = nullptr;

#if MUSIC_USE_SDL
    lv_sdl_quit();
#endif
}

bool MusicGraphicsHal::shouldClose() const { return !_initialized || !_display || !displayExists(_display); }

float MusicGraphicsHal::frameDelta()
{
    const std::uint32_t now = lv_tick_get();
    const std::uint32_t elapsed = lv_tick_elaps(_last_frame_tick);
    _last_frame_tick = now;
    return std::clamp(static_cast<float>(elapsed) / 1000.0f, 0.0f, 1.0f / 15.0f);
}

void MusicGraphicsHal::setKeyCallback(KeyCallback callback) { _key_callback = std::move(callback); }

void MusicGraphicsHal::setTextCallback(TextCallback callback) { _text_callback = std::move(callback); }

#if MUSIC_USE_SDL
namespace {

std::uint32_t desktopKey(SDL_Keycode key)
{
    switch (key) {
        case SDLK_UP: return music_key::Up;
        case SDLK_DOWN: return music_key::Down;
        case SDLK_LEFT: return music_key::Left;
        case SDLK_RIGHT: return music_key::Right;
        case SDLK_RETURN:
        case SDLK_KP_ENTER: return music_key::Enter;
        case SDLK_ESCAPE: return music_key::Escape;
        case SDLK_TAB: return music_key::Tab;
        case SDLK_BACKSPACE: return music_key::Backspace;
        case SDLK_AUDIOPLAY: return music_key::PlayPause;
        case SDLK_AUDIOPREV: return music_key::Previous;
        case SDLK_AUDIONEXT: return music_key::Next;
        case SDLK_AUDIOMUTE: return music_key::Mute;
        case SDLK_VOLUMEDOWN: return music_key::VolumeDown;
        case SDLK_VOLUMEUP: return music_key::VolumeUp;
        case SDLK_KP_4: return music_key::Key4;
        case SDLK_KP_5: return music_key::Key5;
        case SDLK_KP_6: return music_key::Key6;
        case SDLK_KP_7: return music_key::Key7;
        case SDLK_KP_8: return music_key::Key8;
        default: return 0;
    }
}

}  // namespace
#endif

void MusicGraphicsHal::pollKeyboard()
{
#if MUSIC_USE_SDL
    if (!_desktop_keyboard) {
        return;
    }

    for (const SDL_Event& event : _desktop_keyboard->takeEvents()) {
        if (event.type == SDL_TEXTINPUT) {
            const std::string_view text(event.text.text);
            if (_text_callback) {
                _text_callback(text);
            }
            continue;
        }
        if (!_key_callback || (event.type != SDL_KEYDOWN && event.type != SDL_KEYUP)) {
            continue;
        }
        // The key dispatcher makes its own repeats, so OS auto-repeat is dropped.
        if (event.key.repeat) {
            continue;
        }
        const bool pressed = event.type == SDL_KEYDOWN;
        const SDL_Keycode sym = event.key.keysym.sym;
        std::uint32_t key = desktopKey(sym);
        if (key == 0 && sym >= ' ' && sym <= '~') {
            // Printable keys also arrive as text for Search; as keys they drive shortcuts.
            // A release reports the character its press did, even if Shift changed meanwhile.
            auto& pressed_character = _desktop_keyboard->pressed_characters[sym];
            if (pressed) {
                const bool shifted = (event.key.keysym.mod & KMOD_SHIFT) != 0;
                pressed_character = shifted && sym >= 'a' && sym <= 'z' ? static_cast<std::uint32_t>(sym - 'a' + 'A')
                                                                        : static_cast<std::uint32_t>(sym);
            }
            key = pressed_character;
        }
        if (key != 0) {
            _key_callback(key, pressed);
        }
    }
#endif
}

int MusicGraphicsHal::logicalWidth() const noexcept { return _logical_width; }

int MusicGraphicsHal::logicalHeight() const noexcept { return _logical_height; }

}  // namespace music
