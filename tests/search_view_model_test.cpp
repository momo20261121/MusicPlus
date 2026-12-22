#include "view_models/search_view_model.hpp"

#include "core/text_fold.hpp"

#include <cstdlib>
#include <iostream>

namespace {

void require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

}  // namespace

void testFolding()
{
    require(music::foldForSearch("Beyoncé") == "beyonce", "an accent was not dropped");
    require(music::foldForSearch("Ærøskøbing STRAßE") == "aeroskobing strasse", "special Latin letters did not fold");
    require(music::foldForSearch("ＡＢＣ１２３") == "abc123", "full-width letters did not become ASCII");
    require(music::foldForSearch("カタカナ") == "かたかな", "katakana did not become hiragana");
    require(music::foldForSearch("ΆΛΦΑ Ёлка") == "αλφα елка", "Greek or Cyrillic did not fold");
    require(music::foldForSearch("寓言") == "寓言", "kanji changed");
    require(music::foldForSearch("Tiếng Việt") == "tieng viet", "Vietnamese did not fold");

    auto snapshot = std::make_shared<music::LibrarySnapshot>();
    snapshot->tracks.resize(2);
    snapshot->tracks[0].id = 1;
    snapshot->tracks[0].artist = "Beyoncé";
    snapshot->tracks[1].id = 2;
    snapshot->tracks[1].path = "/music/Untitled Demo.wav";
    music::SearchViewModel search;
    search.setSnapshot(snapshot);
    search.append("BEYONCE");
    require(search.resultCount() == 1 && search.resultAt(0)->id == 1, "an unaccented query missed an accented artist");
    while (!search.query().empty()) {
        search.backspace();
    }
    search.append("demo");
    require(search.resultCount() == 1 && search.resultAt(0)->id == 2, "a file name did not stand in for the title");
}

int main()
{
    testFolding();

    auto snapshot = std::make_shared<music::LibrarySnapshot>();
    snapshot->tracks.resize(3);
    snapshot->tracks[0].id = 1;
    snapshot->tracks[0].title = "Blue Moon";
    snapshot->tracks[1].id = 2;
    snapshot->tracks[1].artist = "Blue Quarter";
    snapshot->tracks[1].album_artist = "The Quartet";
    snapshot->tracks[2].id = 3;
    snapshot->tracks[2].album = "青い Blue";

    music::SearchViewModel search;
    search.setSnapshot(snapshot);
    require(search.resultCount() == 0, "empty query returned tracks");
    search.append("  bLUe ");
    require(search.resultCount() == 3, "all-fields search missed matching metadata");
    search.moveSelection(1);
    require(search.resultAt(search.selectedIndex())->id == 2, "selection did not advance");

    auto reordered = std::make_shared<music::LibrarySnapshot>(*snapshot);
    std::swap(reordered->tracks[0], reordered->tracks[1]);
    search.setSnapshot(reordered);
    require(search.resultAt(search.selectedIndex())->id == 2, "refresh lost the selected track");

    search.cycleField();
    require(search.resultCount() == 1 && search.resultAt(0)->id == 1, "title filter returned wrong track");
    search.cycleField();
    require(search.resultCount() == 1 && search.resultAt(0)->id == 2, "artist filter returned wrong track");
    search.cycleField();
    require(search.resultCount() == 1 && search.resultAt(0)->id == 3, "album filter returned wrong track");

    while (!search.query().empty()) {
        search.backspace();
    }
    search.append("青い");
    require(search.resultCount() == 1, "album filter missed a UTF-8 query");
    search.backspace();
    require(search.query() == "青" && search.resultCount() == 1, "backspace left a partial UTF-8 character");
    search.append("x");
    require(search.resultAt(0) == nullptr && search.selectedIndex() == 0, "no matches left an active result");
    search.setSnapshot(nullptr);
    require(search.resultCount() == 0, "clearing the snapshot left stale results");
}
