#include "views/track_list_view.hpp"

#include "assets/font_assets.hpp"
#include "assets/runtime_assets.hpp"
#include "ui/widgets.hpp"

#include <widget/select_menu/smooth_selector.hpp>

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <utility>
#include <vector>

namespace music {
namespace {

using smooth_ui_toolkit::lvgl_cpp::Container;
using smooth_ui_toolkit::lvgl_cpp::Image;
using smooth_ui_toolkit::lvgl_cpp::Label;
using smooth_ui_toolkit::lvgl_cpp::Object;

constexpr int kScreenWidth = 320;
constexpr int kScreenHeight = 170;
constexpr int kHeaderX = 17;
constexpr int kHeaderY = 15;
constexpr int kCoverSize = 58;
constexpr int kTrackStartY = 88;
// Without a cover the header is just the title and subtitle, and the tracks start higher.
constexpr int kCompactTitleY = 4;
constexpr int kCompactSubtitleY = 30;
constexpr int kCompactTrackStartY = 56;
// With header buttons, the title and subtitle move up to make room for them beside the cover:
// the title's capitals start level with the cover's top, and the subtitle's descenders end
// clear of the buttons, whose bottom is level with the cover's.
constexpr int kButtonTitleY = 7;
constexpr int kButtonSubtitleY = 30;
constexpr int kButtonY = 55;
constexpr int kButtonHeight = 19;
constexpr int kButtonPadding = 8;
constexpr int kButtonGap = 6;
constexpr int kButtonIconGap = 5;
constexpr int kRowSelectorHeight = 20;
constexpr int kRowPitch = 27;
constexpr int kFooterGap = 14;
constexpr int kCameraPadding = 10;
// Room kept under the selected row: a small margin, or room for the action bar.
constexpr int kPlainBottomMargin = 14;
constexpr int kActionBarBottomMargin = 40;
constexpr int kScrollX = 312;
constexpr int kScrollY = 21;
constexpr int kScrollWidth = 3;
constexpr int kScrollHeight = 128;
constexpr int kScrollThumbMinHeight = 17;
constexpr int kCursorSize = 25;
constexpr int kPlayingDotSize = 4;
// The playback bubble over key 8 (screen x 272), centred on the action bar's icons (y 149).
constexpr int kBubbleWidth = 44;
constexpr int kBubbleHeight = 30;
constexpr int kBubbleX = 272 - kBubbleWidth / 2;
constexpr int kBubbleY = 149 - kBubbleHeight / 2;
constexpr int kBubbleBarsX = (kBubbleWidth - 27) / 2;  // six 2 px bars, 5 px apart
constexpr int kBubbleBarMax = 18;

lv_color_t lvColor(ui::Color color) { return lv_color_make(color.red, color.green, color.blue); }

ui::Color mix(ui::Color first, ui::Color second, float amount)
{
    const auto channel = [amount](std::uint8_t a, std::uint8_t b) {
        return static_cast<std::uint8_t>(std::lround(a + (b - a) * amount));
    };
    return {channel(first.red, second.red), channel(first.green, second.green), channel(first.blue, second.blue)};
}

void prepareObject(Object& object)
{
    object.setBorderWidth(0);
    object.setShadowWidth(0);
    object.setPaddingAll(0);
    object.removeFlag(LV_OBJ_FLAG_SCROLLABLE);
    object.removeFlag(LV_OBJ_FLAG_CLICKABLE);
}

int textWidth(const std::string& text, const lv_font_t* text_font)
{
    lv_point_t size{};
    lv_text_get_size(&size, text.c_str(), text_font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return size.x;
}

int trackRowContentHeight() { return lv_font_get_line_height(font(FontFamily::Sans, FontSize::Px14)); }

// The number column fits "99" and widens for numbers such as "2-07" or "1000"; titles follow it.
constexpr int kNumberX = 17;
constexpr int kNumberMinWidth = 22;
constexpr int kNumberGap = 3;
constexpr int kTitleRight = 238;  // titles end here, before the duration

int numberColumnWidth(const std::vector<TrackRow>& rows)
{
    int width = kNumberMinWidth;
    for (const TrackRow& row : rows) {
        width = std::max(width, textWidth(row.number, font(FontFamily::Sans, FontSize::Px12)) + 1);
    }
    return width;
}

int titleX(int number_width) { return kNumberX + number_width + kNumberGap; }

constexpr int kDetailGap = 6;
constexpr int kDetailMinWidth = 24;  // narrower than this, the detail is left out

// Where a row's title ends and its detail (such as the artist) goes. The title keeps all the room
// it needs; the detail takes what is left and is cut short with "…".
struct RowText {
    int title_width = 0;   // shown title width
    int detail_x = 0;      // relative to the row
    int detail_width = 0;  // 0 hides the detail
    int text_end = 0;      // where the visible text ends, for the selection
};

RowText rowText(const std::string& title, const std::string& detail, int title_x)
{
    RowText text;
    const int room = kTitleRight - title_x;
    text.title_width = std::min(textWidth(title, font(FontFamily::Sans, FontSize::Px14)) + 1, room);
    text.text_end = title_x + text.title_width;
    text.detail_x = text.text_end + kDetailGap;
    const int detail_room = kTitleRight - text.detail_x;
    if (!detail.empty() && detail_room >= kDetailMinWidth) {
        text.detail_width = std::min(textWidth(detail, font(FontFamily::Sans, FontSize::Px12)) + 2, detail_room);
        text.text_end = text.detail_x + text.detail_width;
    }
    return text;
}

}  // namespace

int TrackListView::pageRows(Style style)
{
    const int bottom = style == Style::WithActionBar ? kActionBarBottomMargin : kPlainBottomMargin;
    return std::max(1, (kScreenHeight - bottom) / kRowPitch);
}

class TrackListView::TrackMenu final : public smooth_ui_toolkit::SmoothSelectorMenu {
private:
    struct Row {
        Row(Container& parent, const TrackRow& row, ui::PageTheme theme, int number_width)
            : container(std::make_unique<Container>(parent.raw_ptr())),
              playing_dot(std::make_unique<Container>(container->raw_ptr())),
              number(std::make_unique<Label>(container->raw_ptr())),
              title(std::make_unique<Label>(container->raw_ptr())),
              detail(std::make_unique<Label>(container->raw_ptr())),
              duration(std::make_unique<Label>(container->raw_ptr())),
              key(row.key),
              dimmed(row.dimmed)
        {
            prepareObject(*container);
            container->setSize(294, trackRowContentHeight());
            container->setBgOpa(LV_OPA_TRANSP);

            prepareObject(*playing_dot);
            playing_dot->setSize(kPlayingDotSize, kPlayingDotSize);
            playing_dot->setPos(7, (trackRowContentHeight() - kPlayingDotSize) / 2);
            playing_dot->setRadius(LV_RADIUS_CIRCLE);
            playing_dot->setBgColor(lvColor(theme.accent));

            number->setPos(kNumberX, 2);
            number->setTextFont(font(FontFamily::Sans, FontSize::Px12));
            number->setTextColor(lvColor(theme.secondary_text));

            title->setLongMode(LV_LABEL_LONG_DOT);
            title->setTextFont(font(FontFamily::Sans, FontSize::Px14));
            detail->setLongMode(LV_LABEL_LONG_DOT);
            detail->setTextFont(font(FontFamily::Sans, FontSize::Px12));
            detail->setTextColor(lvColor(theme.secondary_text));
            detail->setHidden(true);
            duration->setPos(244, 2);
            duration->setSize(43, LV_SIZE_CONTENT);
            duration->setTextAlign(LV_TEXT_ALIGN_RIGHT);
            duration->setTextFont(font(FontFamily::Sans, FontSize::Px12));
            duration->setTextColor(lvColor(theme.secondary_text));
            layout(number_width);
            set(row);
        }

