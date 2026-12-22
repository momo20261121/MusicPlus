#pragma once

#include "assets/font_assets.hpp"

#include <cstdint>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#include <lvgl.h>

// Shared building blocks for the dark pages added by Music+ (Settings, Search, Help, and menus).
// They follow the original browser's minimal style: text, not boxes. A selection is brighter
// text on a faint neutral panel, and the accent appears only as small marks (the title
// underline, levels, the playing dot), as in the original.
namespace music::ui {

namespace palette {
constexpr std::uint32_t kBackground = 0x181b1f;  // defaultPageTheme().background
constexpr std::uint32_t kPanel = 0x262a30;
constexpr std::uint32_t kSelected = 0x2c2f35;  // a faint lift, like the playback bubble
constexpr std::uint32_t kKeycap = 0x33383f;
constexpr std::uint32_t kPrimary = 0xf6f6f7;    // defaultPageTheme().primary_text
constexpr std::uint32_t kSecondary = 0xc4c7cc;  // defaultPageTheme().secondary_text
constexpr std::uint32_t kMuted = 0x8d939b;
constexpr std::uint32_t kAccent = 0x3fcc75;  // defaultPageTheme().accent
constexpr std::uint32_t kAccentDim = 0x4f6b5c;
constexpr std::uint32_t kMenuSelected = 0x3a3e45;  // a selection on a kPanel card
constexpr std::uint32_t kWarning = 0xf2c14e;
}  // namespace palette

namespace layout {
constexpr int kScreenWidth = 320;
constexpr int kScreenHeight = 170;
constexpr int kMargin = 12;
// The status bar's text baseline. Page headers share it so the top row reads as one line.
constexpr int kHeaderBaseline = 16;
// Header text (titles and Settings tabs) must end left of this so it clears the status bar
// when the battery reads 100%.
constexpr int kHeaderRight = 170;
// Footer key hints sit on this baseline, clear of the bottom edge.
constexpr int kFooterBaseline = 162;
}  // namespace layout

// Noto Sans reserves room for CJK glyphs, so its line box is much taller than its Latin text.
// How far below a label's top its text baseline sits.
int baselineFromTop(FontSize size);
// The height of Latin capitals.
float capHeight(FontSize size);
// Returns the label y that puts the text baseline at `baseline` in parent coordinates.
int labelYForBaseline(FontSize size, int baseline);
// Returns the label y that visually centers Latin capitals in a box of `box_height`.
int labelYForCenter(FontSize size, int box_height);
int textWidth(const char* text, FontSize size);

lv_obj_t* panel(lv_obj_t* parent, int x, int y, int width, int height, std::uint32_t color, int radius);
// A single-line label whose line box is exactly one font line tall; long text ends with "...".
lv_obj_t* label(lv_obj_t* parent, int x, int y, int width, FontSize size, std::uint32_t color);
void setVisible(lv_obj_t* object, bool visible);

// Header tabs in the page title's style: plain words on the status bar's baseline, the
// selected one bright and underlined like a title, the others muted.
struct Tabs {
    std::vector<lv_obj_t*> labels;
    lv_obj_t* underline = nullptr;
};
Tabs tabs(lv_obj_t* parent, std::initializer_list<const char*> names);
void selectTab(const Tabs& tabs, std::size_t index);

// A keycap chip such as [Enter]. Returns its width.
constexpr int kKeycapHeight = 16;
int keycapWidth(const char* text);
int keycap(lv_obj_t* parent, int x, int y, const char* text);

// A row of hints such as [↑↓] Select  [Enter] Play, drawn on the footer baseline.
// Each pair is {key, action}. Returns the row container.
lv_obj_t* keyHints(lv_obj_t* parent, int x, std::initializer_list<std::pair<const char*, const char*>> hints);

// A page title on the status bar's baseline with the original info pages' short accent underline.
lv_obj_t* pageTitle(lv_obj_t* parent, const char* text);
constexpr int kPageTitleBottom = 25;  // below the accent underline

// A vertical gradient from `color` to transparent (or the reverse when `fade_down` is false).
lv_obj_t* edgeFade(lv_obj_t* parent, int y, int height, std::uint32_t color, bool fade_down);

// A gradient strip at the top of a scrolling page that keeps scrolled content from running into
// the status bar. It stays hidden until the page scrolls; call setTopFadeScroll() as it moves.
lv_obj_t* topFade(lv_obj_t* parent, lv_color_t color);
void setTopFadeColor(lv_obj_t* fade, lv_color_t color);
void setTopFadeScroll(lv_obj_t* fade, int scroll_y);

}  // namespace music::ui
