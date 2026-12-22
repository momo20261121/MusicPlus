#include "views/menu_view.hpp"

#include "ui/widgets.hpp"

#include <algorithm>

namespace music {
namespace {

using namespace ui::palette;
using ui::layout::kScreenHeight;
using ui::layout::kScreenWidth;

constexpr int kCardWidth = 216;
constexpr int kPadding = 6;
constexpr int kTitleHeight = 24;
constexpr int kRowHeight = 26;
constexpr int kRowPitch = 28;
constexpr int kTextInset = 10;
constexpr int kStatusBarBottom = 22;
constexpr std::size_t kVisibleRows = 4;
constexpr int kScrollWidth = 3;
constexpr int kScrollGap = 3;  // between a scrolling menu's rows and its scrollbar

}  // namespace

MenuView::~MenuView() { hide(); }

void MenuView::show(lv_obj_t* parent, const std::string& title, const std::vector<std::string>& items,
                    std::size_t selected)
{
    hide();
    _scrim = ui::panel(parent, 0, 0, kScreenWidth, kScreenHeight, 0x000000, 0);
    lv_obj_set_style_bg_opa(_scrim, LV_OPA_50, 0);

    _items = items;
    _first = 0;
    const int row_count = static_cast<int>(std::min(items.size(), kVisibleRows));
    const int card_height = kPadding + kTitleHeight + row_count * kRowPitch - (kRowPitch - kRowHeight) + kPadding;
    // Centred in the space below the status bar.
    const int card_y = kStatusBarBottom + (kScreenHeight - kStatusBarBottom - card_height) / 2;
    lv_obj_t* card =
        ui::panel(_scrim, (kScreenWidth - kCardWidth) / 2, std::max(0, card_y), kCardWidth, card_height, kPanel, 10);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(kKeycap), 0);

    const int inner_width = kCardWidth - 2 * kPadding;
    lv_obj_t* heading =
        ui::label(card, kPadding + kTextInset, kPadding + ui::labelYForCenter(FontSize::Px12, kTitleHeight),
                  inner_width - 2 * kTextInset, FontSize::Px12, kMuted);
    lv_label_set_text(heading, title.c_str());

    // A scrolling menu narrows its rows so the selected one stops short of the scrollbar.
    const bool scrolls = items.size() > kVisibleRows;
    const int scroll_x = kCardWidth - kPadding / 2 - kScrollWidth - 1;
    const int row_width = scrolls ? scroll_x - kScrollGap - kPadding : inner_width;
    _rows.clear();
    for (int index = 0; index < row_count; ++index) {
        Row row;
        row.background = ui::panel(card, kPadding, kPadding + kTitleHeight + index * kRowPitch, row_width, kRowHeight,
                                   kMenuSelected, 6);
        row.label = ui::label(row.background, kTextInset, ui::labelYForCenter(FontSize::Px14, kRowHeight),
                              row_width - 2 * kTextInset, FontSize::Px14, kPrimary);
        _rows.push_back(row);
    }
    _scroll_thumb = nullptr;
    if (scrolls) {
        _scroll_track_top = kPadding + kTitleHeight;
        _scroll_track_height = row_count * kRowPitch - (kRowPitch - kRowHeight);
        ui::panel(card, scroll_x, _scroll_track_top, kScrollWidth, _scroll_track_height, kKeycap, 2);
        _scroll_thumb = ui::panel(card, scroll_x, _scroll_track_top, kScrollWidth, 10, kSecondary, 2);
    }
    select(std::min(selected, items.size() - 1));
}

void MenuView::hide()
{
    if (_scrim && lv_obj_is_valid(_scrim)) {
        lv_obj_delete(_scrim);
    }
    _scrim = nullptr;
    _rows.clear();
    _items.clear();
    _scroll_thumb = nullptr;
}

void MenuView::select(std::size_t index)
{
    // Scroll just enough to keep the selection in view.
    if (index < _first) {
        _first = index;
    } else if (index >= _first + _rows.size()) {
        _first = index + 1 - _rows.size();
    }
    if (_scroll_thumb) {
        const int thumb = _scroll_track_height * static_cast<int>(_rows.size()) / static_cast<int>(_items.size());
        lv_obj_set_height(_scroll_thumb, thumb);
        lv_obj_set_y(_scroll_thumb, _scroll_track_top + (_scroll_track_height - thumb) * static_cast<int>(_first) /
                                                            static_cast<int>(_items.size() - _rows.size()));
    }
    for (std::size_t row = 0; row < _rows.size(); ++row) {
        lv_label_set_text(_rows[row].label, _items[_first + row].c_str());
        const bool selected = _first + row == index;
        lv_obj_set_style_bg_opa(_rows[row].background, selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(_rows[row].label, lv_color_hex(selected ? kPrimary : kSecondary), 0);
    }
}

}  // namespace music