        // Sizes the number column and moves the title after it.
        void layout(int width)
        {
            if (width == number_width) {
                return;
            }
            number_width = width;
            number->setSize(number_width, LV_SIZE_CONTENT);
            title->setPos(titleX(number_width), 0);
            placeText();
        }

        // Sizes the title to its text and fits the detail after it.
        void placeText()
        {
            title_overflows = textWidth(shown_title, font(FontFamily::Sans, FontSize::Px14)) > titleWidth();
            const RowText text = rowText(shown_title, shown_detail, titleX(number_width));
            // A scrolling title needs the whole width.
            title->setSize(scrolling ? titleWidth() : text.title_width, trackRowContentHeight());
            const bool show_detail = text.detail_width > 0 && !scrolling;
            detail->setHidden(!show_detail);
            if (show_detail) {
                detail->setPos(text.detail_x, 2);
                // One line: a fixed height makes a long artist end in "…" instead of wrapping.
                detail->setSize(text.detail_width, lv_font_get_line_height(font(FontFamily::Sans, FontSize::Px12)));
            }
        }

        int titleWidth() const { return kTitleRight - titleX(number_width); }

        // Changes only what differs, so a row that stays the same keeps its scrolling title.
        void set(const TrackRow& row)
        {
            key = row.key;
            dimmed = row.dimmed;
            if (row.number != shown_number) {
                shown_number = row.number;
                number->setText(shown_number);
            }
            if (row.duration != shown_duration) {
                shown_duration = row.duration;
                duration->setText(shown_duration);
            }
            if (row.title != shown_title || row.detail != shown_detail) {
                shown_title = row.title;
                shown_detail = row.detail;
                scrolling = false;
                title->setLongMode(LV_LABEL_LONG_MODE_DOTS);
                title->setText(shown_title);
                detail->setText(shown_detail);
                placeText();
            }
        }

