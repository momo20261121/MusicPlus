#include "assets/font_assets.hpp"

#include "assets/assets.h"
#include "assets/runtime_assets.hpp"
#include "assets/system_fonts.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <spdlog/spdlog.h>

namespace music {
namespace {

// The bitmap fonts hold the common Simplified Chinese and Japanese characters. Anything else
// comes from outline fonts drawn on demand: first the bundled Noto Sans SC SemiBold, which
// matches the bitmaps and has every CJK ideograph including Traditional Chinese, then whichever
// installed font the system picks for the character, for Korean, accented Latin, Greek,
// Cyrillic, and other scripts.
constexpr const char* kBundledFont = "fonts/NotoSansSC-SemiBold.ttf";
// Glyphs drawn and kept per outline font and size, enough for a screen of CJK titles.
constexpr std::size_t kOutlineGlyphCache = 512;
constexpr std::array<int, 3> kSizes = {12, 14, 18};

std::vector<lv_font_t*> g_outline_fonts;
SystemFontFinder* g_finder = nullptr;
// One opened system font per file and size; null when the file can't be drawn.
std::map<std::pair<std::string, int>, lv_font_t*> g_system_fonts;
// The last font in each size's chain. It has no glyphs of its own: asked for a character, it
// points its fallback at the system font for that character, which LVGL then asks next.
std::array<lv_font_t, 3> g_system_fallbacks{};

lv_font_t* systemFont(const std::string& file, int size)
{
    const auto key = std::make_pair(file, size);
    const auto found = g_system_fonts.find(key);
    if (found != g_system_fonts.end()) {
        return found->second;
    }
    lv_font_t* outline = lv_tiny_ttf_create_file_ex(file.c_str(), size, LV_FONT_KERNING_NONE, kOutlineGlyphCache);
    if (!outline) {
        spdlog::warn("Fonts: cannot open {}", file);
    }
    g_system_fonts.emplace(key, outline);
    return outline;
}

bool systemFallbackGlyph(const lv_font_t* font, lv_font_glyph_dsc_t*, std::uint32_t letter, std::uint32_t)
{
    auto* self = const_cast<lv_font_t*>(font);
    self->fallback = nullptr;
    if (letter < 0x20 || !g_finder) {
        return false;
    }
    const std::string& file = g_finder->fileFor(letter);
    if (!file.empty()) {
        self->fallback = systemFont(file, static_cast<int>(reinterpret_cast<std::intptr_t>(font->user_data)));
    }
    return false;
}

const void* noGlyphBitmap(lv_font_glyph_dsc_t*, lv_draw_buf_t*) { return nullptr; }

bool g_initialized = false;
lv_font_t g_sans_sc_12;
lv_font_t g_sans_jp_12;
lv_font_t g_sans_sc_14;
lv_font_t g_sans_jp_14;
lv_font_t g_sans_sc_18;
lv_font_t g_sans_jp_18;

}  // namespace

void initFontAssets()
{
    if (g_initialized) {
        return;
    }

    g_sans_sc_12 = font_noto_sans_sc_semibold_12;
    g_sans_jp_12 = font_noto_sans_jp_semibold_12;
    g_sans_sc_14 = font_noto_sans_sc_semibold_14;
    g_sans_jp_14 = font_noto_sans_jp_semibold_14;
    g_sans_sc_18 = font_noto_sans_sc_semibold_18;
    g_sans_jp_18 = font_noto_sans_jp_semibold_18;

    g_sans_sc_12.fallback = &g_sans_jp_12;
    g_sans_sc_14.fallback = &g_sans_jp_14;
    g_sans_sc_18.fallback = &g_sans_jp_18;

    // Chain the bundled outline font and then the system fonts behind the Japanese bitmaps.
    g_finder = new SystemFontFinder;
    std::error_code error;
    const std::string bundled = assetPath(kBundledFont).string();
    const bool has_bundled = std::filesystem::is_regular_file(bundled, error);
    const std::array<lv_font_t*, 3> japanese = {&g_sans_jp_12, &g_sans_jp_14, &g_sans_jp_18};
    for (std::size_t size = 0; size < kSizes.size(); ++size) {
        lv_font_t* last = japanese[size];
        if (has_bundled) {
            if (lv_font_t* outline = lv_tiny_ttf_create_file_ex(bundled.c_str(), kSizes[size], LV_FONT_KERNING_NONE,
                                                                kOutlineGlyphCache)) {
                g_outline_fonts.push_back(outline);
                last->fallback = outline;
                last = outline;
            } else {
                spdlog::warn("Fonts: cannot open {}", bundled);
            }
        }
        lv_font_t& system = g_system_fallbacks[size];
        system = lv_font_t{};
        system.get_glyph_dsc = systemFallbackGlyph;
        system.get_glyph_bitmap = noGlyphBitmap;
        system.line_height = last->line_height;
        system.base_line = last->base_line;
        system.user_data = reinterpret_cast<void*>(static_cast<std::intptr_t>(kSizes[size]));
        last->fallback = &system;
    }
    g_initialized = true;
}

void shutdownFontAssets()
{
    if (!g_initialized) {
        return;
    }
    for (lv_font_t* outline : g_outline_fonts) {
        lv_tiny_ttf_destroy(outline);
    }
    g_outline_fonts.clear();
    for (const auto& entry : g_system_fonts) {
        if (entry.second) {
            lv_tiny_ttf_destroy(entry.second);
        }
    }
    g_system_fonts.clear();
    for (lv_font_t& system : g_system_fallbacks) {
        system.fallback = nullptr;
    }
    delete g_finder;
    g_finder = nullptr;
    g_initialized = false;
}

const lv_font_t* font(FontFamily family, FontSize size)
{
    initFontAssets();
    switch (family) {
        case FontFamily::Sans:
            switch (size) {
                case FontSize::Px12:
                    return &g_sans_sc_12;
                case FontSize::Px14:
                    return &g_sans_sc_14;
                case FontSize::Px18:
                    return &g_sans_sc_18;
            }
    }
    return &lv_font_montserrat_14;
}

}  // namespace music
