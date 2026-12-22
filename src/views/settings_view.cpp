#include "views/settings_view.hpp"

#include "audio/graphic_equalizer.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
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

// Equalizer layout in screen coordinates: the preamp column, a gap, then 10 band columns.
constexpr int kEqHeaderBaseline = 42;
constexpr int kPreampWidth = 28;
constexpr int kPreampGap = 6;
constexpr int kBandWidth = 26;
constexpr int kSliderTop = 52;
constexpr int kSliderBottom = 120;
constexpr int kSliderMid = (kSliderTop + kSliderBottom) / 2;
constexpr int kTrackWidth = 6;
constexpr int kBandLabelBaseline = 136;
constexpr int kHighlightTop = kSliderTop - 4;
constexpr int kHighlightBottom = kBandLabelBaseline + 5;

// Browse and App rows.
constexpr int kRowTop = 30;
constexpr int kRowHeight = 24;
constexpr int kRowPitch = 26;
// Four rows and a one-line note fit above the key hints; tabs with more rows scroll.
constexpr std::size_t kVisibleRows = 4;
constexpr int kScrollWidth = 3;
constexpr int kNoteBaseline(std::size_t rows) { return kRowTop + static_cast<int>(rows) * kRowPitch + 10; }
constexpr int kNoteLinePitch = 18;

int columnX(std::size_t column)
{
    return column == kEqPreampColumn ? kMargin
                                     : kMargin + kPreampWidth + kPreampGap + static_cast<int>(column - 1) * kBandWidth;
}

int columnWidth(std::size_t column) { return column == kEqPreampColumn ? kPreampWidth : kBandWidth; }

std::string signedDb(double value)
{
    char text[16];
    std::snprintf(text, sizeof(text), "%+.0f dB", value);
    return text;
}

lv_obj_t* layer(lv_obj_t* parent)
{
    lv_obj_t* object = panel(parent, 0, 0, kScreenWidth, kScreenHeight, kBackground, 0);
    lv_obj_set_style_bg_opa(object, LV_OPA_TRANSP, 0);
    return object;
}

}  // namespace

SettingsView::SettingsView(SettingsViewModel& view_model) : _view_model(view_model) {}
SettingsView::~SettingsView() { onExit(); }

void SettingsView::onEnter(lv_obj_t* parent)
{
    _root = panel(parent, 0, 0, kScreenWidth, kScreenHeight, kBackground, 0);

    _tabs = ui::tabs(
        _root, {SettingsViewModel::tabName(SettingsTab::Playback), SettingsViewModel::tabName(SettingsTab::Browse),
                SettingsViewModel::tabName(SettingsTab::App)});

    createEqualizer();
    createRows();
    refresh();
}