        void setSelected(bool selected)
        {
            lv_obj_set_style_opa(container->raw_ptr(), dimmed && !selected ? LV_OPA_50 : LV_OPA_COVER, LV_PART_MAIN);
            const bool should_scroll = selected && title_overflows;
            if (scrolling == should_scroll) {
                return;
            }
            scrolling = should_scroll;
            title->setLongMode(scrolling ? LV_LABEL_LONG_MODE_SCROLL_CIRCULAR : LV_LABEL_LONG_MODE_DOTS);
            placeText();
        }

        std::unique_ptr<Container> container;
        std::unique_ptr<Container> playing_dot;
        std::unique_ptr<Label> number;
        std::unique_ptr<Label> title;
        std::unique_ptr<Label> detail;
        std::unique_ptr<Label> duration;
        std::string shown_number;
        std::string shown_title;
        std::string shown_detail;
        std::string shown_duration;
        std::uint64_t key = 0;
        int number_width = 0;
        float y = 0.0f;  // where the row is drawn, in list coordinates; slides to its option's y
        bool dimmed = false;
        bool title_overflows = false;
        bool scrolling = false;
    };

public:
    TrackMenu(Container& parent, ui::PageTheme theme, int bottom_margin)
        : _parent(parent),
          _bottom_margin(bottom_margin),
          _theme(theme),
          _empty(std::make_unique<Label>(parent.raw_ptr())),
          _scroll_track(std::make_unique<Container>(parent.raw_ptr())),
          _scroll_thumb(std::make_unique<Container>(parent.raw_ptr()))
    {
        _empty->setText("No tracks");
        _empty->setTextFont(font(FontFamily::Sans, FontSize::Px14));
        _empty->setTextColor(lvColor(theme.secondary_text));
        _empty->setSize(280, LV_SIZE_CONTENT);
        _empty->setPos(20, kTrackStartY + 8);
        _empty->setTextAlign(LV_TEXT_ALIGN_CENTER);

        prepareObject(*_scroll_track);
        _scroll_track->setSize(kScrollWidth, kScrollHeight);
        _scroll_track->setPos(kScrollX, kScrollY);
        _scroll_track->setRadius(2);
        _scroll_track->setBgColor(lvColor(mix(theme.background, theme.primary_text, 0.16f)));

        prepareObject(*_scroll_thumb);
        _scroll_thumb->setSize(kScrollWidth, kScrollThumbMinHeight);
        _scroll_thumb->setPos(kScrollX, kScrollY);
        _scroll_thumb->setRadius(2);
        _scroll_thumb->setBgColor(lvColor(mix(theme.background, theme.primary_text, 0.52f)));

        getSelectorPostion().x.springOptions().visualDuration = 0.32f;
        getSelectorPostion().x.springOptions().bounce = 0.30f;
        getSelectorPostion().y.springOptions() = getSelectorPostion().x.springOptions();
        getSelectorShape().x.springOptions().visualDuration = 0.30f;
        getSelectorShape().x.springOptions().bounce = 0.18f;
        getSelectorShape().y.springOptions() = getSelectorShape().x.springOptions();
        getCamera().y.springOptions().visualDuration = 0.44f;
        getCamera().y.springOptions().bounce = 0.0f;
        setCameraSize(kScreenWidth, kScreenHeight);
        setConfig().moveInLoop = false;
        setConfig().readInputInterval = 0;
        setConfig().renderInterval = 0;
    }

