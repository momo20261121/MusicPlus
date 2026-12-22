#include "views/playback_view.hpp"

#include "assets/font_assets.hpp"
#include "core/music_types.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace music {
namespace {

using smooth_ui_toolkit::lvgl_cpp::Container;
using smooth_ui_toolkit::lvgl_cpp::Image;
using smooth_ui_toolkit::lvgl_cpp::Label;

constexpr int kScreenWidth = 320;
constexpr int kScreenHeight = 170;
constexpr int kCoverSize = 110;
constexpr int kDetailCoverSize = 80;
constexpr int kCoverY = 14;
constexpr int kCoverX = 17;
constexpr int kLyricsX = 140;
constexpr int kDetailTop = 7;
// The lyrics run down to 9 px above the bottom edge. They start below the status bar, or with
// the bar hidden, 9 px from the top to match.
constexpr int kLyricsY = 21;
constexpr int kLyricsBottom = 161;
constexpr int kLyricsYWithoutStatusBar = kScreenHeight - kLyricsBottom;
constexpr int kLyricsWidth = 170;
constexpr int kLyricsHeight = kLyricsBottom - kLyricsY;
constexpr int kLyricsTextWidth = 158;
constexpr int kLyricsLineGap = 9;
constexpr int kLyricsEdgePadding = 48;
constexpr int kMetadataX = 17;
constexpr int kMetadataWidth = 286;
constexpr FontSize kMetadataSize = FontSize::Px12;  // the artist and album
constexpr int kDefaultProgressY = 130;
constexpr int kDetailProgressY = 165;
constexpr int kProgressHeight = 2;
constexpr int kTimeGap = 6;  // between the bar and the time
// "Nothing playing" sits in the middle of the space above the buttons.
constexpr int kEmptyTitleY = 44;
constexpr int kEmptyHintY = 76;
// A title too long to fit waits, scrolls one full pass, then rests before the next. Scrolling
// redraws the line 30 times a second, so a title that never rests keeps the display busy.
constexpr std::uint32_t kTitleScrollStartMs = 2000;
constexpr std::uint32_t kTitleScrollRestMs = 10000;

const lv_anim_t* titleScrollAnimation()
{
    static const lv_anim_t animation = [] {
        lv_anim_t template_animation;
        lv_anim_init(&template_animation);
        lv_anim_set_repeat_count(&template_animation, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_repeat_delay(&template_animation, kTitleScrollRestMs);
        lv_anim_set_delay(&template_animation, kTitleScrollStartMs);
        return template_animation;
    }();
    return &animation;
}

template <typename Object>
void prepareObject(Object& object)
{
    object.setBorderWidth(0);
    object.setShadowWidth(0);
    object.setPaddingAll(0);
    object.removeFlag(LV_OBJ_FLAG_SCROLLABLE);
}

lv_color_t lvColor(ui::Color color) { return lv_color_make(color.red, color.green, color.blue); }

std::string metadataLine(std::string text, const char* fallback)
{
    std::replace_if(text.begin(), text.end(), [](char character) {
        return character == '\n' || character == '\r' || character == '\t';
    }, ' ');
    return text.find_first_not_of(' ') == std::string::npos ? fallback : text;
}

// The title label's y that centers the title, artist, and album beside the cover: the middle of
// what shows, from the title's capitals to the album's baseline, sits at the cover's middle.
int metadataTopBesideCover(int line_gap)
{
    const int title_height = lv_font_get_line_height(font(FontFamily::Sans, FontSize::Px18));
    const int line_height = lv_font_get_line_height(font(FontFamily::Sans, kMetadataSize));
    const float caps_top = static_cast<float>(ui::baselineFromTop(FontSize::Px18)) - ui::capHeight(FontSize::Px18);
    const float album_baseline =
        static_cast<float>(title_height + line_height + 2 * line_gap + ui::baselineFromTop(kMetadataSize));
    const float cover_middle = static_cast<float>(kCoverY) + static_cast<float>(kCoverSize) / 2.0f;
    return static_cast<int>(std::lround(cover_middle - (caps_top + album_baseline) / 2.0f));
}

}  // namespace

class PlaybackView::LyricsPanel {
public:
    explicit LyricsPanel(lv_obj_t* parent)
    {
        _viewport = std::make_unique<Container>(parent);
        prepareObject(*_viewport);
        _viewport->setPos(kLyricsX, kLyricsY);
        _viewport->setSize(kLyricsWidth, kLyricsHeight);
        _viewport->setBgOpa(LV_OPA_TRANSP);
        _viewport->setScrollDir(LV_DIR_VER);
        _viewport->setScrollbarMode(LV_SCROLLBAR_MODE_OFF);
        _viewport->addFlag(LV_OBJ_FLAG_SCROLLABLE);

        _content = std::make_unique<Container>(_viewport->raw_ptr());
        prepareObject(*_content);
        _content->setPos(0, 0);
        _content->setSize(kLyricsTextWidth, kLyricsHeight);
        _content->setBgOpa(LV_OPA_TRANSP);
    }

