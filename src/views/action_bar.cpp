#include "views/action_bar.hpp"

#include "assets/runtime_assets.hpp"

#include <filesystem>

namespace music {
namespace {

// Now Playing's original layout: icons centred 64 px below the screen centre, 56 px apart,
// with a 2x6 light at the bottom edge.
constexpr int kTop = 112;
constexpr int kHeight = 170 - kTop;
constexpr int kIconCenterY = 149 - kTop;
constexpr int kLightCenterY = 167 - kTop;
constexpr int kIconSize = 20;
constexpr int kSlotSpacing = 56;
constexpr int kBadgeOffsetX = 12;
constexpr int kBadgeOffsetY = -6;

std::string imagePath(const std::string& name)
{
    return name.empty() ? std::string{} : assetPath(std::filesystem::path("images") / name).string();
}

lv_obj_t* plainObject(lv_obj_t* parent)
{
    lv_obj_t* object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE);
    return object;
}

// Transparent down to just above the icons, then solid.
void styleBackdrop(lv_obj_t* object)
{
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_grad_dir(object, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_main_opa(object, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_grad_opa(object, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_main_stop(object, 70, 0);   // y 128
    lv_obj_set_style_bg_grad_stop(object, 115, 0);  // y 138
}

}  // namespace

void ActionBar::Image::show(const std::string& image_name)
{
    if (image_name == name) {
        return;  // pages show their buttons every frame
    }
    name = image_name;
    path = imagePath(name);
    lv_image_set_src(object, path.empty() ? nullptr : path.c_str());
    if (path.empty()) {
        lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
    }
}

ActionBar::ActionBar(lv_obj_t* parent, bool backdrop)
{
    _root = plainObject(parent);
    lv_obj_set_pos(_root, 0, kTop);
    lv_obj_set_size(_root, 320, kHeight);
    if (backdrop) {
        styleBackdrop(_root);
    }

    for (std::size_t index = 0; index < kSlots; ++index) {
        Slot& slot = _slots[index];
        const int x = (static_cast<int>(index) - 2) * kSlotSpacing;

        slot.icon.object = lv_image_create(_root);
        lv_obj_set_size(slot.icon.object, kIconSize, kIconSize);
        lv_obj_align(slot.icon.object, LV_ALIGN_TOP_MID, x, kIconCenterY - kIconSize / 2);
        lv_obj_add_flag(slot.icon.object, LV_OBJ_FLAG_HIDDEN);

        // Badges are icons at half size on the icon's upper-right corner.
        slot.badge.object = lv_image_create(_root);
        lv_obj_set_size(slot.badge.object, kIconSize, kIconSize);
        lv_image_set_scale(slot.badge.object, LV_SCALE_NONE / 2);
        lv_obj_align(slot.badge.object, LV_ALIGN_TOP_MID, x + kBadgeOffsetX,
                     kIconCenterY - kIconSize / 2 + kBadgeOffsetY);
        lv_obj_add_flag(slot.badge.object, LV_OBJ_FLAG_HIDDEN);

        slot.light = plainObject(_root);
        lv_obj_set_size(slot.light, 2, 6);
        lv_obj_set_style_radius(slot.light, 1, 0);
        lv_obj_set_style_bg_opa(slot.light, LV_OPA_COVER, 0);
        lv_obj_align(slot.light, LV_ALIGN_TOP_MID, x, kLightCenterY - 3);
    }
}

ActionBar::~ActionBar()
{
    if (_root && lv_obj_is_valid(_root)) {
        lv_obj_delete(_root);
    }
}

void ActionBar::setIcon(std::size_t slot, const std::string& image)
{
    if (slot < kSlots) {
        _slots[slot].icon.show(image);
    }
}

void ActionBar::setBadge(std::size_t slot, const std::string& image)
{
    if (slot < kSlots) {
        _slots[slot].badge.show(image);
    }
}

void ActionBar::setEnabled(std::size_t slot, bool enabled)
{
    if (slot >= kSlots || _slots[slot].enabled == enabled) {
        return;
    }
    Slot& target = _slots[slot];
    target.enabled = enabled;
    const lv_opa_t opacity = enabled ? LV_OPA_COVER : LV_OPA_30;
    lv_obj_set_style_image_opa(target.icon.object, opacity, 0);
    lv_obj_set_style_image_opa(target.badge.object, opacity, 0);
    lv_obj_set_style_bg_opa(target.light, opacity, 0);
}

void ActionBar::setColors(lv_color_t background, lv_color_t accent)
{
    lv_obj_set_style_bg_color(_root, background, 0);
    lv_obj_set_style_bg_grad_color(_root, background, 0);
    for (Slot& slot : _slots) {
        lv_obj_set_style_bg_color(slot.light, accent, 0);
    }
}

void ActionBar::setHidden(bool hidden)
{
    if (hidden) {
        lv_obj_add_flag(_root, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(_root, LV_OBJ_FLAG_HIDDEN);
    }
}

void ActionBar::moveForeground() { lv_obj_move_foreground(_root); }

}  // namespace music