    // Rows are options after the header option when the header is selectable. With `animate`,
    // the list scrolls from `scroll_y` to the selection instead of jumping there.
    void setRows(const TrackListContent& content, bool header_selectable, int selected_index, std::uint64_t playing_key,
                 float scroll_y, bool animate)
    {
        _start_y = content.cover ? kTrackStartY : kCompactTrackStartY;
        _end_room =
            content.footer.empty() ? 0 : kFooterGap + lv_font_get_line_height(font(FontFamily::Sans, FontSize::Px12));
        _empty->setY(_start_y + 8);
        _data.option_list.clear();
        _data.selected_option_index = 0;
        _first_row_option = header_selectable ? 1 : 0;
        if (header_selectable) {
            addOption({{17.0f, 15.0f, 260.0f, static_cast<float>(kCoverSize)}, nullptr});
        }
        _empty->setText(content.empty_text);
        _empty->setHidden(!content.rows.empty());
        if (content.rows.empty()) {
            _scroll_track->setHidden(true);
            _scroll_thumb->setHidden(true);
        }

        // Rows are matched to tracks by key and reused, so a reordered list slides each track
        // to its new place, and a track that stays keeps its scrolling title.
        std::unordered_map<std::uint64_t, std::unique_ptr<Row>> previous;
        for (auto& row : _rows) {
            previous.emplace(row->key, std::move(row));
        }
        _rows.clear();
        _rows.reserve(content.rows.size());
        const int number_width = numberColumnWidth(content.rows);
        const int title_x = titleX(number_width);
        for (std::size_t index = 0; index < content.rows.size(); ++index) {
            const TrackRow& row = content.rows[index];
            const int option_width = std::clamp(rowText(row.title, row.detail, title_x).text_end, 86, 244);
            addOption({{15.0f, static_cast<float>(_start_y + static_cast<int>(index) * kRowPitch),
                        static_cast<float>(option_width), static_cast<float>(kRowSelectorHeight)},
                       nullptr});
            const float target = _data.option_list.back().keyframe.y;
            const auto found = previous.find(row.key);
            if (found != previous.end()) {
                found->second->layout(number_width);
                found->second->set(row);
                _rows.push_back(std::move(found->second));
                previous.erase(found);
                if (!animate) {
                    _rows.back()->y = target;
                }
            } else {
                _rows.push_back(std::make_unique<Row>(_parent, row, _theme, number_width));
                _rows.back()->y = target;
            }
        }
        setPlaying(playing_key);
        place(selected_index + _first_row_option, scroll_y, animate);
        render();
    }

    void setSelectedIndex(int index)
    {
        if (_data.option_list.empty()) {
            return;
        }
        const int clamped = std::clamp(index + _first_row_option, 0, static_cast<int>(_data.option_list.size()) - 1);
        if (clamped == _data.selected_option_index) {
            return;
        }
        _data.selected_option_index = clamped;
        _update_selector_keyframe();
        _update_camera_keyframe();
    }

    void setPressed(bool pressed)
    {
        if (_pressed == pressed || _data.option_list.empty()) {
            return;
        }
        _pressed = pressed;
        if (pressed) {
            auto frame = getSelectorCurrentFrame();
            frame.x += 2.0f;
            frame.width = std::max(1.0f, frame.width - 4.0f);
            press(frame);
        } else {
            release();
        }
    }

    void setPlaying(std::uint64_t key)
    {
        for (auto& row : _rows) {
            row->playing_dot->setHidden(key == 0 || row->key != key);
        }
    }

    void update(std::uint32_t now) override
    {
        smooth_ui_toolkit::SmoothSelectorMenu::update(now);
        // Ease each row toward its place, about 90% of the way in 150 ms.
        const float elapsed = _last_update == 0 ? 16.0f : static_cast<float>(now - _last_update);
        _last_update = now;
        const float step = 1.0f - std::exp(-elapsed / 65.0f);
        for (std::size_t index = 0; index < _rows.size(); ++index) {
            Row& row = *_rows[index];
            const float target = _data.option_list[index + _first_row_option].keyframe.y;
            row.y = std::abs(target - row.y) < 0.5f ? target : row.y + (target - row.y) * step;
        }
        render();
    }

    float cameraY() { return getCameraOffset().y; }
    int startY() const { return _start_y; }
    bool hasSelection() const { return !_data.option_list.empty(); }

    lv_point_t cursorTarget()
    {
        if (_data.option_list.empty()) {
            return {};
        }
        const auto selector = getSelectorCurrentFrame();
        return {static_cast<lv_coord_t>(std::round(selector.x + selector.width + 6.0f - kCursorSize / 2.0f)),
                static_cast<lv_coord_t>(
                    std::round(selector.y - getCameraOffset().y + selector.height / 2.0f - kCursorSize / 2.0f + 2.0f))};
    }

private:
    Container& _parent;
    int _bottom_margin;
    int _end_room = 0;  // extra scrolling at the end, so a footer clears the bottom fade
    ui::PageTheme _theme;
    std::unique_ptr<Label> _empty;
    std::unique_ptr<Container> _scroll_track;
    std::unique_ptr<Container> _scroll_thumb;
    std::vector<std::unique_ptr<Row>> _rows;
    int _first_row_option = 0;
    std::uint32_t _last_update = 0;
    int _start_y = kTrackStartY;
    bool _pressed = false;

