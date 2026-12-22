#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

namespace music {

// Finds an installed font for a character, the way desktop apps fall back: it asks fontconfig for
// the best bold sans-serif font that has the character. Bold is the nearest common weight to the
// app's SemiBold, and asking for it keeps fontconfig on sans-serif families. fontconfig is loaded
// at run time, so it is not a build dependency; without it nothing is found. Answers are cached.
class SystemFontFinder {
public:
    SystemFontFinder() = default;
    ~SystemFontFinder();

    SystemFontFinder(const SystemFontFinder&) = delete;
    SystemFontFinder& operator=(const SystemFontFinder&) = delete;

    // A TrueType or OpenType file with the character, or an empty string.
    const std::string& fileFor(std::uint32_t codepoint);

private:
    struct Library;
    Library* _library = nullptr;
    bool _tried = false;
    std::unordered_map<std::uint32_t, std::string> _files;

    bool load();
    std::string find(std::uint32_t codepoint);
};

}  // namespace music
