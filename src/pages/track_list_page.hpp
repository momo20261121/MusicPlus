#pragma once

#include "pages/app_context.hpp"
#include "pages/page.hpp"
#include "view_models/album_list_view_model.hpp"
#include "views/track_list_view.hpp"

namespace music {

// An album's tracks under its cover, title, and artist.
class TrackListPage final : public Page {
public:
    explicit TrackListPage(AppContext& app);

    void setAlbum(const Album& album);
    // Go to Song over an open track list: shows `album` and remembers the one shown before, so
    // closing this copy brings it back.
    void pushAlbum(const Album& album);
    // Keeps one remembered album for each track list below the top one: with fewer open, brings
    // back the album shown before, with its selection.
    void syncHistory(std::size_t open_lists);
    void selectTrack(std::int64_t track_id) { _view_model.selectTrack(track_id); }

    std::string helpTitle() const override { return "Track List"; }
    void enter(lv_obj_t* screen) override;
    void leave() override;
    void update(float delta_seconds) override;
    void draw() override;
    void keyStateChanged(Key key, bool down) override;

private:
    AppContext& _app;
    AlbumListViewModel _view_model;
    struct Shown {
        std::string album_id;
        std::int64_t track_id = 0;  // the selected track, or 0 for the header
    };
    std::vector<Shown> _history;  // what the track lists under the top one show
    TrackListView _view;

    void activateSelected();
    void changeTrackSort(const AppSettings& settings);
    void showSortMenu();
};

}  // namespace music