    int maxCameraY() const
    {
        if (_rows.empty()) {
            return 0;
        }
        const auto& last = _data.option_list.back().keyframe;
        return std::max(
            0, static_cast<int>(std::round(last.y + last.height)) + _bottom_margin + _end_room - kScreenHeight);
    }

    int cameraYFor(const smooth_ui_toolkit::Vector4& frame)
    {
        if (_rows.size() > 1 && frame.y >= _data.option_list.back().keyframe.y) {
            return maxCameraY();
        }
        if (frame.y <= static_cast<float>(_start_y)) {
            return 0;
        }
        int offset = static_cast<int>(std::round(getCameraOffset().y));
        const int top = static_cast<int>(std::round(frame.y));
        const int bottom = static_cast<int>(std::round(frame.y + frame.height));
        if (top - offset < kCameraPadding) {
            offset = top - kCameraPadding;
        } else if (bottom - offset > kScreenHeight - _bottom_margin) {
            offset = bottom - kScreenHeight + _bottom_margin;
        }
        return std::clamp(offset, 0, maxCameraY());
    }

    void place(int index, float scroll_y, bool animate)
    {
        if (_data.option_list.empty()) {
            getCamera().teleport(0, 0);
            return;
        }
        _data.selected_option_index = std::clamp(index, 0, static_cast<int>(_data.option_list.size()) - 1);
        const auto& frame = getSelectedKeyframe();
        if (animate) {
            _update_selector_keyframe();  // the hand glides along with its row
        } else {
            getSelectorPostion().teleport(frame.x, frame.y);
            getSelectorShape().teleport(frame.width, frame.height);
        }
        getCamera().teleport(0, scroll_y);
        const int target = cameraYFor(frame);
        if (animate) {
            getCamera().move(0, target);
        } else {
            getCamera().teleport(0, target);
        }
    }

    void _update_camera_keyframe() override
    {
        if (!_data.option_list.empty()) {
            getCamera().move(0, cameraYFor(getSelectedKeyframe()));
        }
    }

