#pragma once

#include "pages/app_context.hpp"
#include "pages/page.hpp"
#include "view_models/search_view_model.hpp"
#include "views/search_view.hpp"

namespace music {

// Searches the library as you type. It takes printable keys, so letter shortcuts and
// Help stay out of the way of typing.
class SearchPage final : public Page {
public:
    explicit SearchPage(AppContext& app);

    std::string helpTitle() const override { return {}; }
    bool acceptsText() const override { return true; }
    void insertText(std::string_view text) override;
    void enter(lv_obj_t* screen) override;
    void leave() override;
    void update(float delta_seconds) override;

private:
    AppContext& _app;
    SearchViewModel _view_model;
    SearchView _view;

    void moveSelection(int offset, bool wrap);
    void playSelected();
};

}  // namespace music
