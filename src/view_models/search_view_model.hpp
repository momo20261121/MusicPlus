#pragma once

#include "core/music_types.hpp"
#include "view_models/list_selection.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace music {

class SearchViewModel {
public:
    bool setSnapshot(std::shared_ptr<const LibrarySnapshot> snapshot);
    void append(std::string_view text);
    void backspace();
    void cycleField();
    void moveSelection(int offset, bool wrap = false);

    const std::string& query() const noexcept;
    const char* fieldName() const noexcept;
    std::size_t fieldIndex() const noexcept;
    std::size_t resultCount() const noexcept;
    std::size_t selectedIndex() const noexcept;
    const Track* resultAt(std::size_t index) const noexcept;

private:
    enum class Field { All, Title, Artist, Album };

    // Each track's fields as search compares them, worked out once per library snapshot.
    struct FoldedTrack {
        std::string title;
        std::string artist;  // the artist and album artist
        std::string album;
    };

    std::shared_ptr<const LibrarySnapshot> _snapshot;
    std::vector<FoldedTrack> _folded;
    std::vector<std::size_t> _results;
    std::string _query;
    Field _field = Field::All;
    ListSelection _selection;

    void updateResults();
    ListSelection::IdAt resultIdAt() const;
};

}  // namespace music
