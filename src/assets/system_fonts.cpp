#include "assets/system_fonts.hpp"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <utility>
#include <vector>

#include <dlfcn.h>

namespace music {
namespace {

// The few fontconfig declarations used here, from <fontconfig/fontconfig.h>.
using FcChar8 = unsigned char;
using FcChar32 = unsigned int;
using FcBool = int;
struct FcConfig;
struct FcPattern;
struct FcCharSet;
struct FcFontSet {
    int nfont;
    int sfont;
    FcPattern** fonts;
};
constexpr int kFcResultMatch = 0;
constexpr int kFcMatchPattern = 0;

constexpr const char* kPattern = "sans-serif:weight=bold";

bool drawableFile(const std::string& path)
{
    std::string extension = std::filesystem::path(path).extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    return extension == ".ttf" || extension == ".otf" || extension == ".ttc";
}

}  // namespace

struct SystemFontFinder::Library {
    void* handle = nullptr;
    FcConfig* config = nullptr;
    FcConfig* (*init)() = nullptr;
    void (*config_destroy)(FcConfig*) = nullptr;
    FcPattern* (*name_parse)(const FcChar8*) = nullptr;
    void (*pattern_destroy)(FcPattern*) = nullptr;
    FcCharSet* (*charset_create)() = nullptr;
    FcBool (*charset_add_char)(FcCharSet*, FcChar32) = nullptr;
    FcBool (*charset_has_char)(const FcCharSet*, FcChar32) = nullptr;
    void (*charset_destroy)(FcCharSet*) = nullptr;
    FcBool (*pattern_add_charset)(FcPattern*, const char*, const FcCharSet*) = nullptr;
    FcBool (*config_substitute)(FcConfig*, FcPattern*, int) = nullptr;
    void (*default_substitute)(FcPattern*) = nullptr;
    FcFontSet* (*font_sort)(FcConfig*, FcPattern*, FcBool, FcCharSet**, int*) = nullptr;
    void (*font_set_destroy)(FcFontSet*) = nullptr;
    int (*pattern_get_string)(const FcPattern*, const char*, int, FcChar8**) = nullptr;
    int (*pattern_get_charset)(const FcPattern*, const char*, int, FcCharSet**) = nullptr;
    int (*pattern_get_integer)(const FcPattern*, const char*, int, int*) = nullptr;
    FcCharSet* (*charset_copy)(FcCharSet*) = nullptr;
    // Fonts already chosen, with their characters, so later characters reuse them.
    std::vector<std::pair<std::string, FcCharSet*>> chosen;

    template <typename Function>
    bool resolve(Function& function, const char* name)
    {
        function = reinterpret_cast<Function>(dlsym(handle, name));
        return function != nullptr;
    }
};

SystemFontFinder::~SystemFontFinder()
{
    if (!_library) {
        return;
    }
    for (auto& font : _library->chosen) {
        _library->charset_destroy(font.second);
    }
    if (_library->config) {
        _library->config_destroy(_library->config);
    }
    dlclose(_library->handle);
    delete _library;
}

const std::string& SystemFontFinder::fileFor(std::uint32_t codepoint)
{
    const auto found = _files.find(codepoint);
    if (found != _files.end()) {
        return found->second;
    }
    return _files.emplace(codepoint, find(codepoint)).first->second;
}

bool SystemFontFinder::load()
{
    if (_tried) {
        return _library != nullptr;
    }
    _tried = true;
    void* handle = dlopen("libfontconfig.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        spdlog::info("Fonts: fontconfig is not available, so only the bundled fonts are used");
        return false;
    }
    auto* library = new Library;
    library->handle = handle;
    const bool resolved = library->resolve(library->init, "FcInitLoadConfigAndFonts") &&
                          library->resolve(library->config_destroy, "FcConfigDestroy") &&
                          library->resolve(library->name_parse, "FcNameParse") &&
                          library->resolve(library->pattern_destroy, "FcPatternDestroy") &&
                          library->resolve(library->charset_create, "FcCharSetCreate") &&
                          library->resolve(library->charset_add_char, "FcCharSetAddChar") &&
                          library->resolve(library->charset_has_char, "FcCharSetHasChar") &&
                          library->resolve(library->charset_destroy, "FcCharSetDestroy") &&
                          library->resolve(library->pattern_add_charset, "FcPatternAddCharSet") &&
                          library->resolve(library->config_substitute, "FcConfigSubstitute") &&
                          library->resolve(library->default_substitute, "FcDefaultSubstitute") &&
                          library->resolve(library->font_sort, "FcFontSort") &&
                          library->resolve(library->font_set_destroy, "FcFontSetDestroy") &&
                          library->resolve(library->pattern_get_string, "FcPatternGetString") &&
                          library->resolve(library->pattern_get_charset, "FcPatternGetCharSet") &&
                          library->resolve(library->pattern_get_integer, "FcPatternGetInteger") &&
                          library->resolve(library->charset_copy, "FcCharSetCopy");
    if (resolved) {
        library->config = library->init();
    }
    if (!resolved || !library->config) {
        spdlog::warn("Fonts: cannot use fontconfig");
        dlclose(handle);
        delete library;
        return false;
    }
    _library = library;
    return true;
}

std::string SystemFontFinder::find(std::uint32_t codepoint)
{
    if (!load()) {
        return {};
    }
    Library& fc = *_library;
    // A font already in use that has the character keeps a title in one typeface and spares a
    // search through every installed font.
    for (const auto& font : fc.chosen) {
        if (fc.charset_has_char(font.second, codepoint)) {
            return font.first;
        }
    }
    FcPattern* pattern = fc.name_parse(reinterpret_cast<const FcChar8*>(kPattern));
    FcCharSet* wanted = fc.charset_create();
    if (!pattern || !wanted) {
        if (pattern) {
            fc.pattern_destroy(pattern);
        }
        if (wanted) {
            fc.charset_destroy(wanted);
        }
        return {};
    }
    fc.charset_add_char(wanted, codepoint);
    fc.pattern_add_charset(pattern, "charset", wanted);
    fc.config_substitute(fc.config, pattern, kFcMatchPattern);
    fc.default_substitute(pattern);

    // Best match first; take the first font that has the character and that the TrueType
    // renderer can draw. It draws only the first font of a collection file.
    std::string file;
    int result = 0;
    if (FcFontSet* fonts = fc.font_sort(fc.config, pattern, 0, nullptr, &result)) {
        for (int index = 0; index < fonts->nfont && file.empty(); ++index) {
            FcPattern* candidate = fonts->fonts[index];
            FcCharSet* charset = nullptr;
            FcChar8* path = nullptr;
            int face = 0;
            if (fc.pattern_get_charset(candidate, "charset", 0, &charset) != kFcResultMatch ||
                !fc.charset_has_char(charset, codepoint) ||
                fc.pattern_get_string(candidate, "file", 0, &path) != kFcResultMatch ||
                !drawableFile(reinterpret_cast<const char*>(path))) {
                continue;
            }
            if (fc.pattern_get_integer(candidate, "index", 0, &face) == kFcResultMatch && face != 0) {
                continue;
            }
            file = reinterpret_cast<const char*>(path);
            fc.chosen.emplace_back(file, fc.charset_copy(charset));
            spdlog::info("Fonts: falls back to {}", file);
        }
        fc.font_set_destroy(fonts);
    }
    fc.charset_destroy(wanted);
    fc.pattern_destroy(pattern);
    return file;
}

}  // namespace music