void SettingsView::createEqualizer()
{
    _equalizer = layer(_root);
    const int header_y12 = ui::labelYForBaseline(FontSize::Px12, kEqHeaderBaseline);
    _eq_state = label(_equalizer, kMargin, ui::labelYForBaseline(FontSize::Px14, kEqHeaderBaseline), 110,
                      FontSize::Px14, kPrimary);
    _eq_warning = label(_equalizer, 122, header_y12, 60, FontSize::Px12, kWarning);
    lv_label_set_text(_eq_warning, "May clip");
    const int right = columnX(kEqColumnCount - 1) + kBandWidth;
    _eq_detail = label(_equalizer, 184, header_y12, right - 184, FontSize::Px12, kSecondary);
    lv_obj_set_style_text_align(_eq_detail, LV_TEXT_ALIGN_RIGHT, 0);

    for (std::size_t i = 0; i < kEqColumnCount; ++i) {
        const int column_x = columnX(i);
        const int width = columnWidth(i);
        Band& band = _bands[i];
        band.highlight =
            panel(_equalizer, column_x, kHighlightTop, width, kHighlightBottom - kHighlightTop, kSelected, 6);
        band.track = panel(_equalizer, column_x + (width - kTrackWidth) / 2, kSliderTop, kTrackWidth,
                           kSliderBottom - kSliderTop, kPanel, 3);
        band.fill = panel(_equalizer, column_x + (width - kTrackWidth) / 2, kSliderMid, kTrackWidth, 1, kAccent, 3);
        band.label = label(_equalizer, column_x - 2, ui::labelYForBaseline(FontSize::Px12, kBandLabelBaseline),
                           width + 4, FontSize::Px12, kSecondary);
        lv_label_set_long_mode(band.label, LV_LABEL_LONG_CLIP);
        lv_obj_set_style_text_align(band.label, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_text(band.label, i == kEqPreampColumn ? "Pre" : audio::kEqBandLabels[i - 1]);
    }
    // The 0 dB line, drawn over the tracks, and a divider between the preamp and the bands.
    panel(_equalizer, kMargin, kSliderMid, right - kMargin, 1, kKeycap, 0);
    panel(_equalizer, kMargin + kPreampWidth + kPreampGap / 2, kSliderTop, 1, kSliderBottom - kSliderTop, kKeycap, 0);
    for (Band& band : _bands) {
        lv_obj_move_foreground(band.fill);
    }

    ui::keyHints(_equalizer, kMargin, {{"←→", "Band"}, {"↑↓", "Gain"}, {"Enter", "On/Off"}, {"R", "Reset"}});
}

void SettingsView::createRows()
{
    _rows_panel = layer(_root);
    for (std::size_t i = 0; i < _rows.size(); ++i) {
        Row& row = _rows[i];
        row.background = panel(_rows_panel, kMargin, kRowTop + static_cast<int>(i) * kRowPitch, kContentWidth,
                               kRowHeight, kSelected, 6);
        const int text_y = ui::labelYForCenter(FontSize::Px14, kRowHeight);
        row.name = label(row.background, 10, text_y, 150, FontSize::Px14, kSecondary);
        row.value = label(row.background, 140, text_y, kContentWidth - 150, FontSize::Px14, kSecondary);
        lv_obj_set_style_text_align(row.value, LV_TEXT_ALIGN_RIGHT, 0);
    }
    _scroll_track = panel(_rows_panel, kScreenWidth - kScrollWidth - 2, kRowTop, kScrollWidth,
                          static_cast<int>(kVisibleRows) * kRowPitch - (kRowPitch - kRowHeight), kPanel, 2);
    _scroll_thumb = panel(_rows_panel, kScreenWidth - kScrollWidth - 2, kRowTop, kScrollWidth, 10, kSecondary, 2);
    _note = label(_rows_panel, kMargin, ui::labelYForBaseline(FontSize::Px12, kNoteBaseline(2)), kContentWidth,
                  FontSize::Px12, kMuted);
    lv_label_set_long_mode(_note, LV_LABEL_LONG_WRAP);
    lv_obj_set_height(_note, LV_SIZE_CONTENT);
    lv_obj_set_style_text_line_space(
        _note, kNoteLinePitch - lv_font_get_line_height(font(FontFamily::Sans, FontSize::Px12)), 0);

    ui::keyHints(_rows_panel, kMargin, {{"↑↓", "Select"}, {"←→", "Change"}, {"Tab", "Next tab"}});
}

void SettingsView::onExit()
{
    if (_root) {
        lv_obj_delete(_root);
        _root = nullptr;
    }
}

void SettingsView::refresh()
{
    if (!_root) {
        return;
    }
    const auto active_tab = static_cast<std::size_t>(_view_model.tab());
    ui::selectTab(_tabs, active_tab);
    const bool equalizer = _view_model.equalizerOpen();
    setVisible(_equalizer, equalizer);
    setVisible(_rows_panel, !equalizer);
    if (equalizer) {
        refreshEqualizer();
    } else {
        refreshRows();
    }
}

void SettingsView::refreshEqualizer()
{
    const AppSettings& settings = _view_model.settings();
    const auto selected = _view_model.selectedColumn();
    lv_label_set_text(_eq_state, settings.eq_enabled ? "Equalizer On" : "Equalizer Off");
    lv_obj_set_style_text_color(_eq_state, lv_color_hex(settings.eq_enabled ? kPrimary : kMuted), 0);

    const std::string name =
        selected == kEqPreampColumn ? "Preamp" : std::string(audio::kEqBandLabels[selected - 1]) + " Hz";
    lv_label_set_text(_eq_detail, (name + "  " + signedDb(_view_model.columnGain(selected))).c_str());

    // Warn when preamp plus bands can push loud passages past full scale.
    const auto design =
        audio::designEqualizer(settings.eq_gains_db, audio::effectivePreampDb(settings), settings.eq_enabled, 48000.0);
    setVisible(_eq_warning, design.active && design.peak_db > 0.05);

    lv_label_set_text(_bands[kEqPreampColumn].label, settings.eq_auto_preamp ? "Auto" : "Pre");

    constexpr double kPixelsPerDb = (kSliderBottom - kSliderTop) / 2.0 / kEqMaxGainDb;
    for (std::size_t i = 0; i < kEqColumnCount; ++i) {
        Band& band = _bands[i];
        setVisible(band.highlight, i == selected);
        const int gain = _view_model.columnGain(i);
        // An automatic preamp below -12 dB fills its track to the end.
        const int shown_gain = std::min(std::abs(gain), kEqMaxGainDb);
        const int length = std::max(2, static_cast<int>(std::lround(shown_gain * kPixelsPerDb)));
        const int top = gain >= 0 ? kSliderMid - length + 1 : kSliderMid;
        lv_obj_set_y(band.fill, top);
        lv_obj_set_height(band.fill, length);
        // With EQ auto preamp on, the preamp follows the bands and reads as fixed.
        const bool fixed = i == kEqPreampColumn && settings.eq_auto_preamp;
        lv_obj_set_style_bg_color(band.fill, lv_color_hex(settings.eq_enabled && !fixed ? kAccent : kAccentDim), 0);
        lv_obj_set_style_text_color(band.label,
                                    lv_color_hex(i == selected ? kPrimary
                                                 : fixed       ? kMuted
                                                               : kSecondary),
                                    0);
    }
}

void SettingsView::refreshRows()
{
    const auto selected = _view_model.selectedRow();
    const std::size_t count = _view_model.rowCount();
    // Scroll just enough to keep the selected row in view.
    if (selected < _first_row) {
        _first_row = selected;
    } else if (selected >= _first_row + kVisibleRows) {
        _first_row = selected + 1 - kVisibleRows;
    }
    _first_row = std::min(_first_row, count > kVisibleRows ? count - kVisibleRows : 0);
    const bool scrolls = count > kVisibleRows;
    setVisible(_scroll_track, scrolls);
    setVisible(_scroll_thumb, scrolls);
    if (scrolls) {
        const int track = static_cast<int>(kVisibleRows) * kRowPitch - (kRowPitch - kRowHeight);
        const int thumb = track * static_cast<int>(kVisibleRows) / static_cast<int>(count);
        lv_obj_set_height(_scroll_thumb, thumb);
        lv_obj_set_y(_scroll_thumb, kRowTop + (track - thumb) * static_cast<int>(_first_row) /
                                                  static_cast<int>(count - kVisibleRows));
    }
    for (std::size_t slot = 0; slot < _rows.size(); ++slot) {
        const Row& row = _rows[slot];
        const std::size_t i = _first_row + slot;
        const bool visible = i < count;
        setVisible(row.background, visible);
        if (!visible) {
            continue;
        }
        // Like the track list: the selected row is bright; only it gets the faint panel.
        const bool chosen = i == selected;
        lv_obj_set_style_bg_opa(row.background, chosen ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_label_set_text(row.name, _view_model.rowName(i).c_str());
        const std::string value = chosen ? "← " + _view_model.rowValue(i) + " →" : _view_model.rowValue(i);
        lv_label_set_text(row.value, value.c_str());
        lv_obj_set_style_text_color(row.name, lv_color_hex(chosen ? kPrimary : kSecondary), 0);
        lv_obj_set_style_text_color(row.value, lv_color_hex(chosen ? kPrimary : kSecondary), 0);
    }
    lv_label_set_text(_note, _view_model.note().c_str());
    // The note follows the last row.
    lv_obj_set_y(_note, ui::labelYForBaseline(FontSize::Px12, kNoteBaseline(std::min(count, kVisibleRows))));
}

}  // namespace music