    void render()
    {
        const int camera_y = static_cast<int>(std::round(getCameraOffset().y));
        const int row_content_height = trackRowContentHeight();
        for (std::size_t index = 0; index < _rows.size(); ++index) {
            auto& row = *_rows[index];
            const int y = static_cast<int>(std::round(row.y)) - camera_y;
            row.container->setPos(0, y);
            const bool visible = y > -row_content_height && y < kScreenHeight;
            row.container->setHidden(!visible);
            const bool selected = static_cast<int>(index) + _first_row_option == _data.selected_option_index;
            row.setSelected(selected);
            row.title->setTextColor(lvColor(selected ? _theme.primary_text : _theme.secondary_text));
        }

        const int max_offset = maxCameraY();
        if (max_offset <= 0) {
            _scroll_track->setHidden(true);
            _scroll_thumb->setHidden(true);
            return;
        }
        const int thumb_height = std::max(
            kScrollThumbMinHeight, static_cast<int>(static_cast<float>(kScreenHeight) /
                                                    static_cast<float>(max_offset + kScreenHeight) * kScrollHeight));
        const float progress = std::clamp(getCameraOffset().y, 0.0f, static_cast<float>(max_offset)) / max_offset;
        _scroll_thumb->setSize(kScrollWidth, thumb_height);
        _scroll_thumb->setY(kScrollY + static_cast<int>(std::round(progress * (kScrollHeight - thumb_height))));
        _scroll_track->setHidden(false);
        _scroll_thumb->setHidden(false);
    }
};

TrackListView::TrackListView(TrackListSource& source, Style style) : _source(source), _style(style) {}

TrackListView::~TrackListView() { onExit(); }

void TrackListView::setTheme(ui::PageTheme theme)
{
    _theme = theme;
    if (_root && _parent) {
        // Colours are set as widgets are made, so a new theme rebuilds the page in place.
        lv_obj_t* parent = _parent;
        onExit();
        onEnter(parent);
    }
}

void TrackListView::onEnter(lv_obj_t* parent)
{
    _parent = parent;
    createUi(parent);
    rebuildContent();
}

void TrackListView::onExit()
{
    if (_menu && !_shown_id.empty()) {
        _saved_id = _shown_id;
        _saved_scroll_y = _menu->cameraY();
    }
    if (_cover_descriptor.header.magic == LV_IMAGE_HEADER_MAGIC) {
        _cover->setSrc(nullptr);
        rendering::invalidateCoverImageCache(&_cover_descriptor);
    }
    for (auto& bar : _spectrum_bars) {
        bar.reset();
    }
    _shown_bar_heights.fill(0);
    _action_bar.reset();
    _playback_bubble.reset();
    _cursor.reset();
    _menu.reset();
    _footer.reset();
    _header_buttons.clear();
    _subtitle.reset();
    _title.reset();
    _cover.reset();
    _header.reset();
    _top_fade = nullptr;
    _root.reset();
    _parent = nullptr;
    _cover_image = {};
    _cover_descriptor = {};
    _shown_id.clear();
    _shown_revision = 0;
    _row_count = 0;
    _cursor_pressed = false;
}

void TrackListView::update(float delta_seconds)
{
    (void)delta_seconds;
    if (!_root) {
        return;
    }
    _menu->setSelectedIndex(_source.selectedIndex());
    _menu->setPressed(_source.enterPressed());
    _menu->setPlaying(_source.playingKey());
    _menu->update(lv_tick_get());
    updateHeaderPosition();
    updateHeaderButtons();
    updateCursor();
    if (_action_bar) {
        _action_bar->moveForeground();
    }
    updatePlayback();  // the bubble sits over the action bar's key 8
}

void TrackListView::draw()
{
    if (_root && _source.contentRevision() != _shown_revision) {
        rebuildContent();
    }
}

void TrackListView::createUi(lv_obj_t* parent)
{
    if (_root || !parent) {
        return;
    }
    _root = std::make_unique<Container>(parent);
    prepareObject(*_root);
    _root->setSize(kScreenWidth, kScreenHeight);
    _root->setPos(0, 0);
    _root->setBgColor(lvColor(_theme.background));
    _root->setBgOpa(LV_OPA_COVER);
    _root->setRadius(0);

    _header = std::make_unique<Container>(_root->raw_ptr());
    prepareObject(*_header);
    _header->setSize(kScreenWidth, 80);
    _header->setBgOpa(LV_OPA_TRANSP);

    _cover = std::make_unique<Image>(_header->raw_ptr());
    _cover->setPos(kHeaderX, kHeaderY);
    _cover->setSize(kCoverSize, kCoverSize);

    _title = std::make_unique<Label>(_header->raw_ptr());
    _title->setPos(88, 20);
    _title->setSize(213, lv_font_get_line_height(font(FontFamily::Sans, FontSize::Px18)));
    _title->setLongMode(LV_LABEL_LONG_DOT);
    _title->setTextFont(font(FontFamily::Sans, FontSize::Px18));
    _title->setTextColor(lvColor(_theme.primary_text));

    _subtitle = std::make_unique<Label>(_header->raw_ptr());
    _subtitle->setPos(88, 47);
    _subtitle->setSize(213, lv_font_get_line_height(font(FontFamily::Sans, FontSize::Px14)));
    _subtitle->setLongMode(LV_LABEL_LONG_DOT);
    _subtitle->setTextFont(font(FontFamily::Sans, FontSize::Px14));
    _subtitle->setTextColor(lvColor(_theme.secondary_text));

    _menu = std::make_unique<TrackMenu>(*_root, _theme,
                                        _style == Style::WithActionBar ? kActionBarBottomMargin : kPlainBottomMargin);
    _top_fade = ui::topFade(_root->raw_ptr(), lvColor(_theme.background));

    _footer = std::make_unique<Label>(_root->raw_ptr());
    _footer->setPos(17, kScreenHeight - 25);
    _footer->setSize(220, lv_font_get_line_height(font(FontFamily::Sans, FontSize::Px12)));
    _footer->setTextAlign(LV_TEXT_ALIGN_LEFT);
    _footer->setTextFont(font(FontFamily::Sans, FontSize::Px12));
    _footer->setTextColor(lvColor(_theme.secondary_text));

    _cursor_hover_path = assetPath("images/cursor_hover.png").string();
    _cursor_pressed_path = assetPath("images/cursor_pressed.png").string();
    _cursor = std::make_unique<Image>(_root->raw_ptr());
    _cursor->setSrc(_cursor_hover_path.c_str());
    _cursor->setSize(kCursorSize, kCursorSize);

    if (_style != Style::WithActionBar) {
        return;
    }
    _action_bar = std::make_unique<ActionBar>(_root->raw_ptr(), true);
    _action_bar->setColors(lvColor(_theme.background), lvColor(_theme.accent));

    // Now Playing, on key 8: the playback bubble's bars.
    _playback_bubble = std::make_unique<Container>(_root->raw_ptr());
    prepareObject(*_playback_bubble);
    // Centred on key 8, on the action bar's icon line, just above key 8's light.
    _playback_bubble->setPos(kBubbleX, kBubbleY);
    _playback_bubble->setSize(kBubbleWidth, kBubbleHeight);
    _playback_bubble->setBgOpa(LV_OPA_TRANSP);  // just the bars, like the bare icons beside it

    for (std::size_t index = 0; index < _spectrum_bars.size(); ++index) {
        _spectrum_bars[index] = std::make_unique<Container>(_playback_bubble->raw_ptr());
        prepareObject(*_spectrum_bars[index]);
        _spectrum_bars[index]->setSize(2, 4);
        _spectrum_bars[index]->setX(kBubbleBarsX + static_cast<int>(index) * 5);
        _spectrum_bars[index]->setRadius(1);
        _spectrum_bars[index]->setBgColor(lvColor(_theme.primary_text));
    }
}

void TrackListView::rebuildContent()
{
    if (!_root) {
        return;
    }
    const TrackListContent content = _source.content();
    float scroll_y = 0.0f;
    const bool same_list = !content.id.empty() && content.id == _shown_id;
    if (same_list) {
        scroll_y = _menu->cameraY();
    } else if (!content.id.empty() && content.id == _saved_id) {
        scroll_y = _saved_scroll_y;
    }
    _shown_revision = _source.contentRevision();
    _shown_id = content.id;
    _row_count = content.rows.size();
    _title->setText(content.title);
    _subtitle->setText(content.subtitle);
    const int text_x = content.cover ? 88 : kHeaderX;
    const bool buttons = content.cover && !content.header_buttons.empty();
    _title->setPos(text_x, !content.cover ? kCompactTitleY : buttons ? kButtonTitleY : 20);
    _subtitle->setPos(text_x, !content.cover ? kCompactSubtitleY : buttons ? kButtonSubtitleY : 47);
    buildHeaderButtons(buttons ? content.header_buttons : std::vector<HeaderButton>{});
    _title->setWidth(kScreenWidth - 19 - text_x);
    _subtitle->setWidth(kScreenWidth - 19 - text_x);
    _footer->setText(content.footer);
    _footer->setHidden(content.footer.empty());

    if (_cover_descriptor.header.magic == LV_IMAGE_HEADER_MAGIC) {
        _cover->setSrc(nullptr);
        rendering::invalidateCoverImageCache(&_cover_descriptor);
    }
    _cover_descriptor = {};
    _cover_image =
        content.cover
            ? rendering::loadCoverImageWithFallback(content.cover_path, kCoverSize).value_or(rendering::CoverImage{})
            : rendering::CoverImage{};
    if (_cover_image.valid()) {
        _cover_descriptor.header.magic = LV_IMAGE_HEADER_MAGIC;
        _cover_descriptor.header.cf = LV_COLOR_FORMAT_RGB565;
        _cover_descriptor.header.w = static_cast<std::uint32_t>(_cover_image.width);
        _cover_descriptor.header.h = static_cast<std::uint32_t>(_cover_image.height);
        _cover_descriptor.header.stride = static_cast<std::uint32_t>(_cover_image.width * 2);
        _cover_descriptor.data_size = static_cast<std::uint32_t>(_cover_image.pixels.size() * sizeof(std::uint16_t));
        _cover_descriptor.data = reinterpret_cast<const std::uint8_t*>(_cover_image.pixels.data());
        _cover->setSrc(&_cover_descriptor);
        _cover->setHidden(false);
    } else {
        _cover->setHidden(true);
    }

    _menu->setRows(content, _source.headerSelectable(), _source.selectedIndex(), _source.playingKey(), scroll_y,
                   same_list);
    _footer->moveForeground();
    updateHeaderPosition();
    updateCursor();
    updatePlayback();
}

void TrackListView::updateHeaderPosition()
{
    if (_header && _menu) {
        const int camera_y = static_cast<int>(std::round(_menu->cameraY()));
        _header->setY(-camera_y);
        const int footer_y = _row_count == 0 ? kScreenHeight - 25
                                             : _menu->startY() + static_cast<int>(_row_count - 1) * kRowPitch +
                                                   trackRowContentHeight() + kFooterGap;
        _footer->setY(footer_y - camera_y);
        ui::setTopFadeScroll(_top_fade, camera_y);
    }
}

void TrackListView::updateCursor()
{
    // On the header's buttons, the selected button lights up instead.
    const bool on_buttons = !_header_buttons.empty() && _source.headerButton() >= 0;
    if (!_cursor || !_menu || !_menu->hasSelection() || on_buttons) {
        if (_cursor) {
            _cursor->setHidden(true);
        }
        return;
    }
    const bool pressed = _source.enterPressed();
    if (_cursor_pressed != pressed) {
        _cursor_pressed = pressed;
        _cursor->setSrc((_cursor_pressed ? _cursor_pressed_path : _cursor_hover_path).c_str());
    }
    const lv_point_t target = _menu->cursorTarget();
    _cursor->setPos(target.x, target.y);
    _cursor->setHidden(false);
    _cursor->moveForeground();
}

void TrackListView::buildHeaderButtons(const std::vector<HeaderButton>& buttons)
{
    _header_buttons.clear();
    _shown_header_button = -2;
    int x = 88;
    for (const HeaderButton& button : buttons) {
        HeaderButtonWidgets widgets;
        widgets.pill = std::make_unique<Container>(_header->raw_ptr());
        prepareObject(*widgets.pill);
        widgets.pill->setRadius(kButtonHeight / 2);
        int width = kButtonPadding;
        const char* symbol = button.icon == HeaderButton::Icon::Play      ? LV_SYMBOL_PLAY
                             : button.icon == HeaderButton::Icon::Shuffle ? LV_SYMBOL_SHUFFLE
                                                                          : nullptr;
        const int text_y = (kButtonHeight - lv_font_get_line_height(font(FontFamily::Sans, FontSize::Px12))) / 2;
        if (symbol) {
            widgets.icon = std::make_unique<Label>(widgets.pill->raw_ptr());
            widgets.icon->setTextFont(&lv_font_montserrat_12);
            widgets.icon->setText(symbol);
            widgets.icon->setPos(width, (kButtonHeight - lv_font_get_line_height(&lv_font_montserrat_12)) / 2);
            width += textWidth(symbol, &lv_font_montserrat_12) + kButtonIconGap;
        }
        widgets.text = std::make_unique<Label>(widgets.pill->raw_ptr());
        widgets.text->setTextFont(font(FontFamily::Sans, FontSize::Px12));
        widgets.text->setText(button.text);
        widgets.text->setPos(width, text_y);
        width += textWidth(button.text, font(FontFamily::Sans, FontSize::Px12)) + kButtonPadding;
        widgets.pill->setPos(x, kButtonY);
        widgets.pill->setSize(width, kButtonHeight);
        x += width + kButtonGap;
        _header_buttons.push_back(std::move(widgets));
    }
    updateHeaderButtons();
}

void TrackListView::updateHeaderButtons()
{
    const int selected = _source.headerButton();
    if (selected == _shown_header_button) {
        return;
    }
    _shown_header_button = selected;
    for (std::size_t index = 0; index < _header_buttons.size(); ++index) {
        const bool chosen = static_cast<int>(index) == selected;
        HeaderButtonWidgets& widgets = _header_buttons[index];
        widgets.pill->setBgColor(lvColor(chosen ? _theme.accent : mix(_theme.background, _theme.primary_text, 0.14f)));
        widgets.pill->setBgOpa(LV_OPA_COVER);
        const lv_color_t text = lvColor(chosen ? _theme.primary_text : _theme.secondary_text);
        widgets.text->setTextColor(text);
        if (widgets.icon) {
            widgets.icon->setTextColor(text);
        }
    }
}

void TrackListView::updatePlayback()
{
    if (!_playback_bubble) {
        return;
    }
    // 8 always opens Now Playing, so the bars always show; they rest flat when silent.
    const PlaybackSnapshot playback = _source.playbackSnapshot();
    for (std::size_t index = 0; index < _spectrum_bars.size(); ++index) {
        const int height =
            std::clamp(static_cast<int>(std::lround(playback.spectrum[index] * kBubbleBarMax)), 3, kBubbleBarMax);
        if (height == _shown_bar_heights[index]) {
            continue;
        }
        _shown_bar_heights[index] = height;
        _spectrum_bars[index]->setSize(2, height);
        _spectrum_bars[index]->setY(kBubbleHeight / 2 - height / 2);
    }
    _playback_bubble->moveForeground();
}

}  // namespace music
