#include "core/text_fold.hpp"

#include <algorithm>
#include <cstdint>
#include <iterator>

namespace music {
namespace {

struct FoldEntry {
    char32_t code;
    const char* folded;
};

constexpr FoldEntry kFoldTable[] = {
#include "core/text_fold_table.inc"
};

// Reads one code point and moves `pos` past it; malformed bytes come back as themselves.
char32_t decode(std::string_view text, std::size_t& pos)
{
    const auto byte = static_cast<unsigned char>(text[pos]);
    std::size_t length = 0;
    if (byte < 0x80) {
        length = 1;
    } else if ((byte >> 5) == 0x6) {
        length = 2;
    } else if ((byte >> 4) == 0xE) {
        length = 3;
    } else if ((byte >> 3) == 0x1E) {
        length = 4;
    }
    if (length == 0 || pos + length > text.size()) {
        ++pos;
        return byte;
    }
    char32_t code = length == 1 ? byte : byte & (0xFF >> (length + 1));
    for (std::size_t index = 1; index < length; ++index) {
        const auto next = static_cast<unsigned char>(text[pos + index]);
        if ((next & 0xC0) != 0x80) {
            ++pos;
            return byte;
        }
        code = (code << 6) | (next & 0x3F);
    }
    pos += length;
    return code;
}

void encode(char32_t code, std::string& out)
{
    if (code < 0x80) {
        out.push_back(static_cast<char>(code));
    } else if (code < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (code >> 6)));
        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    } else if (code < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (code >> 12)));
        out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (code >> 18)));
        out.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    }
}

}  // namespace

std::string foldForSearch(std::string_view utf8)
{
    std::string out;
    out.reserve(utf8.size());
    std::size_t pos = 0;
    while (pos < utf8.size()) {
        char32_t code = decode(utf8, pos);
        if (code >= 0xFF01 && code <= 0xFF5E) {
            code -= 0xFEE0;  // full-width ASCII
        } else if (code == 0x3000) {
            code = ' ';  // full-width space
        } else if (code >= 0x30A1 && code <= 0x30F6) {
            code -= 0x60;  // katakana to hiragana
        }
        if (code < 0x80) {
            out.push_back(code >= 'A' && code <= 'Z' ? static_cast<char>(code - 'A' + 'a') : static_cast<char>(code));
            continue;
        }
        const auto found = std::lower_bound(std::begin(kFoldTable), std::end(kFoldTable), code,
                                            [](const FoldEntry& entry, char32_t value) { return entry.code < value; });
        if (found != std::end(kFoldTable) && found->code == code) {
            out.append(found->folded);
        } else {
            encode(code, out);
        }
    }
    return out;
}

}  // namespace music