    void setTheme(ui::PageTheme theme)
    {
        _theme = theme;
        updateLineColors();
    }

    void setHidden(bool hidden) { _viewport->setHidden(hidden); }

    // Moves the panel's top edge, keeping its bottom, and keeps the current line in view.
    void setTop(int top)
    {
        if (top == _top) {
            return;
        }
        _top = top;
        _height = kLyricsBottom - top;
        _viewport->setPos(kLyricsX, top);
        _viewport->setHeight(_height);
        _content_height = std::max(_height, _text_height);
        _content->setHeight(_content_height);
        scrollToCurrent(LV_ANIM_OFF);
    }

    void setDocument(const LyricsDocument& document, std::size_t current)
    {
        _labels.clear();
        _line_centers.clear();
        _current = std::numeric_limits<std::size_t>::max();

        int y = kLyricsEdgePadding;
        _labels.reserve(document.lines.size());
        _line_centers.reserve(document.lines.size());
        for (const LyricLine& line : document.lines) {
            auto label = std::make_unique<Label>(_content->raw_ptr());
            label->setPos(0, y);
            label->setWidth(kLyricsTextWidth);
            label->setHeight(LV_SIZE_CONTENT);
            label->setLongMode(LV_LABEL_LONG_WRAP);
            label->setTextAlign(LV_TEXT_ALIGN_LEFT);
            label->setTextFont(font(FontFamily::Sans, FontSize::Px14));
            label->setText(line.text);
            label->setTextColor(lvColor(_theme.secondary_text));
            lv_obj_set_style_text_opa(label->raw_ptr(), LV_OPA_60, LV_PART_MAIN);
            // Keep a wrapped lyric visibly tighter than the gap between lyrics.
            lv_obj_set_style_text_line_space(label->raw_ptr(), -5, LV_PART_MAIN);
            lv_obj_update_layout(label->raw_ptr());
            const int line_height = lv_obj_get_height(label->raw_ptr());
            _line_centers.push_back(y + line_height / 2);
            y += line_height + kLyricsLineGap;
            _labels.push_back(std::move(label));
        }

        _text_height = y - kLyricsLineGap + kLyricsEdgePadding;
        _content_height = std::max(_height, _text_height);
        _content->setHeight(_content_height);
        _viewport->scrollToY(0, LV_ANIM_OFF);
        setCurrent(current, LV_ANIM_OFF);
    }

    void setCurrent(std::size_t current, lv_anim_enable_t animation)
    {
        if (_labels.empty()) {
            return;
        }
        current = std::min(current, _labels.size() - 1);
        if (_current == current) {
            return;
        }
        const std::size_t previous = _current;
        _current = current;
        updateLineStyle(previous);
        updateLineStyle(current);
        scrollToCurrent(animation);
    }

