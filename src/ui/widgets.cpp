#include "ui/widgets.hpp"

#include <algorithm>
#include <cmath>

namespace music::ui {
namespace {

const lv_font_t* sans(FontSize size) { return font(FontFamily::Sans, size); }

constexpr int kKeycapPadding = 4;
constexpr int kKeycapMinWidth = 16;
constexpr int kHintKeyGap = 4;
constexpr int kHintPairGap = 9;

}  // namespace

int baselineFromTop(FontSize size)
{
    const lv_font_t* text_font = sans(size);
    return lv_font_get_line_height(text_font) - text_font->base_line;
}

// Latin capital height is about 0.72 em in Noto Sans.
float capHeight(FontSize size) { return static_cast<float>(size) * 0.72f; }

int labelYForBaseline(FontSize size, int baseline) { return baseline - baselineFromTop(size); }

int labelYForCenter(FontSize size, int box_height)
{
    const float caps_center = static_cast<float>(baselineFromTop(size)) - capHeight(size) / 2.0f;
    return static_cast<int>(std::lround(static_cast<float>(box_height) / 2.0f - caps_center));
}

int textWidth(const char* text, FontSize size)
{
    lv_point_t extent{};
    lv_text_get_size(&extent, text, sans(size), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return extent.x;
}

lv_obj_t* panel(lv_obj_t* parent, int x, int y, int width, int height, std::uint32_t color, int radius)
{
    lv_obj_t* object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, width, height);
    lv_obj_set_style_bg_color(object, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(object, radius, 0);
    return object;
}

lv_obj_t* label(lv_obj_t* parent, int x, int y, int width, FontSize size, std::uint32_t color)
{
    lv_obj_t* object = lv_label_create(parent);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_width(object, width);
    lv_obj_set_height(object, lv_font_get_line_height(sans(size)));
    lv_label_set_long_mode(object, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(object, sans(size), 0);
    lv_obj_set_style_text_color(object, lv_color_hex(color), 0);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE);
    return object;
}

void setVisible(lv_obj_t* object, bool visible)
{
    if (visible) {
        lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
    }
}

int keycapWidth(const char* text)
{
    return std::max(kKeycapMinWidth, textWidth(text, FontSize::Px12) + 2 * kKeycapPadding);
}

int keycap(lv_obj_t* parent, int x, int y, const char* text)
{
    const int width = keycapWidth(text);
    lv_obj_t* cap = panel(parent, x, y, width, kKeycapHeight, palette::kKeycap, 4);
    lv_obj_t* name =
        label(cap, 0, labelYForCenter(FontSize::Px12, kKeycapHeight), width, FontSize::Px12, palette::kPrimary);
    lv_label_set_long_mode(name, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(name, text);
    return width;
}

lv_obj_t* keyHints(lv_obj_t* parent, int x, std::initializer_list<std::pair<const char*, const char*>> hints)
{
    // Keycap text and action text share the footer baseline.
    const int cap_y =
        layout::kFooterBaseline - (labelYForCenter(FontSize::Px12, kKeycapHeight) + baselineFromTop(FontSize::Px12));
    const int row_y = cap_y;
    lv_obj_t* row =
        panel(parent, x, row_y, layout::kScreenWidth - x, layout::kScreenHeight - row_y, palette::kBackground, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    const int text_y = labelYForBaseline(FontSize::Px12, layout::kFooterBaseline) - row_y;
    int cursor = 0;
    for (const auto& [key, action] : hints) {
        cursor += keycap(row, cursor, 0, key) + kHintKeyGap;
        const int width = textWidth(action, FontSize::Px12);
        lv_label_set_text(label(row, cursor, text_y, width + 2, FontSize::Px12, palette::kSecondary), action);
        cursor += width + kHintPairGap;
    }
    return row;
}

namespace {

constexpr int kTitleUnderlineWidth = 42;
constexpr int kTabGap = 14;

lv_obj_t* titleUnderline(lv_obj_t* parent, int x, int width)
{
    return panel(parent, x, kPageTitleBottom - 2, width, 2, palette::kAccent, 0);
}

}  // namespace

lv_obj_t* pageTitle(lv_obj_t* parent, const char* text)
{
    lv_obj_t* title = label(parent, layout::kMargin, labelYForBaseline(FontSize::Px14, layout::kHeaderBaseline),
                            layout::kHeaderRight - layout::kMargin, FontSize::Px14, palette::kPrimary);
    lv_label_set_text(title, text);
    titleUnderline(parent, layout::kMargin, kTitleUnderlineWidth);
    return title;
}

Tabs tabs(lv_obj_t* parent, std::initializer_list<const char*> names)
{
    Tabs result;
    int x = layout::kMargin;
    for (const char* name : names) {
        const int width = textWidth(name, FontSize::Px14);
        lv_obj_t* tab = label(parent, x, labelYForBaseline(FontSize::Px14, layout::kHeaderBaseline), width + 2,
                              FontSize::Px14, palette::kMuted);
        lv_label_set_text(tab, name);
        result.labels.push_back(tab);
        x += width + kTabGap;
    }
    result.underline = titleUnderline(parent, layout::kMargin, kTitleUnderlineWidth);
    return result;
}

void selectTab(const Tabs& tabs, std::size_t index)
{
    for (std::size_t i = 0; i < tabs.labels.size(); ++i) {
        lv_obj_set_style_text_color(tabs.labels[i], lv_color_hex(i == index ? palette::kPrimary : palette::kMuted), 0);
    }
    if (index < tabs.labels.size()) {
        lv_obj_t* tab = tabs.labels[index];
        lv_obj_update_layout(tab);
        lv_obj_set_x(tabs.underline, lv_obj_get_x(tab));
        lv_obj_set_width(tabs.underline, std::min(kTitleUnderlineWidth, lv_obj_get_width(tab) - 2));
    }
}

lv_obj_t* edgeFade(lv_obj_t* parent, int y, int height, std::uint32_t color, bool fade_down)
{
    lv_obj_t* fade = panel(parent, 0, y, layout::kScreenWidth, height, color, 0);
    lv_obj_set_style_bg_grad_color(fade, lv_color_hex(color), 0);
    lv_obj_set_style_bg_grad_dir(fade, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_main_opa(fade, fade_down ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_grad_opa(fade, fade_down ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
    return fade;
}

lv_obj_t* topFade(lv_obj_t* parent, lv_color_t color)
{
    constexpr int kFadeHeight = 28;
    lv_obj_t* fade = panel(parent, 0, 0, layout::kScreenWidth, kFadeHeight, 0, 0);
    lv_obj_set_style_bg_grad_dir(fade, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_main_opa(fade, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_grad_opa(fade, LV_OPA_TRANSP, 0);
    // Solid behind the status bar text, then fading out below it.
    lv_obj_set_style_bg_main_stop(fade, 150, 0);
    lv_obj_set_style_bg_grad_stop(fade, 255, 0);
    setTopFadeColor(fade, color);
    setTopFadeScroll(fade, 0);
    return fade;
}

void setTopFadeColor(lv_obj_t* fade, lv_color_t color)
{
    lv_obj_set_style_bg_color(fade, color, 0);
    lv_obj_set_style_bg_grad_color(fade, color, 0);
}

void setTopFadeScroll(lv_obj_t* fade, int scroll_y)
{
    // Fade in over the first 16 px of scrolling so the resting layout is untouched.
    const int opacity = std::clamp(scroll_y * 16, 0, 255);
    lv_obj_set_style_opa(fade, static_cast<lv_opa_t>(opacity), 0);
    setVisible(fade, opacity > 0);
}

}  // namespace music::ui
