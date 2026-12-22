#include "views/help_view.hpp"

#include "ui/widgets.hpp"

#include <algorithm>
#include <utility>

namespace music {
namespace {

using namespace ui::palette;
using ui::label;
using ui::panel;
using ui::layout::kMargin;
using ui::layout::kScreenHeight;
using ui::layout::kScreenWidth;

constexpr int kViewportY = ui::kPageTitleBottom + 4;
constexpr int kEdgeFade = 10;
constexpr int kViewportHeight = kScreenHeight - kViewportY;
constexpr int kContentRight = kScreenWidth - 14;  // leaves room for the scrollbar
constexpr int kKeyGap = 3;
constexpr int kColumnGap = 10;
constexpr int kMaxKeyColumn = 118;
constexpr int kRowPitch = 20;
constexpr int kWrapLinePitch = 17;
constexpr int kHeadingPitch = 18;
constexpr int kSectionGap = 6;
constexpr int kBottomPadding = 8;

constexpr int kScrollX = 312;
constexpr int kScrollY = kViewportY + 2;
constexpr int kScrollWidth = 3;
constexpr int kScrollHeight = kScreenHeight - kScrollY - 4;
constexpr int kScrollThumbMinHeight = 17;

int keysWidth(const HelpRow& row)
{
    int width = 0;
    for (const auto& key : row.keys) {
        width += ui::keycapWidth(key.c_str()) + kKeyGap;
    }
    return std::max(0, width - kKeyGap);
}

}  // namespace

HelpView::~HelpView() { onExit(); }

void HelpView::setContent(HelpContent content)
{
    _content = std::move(content);
    if (_root) {
        lv_obj_clean(_viewport);
        buildRows();
    }
}

void HelpView::onEnter(lv_obj_t* parent)
{
    if (_root || !parent) {
        return;
    }
    _root = panel(parent, 0, 0, kScreenWidth, kScreenHeight, kBackground, 0);

    ui::pageTitle(_root, _content.title.c_str());

    _viewport = panel(_root, 0, kViewportY, kScreenWidth, kViewportHeight, kBackground, 0);
    lv_obj_set_style_bg_opa(_viewport, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(_viewport, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(_viewport, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(_viewport, LV_SCROLLBAR_MODE_OFF);
    // Soft edges where rows scroll out of view.
    _top_fade = ui::edgeFade(_root, kViewportY, kEdgeFade, kBackground, true);
    _bottom_fade = ui::edgeFade(_root, kScreenHeight - kEdgeFade, kEdgeFade, kBackground, false);

    _scroll_track = panel(_root, kScrollX, kScrollY, kScrollWidth, kScrollHeight, kPanel, 2);
    _scroll_thumb = panel(_root, kScrollX, kScrollY, kScrollWidth, kScrollThumbMinHeight, kMuted, 2);
    buildRows();
}

void HelpView::buildRows()
{
    int key_column = 0;
    for (const auto& section : _content.sections) {
        for (const auto& row : section.rows) {
            key_column = std::max(key_column, keysWidth(row));
        }
    }
    key_column = std::min(key_column, kMaxKeyColumn);
    const int action_x = kMargin + key_column + kColumnGap;
    const int action_width = kContentRight - action_x;
    const int wrap_line_space = kWrapLinePitch - lv_font_get_line_height(font(FontFamily::Sans, FontSize::Px12));
    // Keycap text and action text share a baseline.
    const int text_offset = ui::labelYForCenter(FontSize::Px12, ui::kKeycapHeight);

    int y = 3;
    for (std::size_t s = 0; s < _content.sections.size(); ++s) {
        const auto& section = _content.sections[s];
        if (s != 0) {
            y += kSectionGap;
        }
        if (!section.heading.empty()) {
            lv_obj_t* heading =
                label(_viewport, kMargin, y + text_offset, kContentRight - kMargin, FontSize::Px12, kMuted);
            lv_label_set_text(heading, section.heading.c_str());
            y += kHeadingPitch;
        }
        for (const auto& row : section.rows) {
            int x = kMargin;
            for (const auto& key : row.keys) {
                x += ui::keycap(_viewport, x, y, key.c_str()) + kKeyGap;
            }
            lv_obj_t* action = label(_viewport, action_x, y + text_offset, action_width, FontSize::Px12, kPrimary);
            lv_label_set_long_mode(action, LV_LABEL_LONG_WRAP);
            lv_obj_set_height(action, LV_SIZE_CONTENT);
            lv_obj_set_style_text_line_space(action, wrap_line_space, 0);
            lv_label_set_text(action, row.action.c_str());
            lv_point_t extent{};
            lv_text_get_size(&extent, row.action.c_str(), font(FontFamily::Sans, FontSize::Px12), 0, wrap_line_space,
                             action_width, LV_TEXT_FLAG_NONE);
            const int line_height = lv_font_get_line_height(font(FontFamily::Sans, FontSize::Px12));
            const int lines = std::max(1, (extent.y + wrap_line_space) / (line_height + wrap_line_space));
            y += kRowPitch + (lines - 1) * kWrapLinePitch;
        }
    }
    // A spacer sets the scrollable height so the last row clears the bottom edge.
    panel(_viewport, 0, y, 1, kBottomPadding, kBackground, 0);

    lv_obj_scroll_to_y(_viewport, 0, LV_ANIM_OFF);
    lv_obj_update_layout(_viewport);
    _last_scroll_top = -1;
    _last_scroll_bottom = -1;
    refreshScrollbar();
}

void HelpView::onExit()
{
    if (_root) {
        lv_obj_delete(_root);
        _root = nullptr;
        _viewport = nullptr;
        _top_fade = nullptr;
        _bottom_fade = nullptr;
        _scroll_track = nullptr;
        _scroll_thumb = nullptr;
    }
}

void HelpView::scrollBy(int offset)
{
    if (_viewport) {
        lv_obj_scroll_by_bounded(_viewport, 0, -offset, LV_ANIM_ON);
    }
}

void HelpView::update()
{
    if (_viewport) {
        refreshScrollbar();
    }
}

void HelpView::refreshScrollbar()
{
    const std::int32_t top = lv_obj_get_scroll_top(_viewport);
    const std::int32_t bottom = lv_obj_get_scroll_bottom(_viewport);
    if (top == _last_scroll_top && bottom == _last_scroll_bottom) {
        return;
    }
    _last_scroll_top = top;
    _last_scroll_bottom = bottom;

    ui::setVisible(_top_fade, top > 0);
    ui::setVisible(_bottom_fade, bottom > 0);
    const std::int32_t range = top + bottom;
    ui::setVisible(_scroll_track, range > 0);
    ui::setVisible(_scroll_thumb, range > 0);
    if (range <= 0) {
        return;
    }
    const std::int32_t content_height = kViewportHeight + range;
    const std::int32_t thumb_height =
        std::clamp(kViewportHeight * kScrollHeight / content_height, kScrollThumbMinHeight, kScrollHeight);
    const std::int32_t travel = kScrollHeight - thumb_height;
    const std::int32_t thumb_y = kScrollY + std::clamp(top, 0, range) * travel / range;
    lv_obj_set_height(_scroll_thumb, thumb_height);
    lv_obj_set_y(_scroll_thumb, thumb_y);
}

}  // namespace music