    void scrollBy(int offset) { _viewport->scrollByBounded(0, -offset, LV_ANIM_ON); }

private:
    ui::PageTheme _theme = ui::defaultPageTheme();
    std::unique_ptr<Container> _viewport;
    std::unique_ptr<Container> _content;
    std::vector<std::unique_ptr<Label>> _labels;
    std::vector<int> _line_centers;
    std::size_t _current = std::numeric_limits<std::size_t>::max();
    int _top = kLyricsY;
    int _height = kLyricsHeight;
    int _text_height = 0;
    int _content_height = kLyricsHeight;

    void updateLineColors()
    {
        for (std::size_t index = 0; index < _labels.size(); ++index) {
            updateLineStyle(index);
        }
    }

    void updateLineStyle(std::size_t index)
    {
        if (index >= _labels.size()) {
            return;
        }
        const bool current = index == _current;
        _labels[index]->setTextColor(lvColor(current ? _theme.primary_text : _theme.secondary_text));
        lv_obj_set_style_text_opa(_labels[index]->raw_ptr(), current ? LV_OPA_COVER : LV_OPA_60, LV_PART_MAIN);
    }

    void scrollToCurrent(lv_anim_enable_t animation)
    {
        if (_current >= _line_centers.size()) {
            return;
        }
        const int max_scroll = std::max(0, _content_height - _height);
        const int target = std::clamp(_line_centers[_current] - _height / 2, 0, max_scroll);
        _viewport->scrollToY(target, animation);
    }
};

PlaybackView::PlaybackView(PlaybackViewModel& view_model) : _view_model(view_model) {}

PlaybackView::~PlaybackView() { onExit(); }

void PlaybackView::setTheme(ui::PageTheme theme)
{
    _theme = theme;
    applyTheme();
}

void PlaybackView::setStatusBarShown(bool shown)
{
    _status_bar_shown = shown;
    if (_lyrics_panel) {
        _lyrics_panel->setTop(shown ? kLyricsY : kLyricsYWithoutStatusBar);
    }
}

void PlaybackView::scrollLyricsBy(int offset)
{
    if (_lyrics_panel && _shown_detailed) {
        _lyrics_panel->scrollBy(offset);
    }
}

void PlaybackView::onEnter(lv_obj_t* parent)
{
    createUi(parent);
    refreshContent();
}

void PlaybackView::onExit()
{
    if (_cover_descriptor.header.magic == LV_IMAGE_HEADER_MAGIC) {
        _cover->setSrc(nullptr);
        rendering::invalidateCoverImageCache(&_cover_descriptor);
    }
    _empty_hint.reset();
    _empty_title.reset();
    _time_label.reset();
    _progress_fill.reset();
    _progress_track.reset();
    _track_album.reset();
    _track_artist.reset();
    _track_title.reset();
    _action_bar.reset();
    _lyrics_panel.reset();
    _cover.reset();
    _root.reset();
    _cover_image = {};
    _cover_descriptor = {};
    _shown_cover_path.clear();
    _shown_track_id = 0;
    _shown_detailed = false;
    _shown_empty = false;
    _shown_lyrics_revision = 0;
    _shown_lyric_index = std::numeric_limits<std::size_t>::max();
    _shown_progress_width = -1;
    _shown_progress_visible = false;
    _shown_time.clear();
    _shown_duration.clear();
}

void PlaybackView::update(float delta_seconds)
{
    (void)delta_seconds;
    refreshContent();
}

void PlaybackView::draw() {}

void PlaybackView::createUi(lv_obj_t* parent)
{
    if (_root || !parent) {
        return;
    }

    _root = std::make_unique<Container>(parent);
    prepareObject(*_root);
    _root->setPos(0, 0);
    _root->setSize(kScreenWidth, kScreenHeight);
    _root->setRadius(0);
    _root->setBgOpa(LV_OPA_COVER);

    _cover = std::make_unique<Image>(_root->raw_ptr());
    _cover->setPos(kCoverX, kCoverY);
    _cover->setSize(kCoverSize, kCoverSize);
    _cover->setPivot(0, 0);

    _lyrics_panel = std::make_unique<LyricsPanel>(_root->raw_ptr());
    _lyrics_panel->setTop(_status_bar_shown ? kLyricsY : kLyricsYWithoutStatusBar);
    _lyrics_panel->setHidden(true);

    _track_title = std::make_unique<Label>(_root->raw_ptr());
    _track_artist = std::make_unique<Label>(_root->raw_ptr());
    _track_album = std::make_unique<Label>(_root->raw_ptr());
    for (auto* label : {_track_title.get(), _track_artist.get(), _track_album.get()}) {
        lv_obj_set_style_anim(label->raw_ptr(), titleScrollAnimation(), LV_PART_MAIN);
        label->setLongMode(LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
    }
    const auto* secondary_font = font(FontFamily::Sans, kMetadataSize);
    _track_artist->setTextFont(secondary_font);
    _track_album->setTextFont(secondary_font);


    // Shown instead of the track when nothing is loaded.
    _empty_title = std::make_unique<Label>(_root->raw_ptr());
    _empty_title->setTextFont(font(FontFamily::Sans, FontSize::Px18));
    _empty_title->setText("Nothing playing");
    _empty_hint = std::make_unique<Label>(_root->raw_ptr());
    _empty_hint->setTextFont(font(FontFamily::Sans, FontSize::Px14));
    _empty_hint->setText("Pick an album, a song, or Shuffle All.");
    for (auto* label : {_empty_title.get(), _empty_hint.get()}) {
        label->setWidth(kScreenWidth);
        label->setTextAlign(LV_TEXT_ALIGN_CENTER);
    }
    _empty_title->setPos(0, kEmptyTitleY);
    _empty_hint->setPos(0, kEmptyHintY);

    _progress_track = std::make_unique<Container>(_root->raw_ptr());
    prepareObject(*_progress_track);
    _progress_track->setSize(kMetadataWidth, kProgressHeight);
    _progress_track->setRadius(kProgressHeight);
    _progress_track->setBgOpa(LV_OPA_30);

    _progress_fill = std::make_unique<Container>(_root->raw_ptr());
    prepareObject(*_progress_fill);
    _progress_fill->setSize(1, kProgressHeight);
    _progress_fill->setRadius(kProgressHeight);
    _progress_fill->setBgOpa(LV_OPA_COVER);

    _time_label = std::make_unique<Label>(_root->raw_ptr());
    _time_label->setTextFont(font(FontFamily::Sans, FontSize::Px12));
    _time_label->setTextAlign(LV_TEXT_ALIGN_RIGHT);
    _time_label->setText("");

    _action_bar = std::make_unique<ActionBar>(_root->raw_ptr(), false);
    applyTheme();
    updateLayout();
    updateEmpty();
}

void PlaybackView::applyTheme()
{
    if (_root) {
        _root->setBgColor(lvColor(_theme.background));
    }
    if (_lyrics_panel) {
        _lyrics_panel->setTheme(_theme);
    }
    if (_action_bar) {
        _action_bar->setColors(lvColor(_theme.background), lvColor(_theme.accent));
    }
    if (_track_title) {
        _track_title->setTextColor(lvColor(_theme.primary_text));
        _track_artist->setTextColor(lvColor(_theme.secondary_text));
        _track_album->setTextColor(lvColor(_theme.secondary_text));
        _empty_title->setTextColor(lvColor(_theme.primary_text));
        _empty_hint->setTextColor(lvColor(_theme.secondary_text));
        _progress_track->setBgColor(lvColor(_theme.secondary_text));
        _progress_fill->setBgColor(lvColor(_theme.accent));
        _time_label->setTextColor(lvColor(_theme.secondary_text));
    }
}

void PlaybackView::refreshContent()
{
    if (!_root) {
        return;
    }
    const PlaybackSnapshot playback = _view_model.playbackSnapshot();
    const Track* track = _view_model.track();
    const std::filesystem::path cover_path = track ? track->cover_path : std::filesystem::path{};
    const bool track_changed = playback.track_id != _shown_track_id || cover_path != _shown_cover_path;
    if (track_changed) {
        _shown_track_id = playback.track_id;
        updateCover(track);
        updateMetadata(playback);
    }
    const bool empty = !playback.hasTrack();
    // The lyrics view is a preference: it shows whenever the track has lyrics, and a track
    // without them shows the plain layout until one with lyrics comes along.
    const bool detailed = _view_model.detailed() && _view_model.hasLyrics() && !empty;
    if (detailed != _shown_detailed) {
        _shown_detailed = detailed;
        updateLayout();
    }
    if (empty != _shown_empty) {
        _shown_empty = empty;
        updateEmpty();
    }
    updateLyrics();
    updateProgress(playback);
}

void PlaybackView::updateCover(const Track* track)
{
    if (_cover_descriptor.header.magic == LV_IMAGE_HEADER_MAGIC) {
        _cover->setSrc(nullptr);
        rendering::invalidateCoverImageCache(&_cover_descriptor);
    }
    _shown_cover_path = track ? track->cover_path : std::filesystem::path{};
    _cover_image =
        track ? rendering::loadCoverImageWithFallback(track->cover_path, kCoverSize).value_or(rendering::CoverImage{})
              : rendering::CoverImage{};
    if (!_cover_image.valid()) {
        _cover->setHidden(true);
        return;
    }

    _cover_descriptor = {};
    _cover_descriptor.header.magic = LV_IMAGE_HEADER_MAGIC;
    _cover_descriptor.header.cf = LV_COLOR_FORMAT_RGB565;
    _cover_descriptor.header.w = static_cast<std::uint32_t>(_cover_image.width);
    _cover_descriptor.header.h = static_cast<std::uint32_t>(_cover_image.height);
    _cover_descriptor.header.stride = static_cast<std::uint32_t>(_cover_image.width * 2);
    _cover_descriptor.data_size = static_cast<std::uint32_t>(_cover_image.pixels.size() * sizeof(std::uint16_t));
    _cover_descriptor.data = reinterpret_cast<const std::uint8_t*>(_cover_image.pixels.data());
    _cover->setSrc(&_cover_descriptor);
    _cover->setHidden(false);
}

void PlaybackView::updateLyrics()
{
    _lyrics_panel->setHidden(!_shown_detailed);
    if (!_shown_detailed) {
        return;
    }

    const std::uint64_t revision = _view_model.lyricsRevision();
    const std::size_t current = _view_model.currentLyricIndex();
    if (_shown_lyrics_revision != revision) {
        _shown_lyrics_revision = revision;
        _shown_lyric_index = current;
        _lyrics_panel->setDocument(_view_model.lyrics(), current);
    } else if (_shown_lyric_index != current) {
        _shown_lyric_index = current;
        _lyrics_panel->setCurrent(current, LV_ANIM_ON);
    }
}

void PlaybackView::updateMetadata(const PlaybackSnapshot& playback)
{
    _track_title->setText(metadataLine(playback.title, "Unknown Title"));
    _track_artist->setText(metadataLine(playback.artist, "Unknown Artist"));
    _track_album->setText(metadataLine(playback.album, "Unknown Album"));
}

void PlaybackView::updateProgress(const PlaybackSnapshot& playback)
{
    const std::int64_t duration = std::max<std::int64_t>(0, playback.duration_ms);
    const std::int64_t position = std::clamp<std::int64_t>(playback.position_ms, 0, duration);
    std::string duration_text = formatDuration(duration);
    if (duration_text != _shown_duration) {
        _shown_duration = std::move(duration_text);
        placeProgress();  // the bar makes room for the longest time
    }
    std::string time_text = formatDuration(position) + "/" + _shown_duration;
    if (time_text != _shown_time) {
        _shown_time = std::move(time_text);
        _time_label->setText(_shown_time);
    }
    const int width =
        duration > 0 ? static_cast<int>(position * static_cast<std::int64_t>(_progress_width) / duration) : 0;
    if (width != _shown_progress_width) {
        _shown_progress_width = width;
        _progress_fill->setWidth(std::max(1, width));
    }
    const bool visible = width > 0;
    if (visible != _shown_progress_visible) {
        _shown_progress_visible = visible;
        _progress_fill->setHidden(!visible);
    }
}

void PlaybackView::updateEmpty()
{
    for (auto* label : {_track_title.get(), _track_artist.get(), _track_album.get()}) {
        label->setHidden(_shown_empty);
    }
    _progress_track->setHidden(_shown_empty);
    _time_label->setHidden(_shown_empty || _shown_detailed);
    if (_shown_empty) {
        _cover->setHidden(true);
        _progress_fill->setHidden(true);
        _shown_progress_visible = false;
    } else {
        _cover->setHidden(!_cover_image.valid());
    }
    _empty_title->setHidden(!_shown_empty);
    _empty_hint->setHidden(!_shown_empty);
}

// The bar runs under the cover in the lyrics view. Otherwise it spans the page up to the time,
// whose slot fits the longest time the track can show.
void PlaybackView::placeProgress()
{
    const int progress_y = _shown_detailed ? kDetailProgressY : kDefaultProgressY;
    _progress_x = kMetadataX;
    _progress_width = kCoverSize;
    if (!_shown_detailed) {
        const std::string duration = _shown_duration.empty() ? "0:00" : _shown_duration;
        std::string widest = duration + "/" + duration;
        std::replace_if(widest.begin(), widest.end(), [](char c) { return c >= '1' && c <= '9'; }, '0');
        const int slot = ui::textWidth(widest.c_str(), FontSize::Px12) + 1;
        const int time_y = progress_y + kProgressHeight / 2 + ui::labelYForCenter(FontSize::Px12, 0);
        _time_label->setPos(kMetadataX + kMetadataWidth - slot, time_y);
        _time_label->setSize(slot, lv_font_get_line_height(font(FontFamily::Sans, FontSize::Px12)));
        _progress_width = kMetadataWidth - slot - kTimeGap;
    }
    _progress_track->setPos(_progress_x, progress_y);
    _progress_fill->setPos(_progress_x, progress_y);
    _progress_track->setWidth(_progress_width);
    _shown_progress_width = -1;
}

void PlaybackView::updateLayout()
{
    _action_bar->setHidden(_shown_detailed);
    _cover->setPos(_shown_detailed ? kCoverX + (kCoverSize - kDetailCoverSize) / 2 : kCoverX,
                   _shown_detailed ? kDetailTop : kCoverY);
    _cover->setScale(_shown_detailed ? LV_SCALE_NONE * kDetailCoverSize / kCoverSize : LV_SCALE_NONE);

    placeProgress();
    _time_label->setHidden(_shown_empty || _shown_detailed);

    const int text_x = _shown_detailed ? kMetadataX : kLyricsX;
    const int text_width = _shown_detailed ? kCoverSize : kLyricsTextWidth;
    const auto* title_font = font(FontFamily::Sans, _shown_detailed ? FontSize::Px14 : FontSize::Px18);
    _track_title->setTextFont(title_font);
    const auto align = _shown_detailed ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_LEFT;
    const int line_gap = _shown_detailed ? 0 : 4;
    const auto* secondary_font = lv_obj_get_style_text_font(_track_artist->raw_ptr(), LV_PART_MAIN);
    const int metadata_height = lv_font_get_line_height(title_font) + 2 * lv_font_get_line_height(secondary_font);
    int y = _shown_detailed ? kDetailProgressY - metadata_height - 2 : metadataTopBesideCover(line_gap);
    for (auto* label : {_track_title.get(), _track_artist.get(), _track_album.get()}) {
        const int height = lv_font_get_line_height(lv_obj_get_style_text_font(label->raw_ptr(), LV_PART_MAIN));
        label->setPos(text_x, y);
        label->setSize(text_width, height);
        label->setTextAlign(align);
        y += height + line_gap;
    }
}

}  // namespace music
