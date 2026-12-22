#include "views/search_view.hpp"

#include "ui/widgets.hpp"

#include <algorithm>
#include <iterator>
#include <string>

namespace music {
namespace {

using namespace ui::palette;
using ui::label;
using ui::panel;
using ui::setVisible;
using ui::layout::kMargin;
using ui::layout::kScreenHeight;
using ui::layout::kScreenWidth;

constexpr int kContentWidth = kScreenWidth - 2 * kMargin;
constexpr int kQueryY = ui::kPageTitleBottom + 4;
constexpr int kQueryHeight = 28;
constexpr int kQueryPadding = 9;
constexpr int kRowTop = kQueryY + kQueryHeight + 4;
constexpr int kRowPitch = 35;
constexpr int kRowHeight = 33;
constexpr int kTitleBaseline = 14;
constexpr int kDetailBaseline = 28;
constexpr int kEmptyCenterY = 106;

const char* placeholder(std::size_t field)
{
    static constexpr const char* texts[] = {"Search all fields", "Search titles", "Search artists", "Search albums"};
    return texts[std::min(field, std::size(texts) - 1)];
}

}  // namespace

SearchView::SearchView(SearchViewModel& view_model) : _view_model(view_model) {}
SearchView::~SearchView() { onExit(); }

void SearchView::onEnter(lv_obj_t* parent)
{
    _root = panel(parent, 0, 0, kScreenWidth, kScreenHeight, kBackground, 0);
    ui::pageTitle(_root, "Search");
    const int count_x = kMargin + ui::textWidth("Search", FontSize::Px14) + 10;
    _count = label(_root, count_x, ui::labelYForBaseline(FontSize::Px12, ui::layout::kHeaderBaseline),
                   ui::layout::kHeaderRight - count_x, FontSize::Px12, kMuted);

    _box = panel(_root, kMargin, kQueryY, kContentWidth, kQueryHeight, kPanel, 6);
    _query = lv_textarea_create(_box);
    lv_obj_remove_style_all(_query);
    lv_obj_set_pos(_query, 0, 0);
    lv_obj_set_height(_query, kQueryHeight);
    lv_textarea_set_one_line(_query, true);
    lv_textarea_set_cursor_click_pos(_query, false);
    lv_obj_remove_flag(_query, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_text_color(_query, lv_color_hex(kPrimary), 0);
    lv_obj_set_style_text_color(_query, lv_color_hex(kMuted), LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_text_font(_query, font(FontFamily::Sans, FontSize::Px14), 0);
    lv_obj_set_style_pad_left(_query, kQueryPadding, 0);
    lv_obj_set_style_pad_top(_query, ui::labelYForCenter(FontSize::Px14, kQueryHeight), 0);
    lv_obj_set_scrollbar_mode(_query, LV_SCROLLBAR_MODE_OFF);
    // A thin blinking accent caret.
    lv_obj_set_style_border_side(_query, LV_BORDER_SIDE_LEFT, LV_PART_CURSOR);
    lv_obj_set_style_border_width(_query, 1, LV_PART_CURSOR);
    lv_obj_set_style_border_color(_query, lv_color_hex(kAccent), LV_PART_CURSOR);
    lv_obj_set_style_border_opa(_query, LV_OPA_COVER, LV_PART_CURSOR);
    lv_obj_set_style_anim_duration(_query, 500, LV_PART_CURSOR);
    lv_obj_add_state(_query, LV_STATE_FOCUSED);

    // [Tab] and the current field sit at the right end of the box.
    _field_group = panel(_box, 0, (kQueryHeight - ui::kKeycapHeight) / 2, 0, ui::kKeycapHeight, kPanel, 0);
    lv_obj_set_style_bg_opa(_field_group, LV_OPA_TRANSP, 0);

    for (std::size_t i = 0; i < _rows.size(); ++i) {
        auto& row = _rows[i];
        row.background =
            panel(_root, kMargin, kRowTop + static_cast<int>(i) * kRowPitch, kContentWidth, kRowHeight, kSelected, 6);
        row.title = label(row.background, kQueryPadding, ui::labelYForBaseline(FontSize::Px14, kTitleBaseline),
                          kContentWidth - 2 * kQueryPadding, FontSize::Px14, kPrimary);
        row.detail = label(row.background, kQueryPadding, ui::labelYForBaseline(FontSize::Px12, kDetailBaseline),
                           kContentWidth - 2 * kQueryPadding, FontSize::Px12, kSecondary);
    }
    _status = label(_root, kMargin, kEmptyCenterY + ui::labelYForCenter(FontSize::Px12, 0), kContentWidth,
                    FontSize::Px12, kMuted);
    lv_obj_set_style_text_align(_status, LV_TEXT_ALIGN_CENTER, 0);
    _shown_field = static_cast<std::size_t>(-1);
    refresh();
}

void SearchView::onExit()
{
    if (_root) {
        lv_obj_delete(_root);
        _root = nullptr;
    }
}

void SearchView::refreshField()
{
    const auto field = _view_model.fieldIndex();
    if (field == _shown_field) {
        return;
    }
    _shown_field = field;
    lv_obj_clean(_field_group);
    const char* name = _view_model.fieldName();
    const int key_width = ui::keycap(_field_group, 0, 0, "Tab");
    const int name_width = ui::textWidth(name, FontSize::Px12);
    lv_obj_t* name_label = label(_field_group, key_width + 5, ui::labelYForCenter(FontSize::Px12, ui::kKeycapHeight),
                                 name_width + 2, FontSize::Px12, kSecondary);
    lv_label_set_text(name_label, name);
    const int group_width = key_width + 5 + name_width + 2;
    lv_obj_set_width(_field_group, group_width);
    lv_obj_set_x(_field_group, kContentWidth - 6 - group_width);
    lv_obj_set_width(_query, kContentWidth - 6 - group_width - 6);
    lv_textarea_set_placeholder_text(_query, placeholder(field));
}

void SearchView::refresh()
{
    if (!_root) {
        return;
    }
    const auto count = _view_model.resultCount();
    const auto selected = _view_model.selectedIndex();
    const std::string& query = _view_model.query();
    if (query != lv_textarea_get_text(_query)) {
        lv_textarea_set_text(_query, query.c_str());
        lv_textarea_set_cursor_pos(_query, LV_TEXTAREA_CURSOR_LAST);
    }
    refreshField();

    _top = std::min(_top, selected);
    if (selected >= _top + _rows.size()) {
        _top = selected - _rows.size() + 1;
    }
    for (std::size_t i = 0; i < _rows.size(); ++i) {
        const auto& row = _rows[i];
        const Track* track = _view_model.resultAt(_top + i);
        setVisible(row.background, track != nullptr);
        if (!track) {
            continue;
        }
        const bool is_selected = _top + i == selected;
        lv_obj_set_style_bg_opa(row.background, is_selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(row.title, lv_color_hex(is_selected ? kPrimary : kSecondary), 0);
        lv_obj_set_style_text_color(row.detail, lv_color_hex(is_selected ? kSecondary : kMuted), 0);
        lv_label_set_text(row.title, track->title.empty() ? "Unknown Title" : track->title.c_str());
        std::string detail = track->artist.empty() ? "Unknown Artist" : track->artist;
        if (!track->album.empty()) {
            detail += "  ·  " + track->album;
        }
        lv_label_set_text(row.detail, detail.c_str());
    }

    const bool blank = query.find_first_not_of(' ') == std::string::npos;
    if (count != 0) {
        lv_label_set_text_fmt(_count, "%zu of %zu", selected + 1, count);
    } else {
        lv_label_set_text(_count, "");
    }
    lv_label_set_text(_status, count != 0 ? "" : blank ? "Type to search your library" : "No matching tracks");
}

}  // namespace music
