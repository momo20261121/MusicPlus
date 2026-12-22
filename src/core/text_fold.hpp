#pragma once

#include <string>
#include <string_view>

namespace music {

// Text as search compares it: lowercase, without accents ("Beyoncé" as "beyonce", "Ά" as "α"),
// full-width letters as ASCII ("ＡＢＣ" as "abc"), and katakana as hiragana ("カ" as "か").
// Everything else, such as kanji, stays as it is.
std::string foldForSearch(std::string_view utf8);

}  // namespace music
