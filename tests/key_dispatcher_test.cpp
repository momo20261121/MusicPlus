#include "core/help_content.hpp"
#include "input/key_dispatcher.hpp"
#include "input/music_keys.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

using music::Key;
using music::Trigger;
namespace key = music::music_key;

void require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

struct TestResponder final : music::Responder {
    music::KeyMap map;
    bool is_modal = false;
    bool takes_text = false;
    std::string text;
    std::vector<std::pair<Key, bool>> edges;

    explicit TestResponder(std::string heading = {}) : map(std::move(heading)) {}
    void keyMaps(std::vector<const music::KeyMap*>& maps) const override { maps.push_back(&map); }
    bool modal() const override { return is_modal; }
    bool acceptsText() const override { return takes_text; }
    void insertText(std::string_view typed) override { text += typed; }
    void keyStateChanged(Key changed, bool down) override { edges.emplace_back(changed, down); }
};

struct Harness {
    std::vector<music::Responder*> chain;
    bool awake = true;
    int wakes = 0;
    std::string hint;
    music::KeyDispatcher dispatcher;

    explicit Harness(bool text_from_keys = true)
        : dispatcher({
                         [this] { return chain; },
                         [](Key raw) { return raw == 'f' ? key::Up : raw; },
                         [this](bool always) {
                             if (awake || always) {
                                 return true;
                             }
                             awake = true;
                             ++wakes;
                             return false;
                         },
                         [this](const std::string& text) { hint = text; },
                         [this] { hint.clear(); },
                     },
                     text_from_keys)
    {
    }

    void tap(Key raw, std::uint32_t at)
    {
        dispatcher.press(raw, at);
        dispatcher.release(raw, at + 10);
    }
};

void testTriggers()
{
    TestResponder page;
    int presses = 0, taps = 0, holds = 0, repeats = 0;
    page.map.bind(key::Left, Trigger::Press, "Left", [&] { ++presses; });
    page.map.bind(key::Enter, Trigger::Tap, "Open", [&] { ++taps; });
    music::Binding& hold = page.map.bind(key::Enter, Trigger::Hold, "Menu", [&] { ++holds; });
    hold.hold_hint = "Hold for menu";
    page.map.bind(key::Down, Trigger::Repeat, "Down", [&] { ++repeats; });
    Harness harness;
    harness.chain = {&page};

    harness.tap(key::Left, 0);
    require(presses == 1, "a Press binding did not run on key down");

    harness.dispatcher.press(key::Enter, 100);
    require(harness.hint == "Hold for menu", "the hold hint did not appear");
    harness.dispatcher.update(400);
    harness.dispatcher.release(key::Enter, 450);
    require(taps == 1 && holds == 0 && harness.hint.empty(), "a short press was not a tap");

    harness.dispatcher.press(key::Enter, 1000);
    harness.dispatcher.press(key::Enter, 1100);  // hardware auto-repeat is ignored
    harness.dispatcher.update(1500);
    harness.dispatcher.update(1600);
    harness.dispatcher.release(key::Enter, 1700);
    require(holds == 1 && taps == 1, "a long press did not run the hold once and skip the tap");
    require(page.edges.size() == 6 && page.edges.back() == std::make_pair(key::Enter, false),
            "key state edges were not reported");

    harness.dispatcher.press(key::Down, 2000);
    require(repeats == 1, "a Repeat binding did not run on key down");
    harness.dispatcher.update(2000 + music::KeyDispatcher::kRepeatDelayMs - 1);
    require(repeats == 1, "a Repeat binding repeated before the delay");
    harness.dispatcher.update(2000 + music::KeyDispatcher::kRepeatDelayMs);
    require(repeats == 2, "a held Repeat binding did not repeat after the delay");
    harness.dispatcher.update(2000 + music::KeyDispatcher::kRepeatDelayMs + music::KeyDispatcher::kRepeatIntervalMs);
    require(repeats == 3, "a held Repeat binding did not repeat at the interval");
    // A slow frame runs one repeat, not every one it missed, and the next comes an interval later.
    const std::uint32_t late = 2000 + music::KeyDispatcher::kRepeatDelayMs + 6 * music::KeyDispatcher::kRepeatIntervalMs;
    harness.dispatcher.update(late);
    require(repeats == 4, "a slow frame ran a burst of repeats");
    harness.dispatcher.update(late + music::KeyDispatcher::kRepeatIntervalMs - 1);
    require(repeats == 4, "the repeat after a slow frame came early");
    harness.dispatcher.update(late + music::KeyDispatcher::kRepeatIntervalMs);
    require(repeats == 5, "repeating did not go on after a slow frame");
    harness.dispatcher.release(key::Down, 3000);
    harness.dispatcher.update(3500);
    require(repeats == 5, "a released key kept repeating");

    // A Press binding beside a Repeat binding takes the first press; Repeat runs only after the delay.
    int first_presses = 0, later_repeats = 0;
    page.map.bind(key::Up, Trigger::Press, "Up", [&] { ++first_presses; });
    page.map.bind(key::Up, Trigger::Repeat, "Up", [&] { ++later_repeats; });
    harness.dispatcher.press(key::Up, 4000);
    require(first_presses == 1 && later_repeats == 0, "a fresh press did not run only the Press binding");
    harness.dispatcher.update(4000 + music::KeyDispatcher::kRepeatDelayMs);
    require(first_presses == 1 && later_repeats == 1, "holding the key did not run the Repeat binding");
    harness.dispatcher.release(key::Up, 4800);
}

void testChain()
{
    TestResponder overlay, page, app("On every screen");
    std::string ran;
    overlay.is_modal = true;
    overlay.map.bind(key::Escape, Trigger::Tap, "", [&] { ran = "overlay"; });
    page.map.bind(key::Escape, Trigger::Tap, "Back to center", [&] { ran = "page"; });
    page.map.bind(key::Up, Trigger::Press, {"Disabled", [&] { ran = "disabled"; }, [] { return false; }});
    app.map.bind(key::Up, Trigger::Press, "Up", [&] { ran = "app up"; });
    app.map.bind(key::Tab, Trigger::Press, "Settings", [&] { ran = "app tab"; });
    app.map.bind(key::PlayPause, Trigger::Tap, "Play", [&] { ran = "media"; }).always = true;
    Harness harness;

    harness.chain = {&page, &app};
    harness.tap(key::Escape, 0);
    require(ran == "page", "the page did not override the app binding");
    harness.tap('f', 20);
    require(ran == "app up", "a disabled binding or the alias did not fall through");

    harness.chain = {&overlay, &page, &app};
    harness.tap(key::Escape, 40);
    require(ran == "overlay", "the overlay did not take its key");
    ran.clear();
    harness.tap(key::Tab, 60);
    require(ran.empty(), "a modal overlay let a non-media key through");
    harness.tap(key::PlayPause, 80);
    require(ran == "media", "a modal overlay blocked a media key");
}

void testText()
{
    TestResponder search, app;
    search.takes_text = true;
    std::string ran;
    search.map.bind(key::Tab, Trigger::Press, "Field", [&] { ran = "field"; });
    search.map.bind('F', Trigger::Press, "Previous result", [&] { ran = "previous"; });
    app.map.bind('h', Trigger::Press, "Help", [&] { ran = "help"; });
    app.map.bind(key::Up, Trigger::Press, "Up", [&] { ran = "up"; });

    Harness device(true);
    device.chain = {&search, &app};
    device.tap('h', 0);
    device.tap('f', 20);
    require(search.text == "hf" && ran.empty(), "a text field did not take letters before app shortcuts");
    device.tap('F', 40);
    require(ran == "previous" && search.text == "hf", "the text field's own binding did not win over typing");
    device.tap(key::Tab, 60);
    require(ran == "field", "a text page binding did not run");

    Harness desktop(false);
    desktop.chain = {&search, &app};
    search.text.clear();
    ran.clear();
    desktop.tap('h', 0);
    desktop.dispatcher.text("h");
    require(search.text == "h" && ran.empty(), "desktop text was typed twice or ran a shortcut");
    desktop.chain = {&app};
    desktop.dispatcher.text("x");
    desktop.tap('h', 20);
    require(search.text == "h" && ran == "help", "text leaked without a text field or the shortcut failed");

    // SDL sends a key's text after its key down. When F opens Search, its "f" stays out of the query.
    TestResponder opened;
    opened.takes_text = true;
    TestResponder browser;
    Harness preview(false);
    browser.map.bind(key::Up, Trigger::Press, "Search", [&] { preview.chain = {&opened, &browser}; });
    preview.chain = {&browser};
    preview.dispatcher.press('f', 0);
    preview.dispatcher.text("f");
    preview.dispatcher.release('f', 10);
    require(opened.text.empty(), "the key that opened a text field was typed into it");
    preview.dispatcher.text("f");
    require(opened.text == "f", "typing after the shortcut key went missing");
}

void testWake()
{
    TestResponder app;
    int plays = 0, opens = 0;
    app.map.bind(key::Enter, Trigger::Tap, "Open", [&] { ++opens; });
    app.map.bind(key::PlayPause, Trigger::Tap, "Play", [&] { ++plays; }).always = true;
    Harness harness;
    harness.chain = {&app};

    harness.awake = false;
    harness.tap(key::PlayPause, 0);
    require(plays == 1 && !harness.awake, "a media key did not work with the screen off");
    harness.tap(key::Enter, 20);
    require(opens == 0 && harness.awake && harness.wakes == 1, "the waking key was not swallowed");
    harness.tap(key::Enter, 40);
    require(opens == 1, "keys did not work after waking");
}

void testHelp()
{
    TestResponder page, app("On every screen");
    page.map.bind(key::Left, Trigger::Press, "Browse covers", [] {});
    page.map.bind(key::Right, Trigger::Press, "Browse covers", [] {});
    page.map.bind(key::Up, Trigger::Press, {"Hidden while off", [] {}, [] { return false; }});
    page.map.bind(' ', Trigger::Press, "", [] {});
    page.map.bind(key::Escape, Trigger::Tap, "Back to the center card", [] {});
    app.map.bind(key::Escape, Trigger::Tap, "Back", [] {});
    app.map.bind(key::Tab, Trigger::Press, "Settings", [] {});
    app.map.note({"F", "X"}, "Arrow keys");

    const music::HelpContent help = music::buildHelp("Cover Flow", {&page, &app});
    require(help.title == "Cover Flow shortcuts", "the Help title is wrong");
    require(help.sections.size() == 2, "Help did not make one section per key map");
    const auto& rows = help.sections[0].rows;
    require(rows.size() == 2 && rows[0].action == "Browse covers" && rows[0].keys == std::vector<std::string>{"←", "→"},
            "Help did not merge keys that share an action, or showed a hidden binding");
    require(help.sections[1].rows[0].action == "Settings", "Help showed an app binding the page overrides");
    require(help.sections[1].heading == "On every screen" && help.sections[1].rows.size() == 2 &&
                help.sections[1].rows[1].keys == std::vector<std::string>{"F", "X"},
            "the app section or a note is wrong");
}

}  // namespace

// A held key stops acting once its page leaves or a menu opens over it; media keys go on.
void testOwnerLeaves()
{
    TestResponder cover_flow, search, menu, app;
    menu.is_modal = true;
    int quits = 0, moves = 0, volume = 0;
    music::Binding& exit = cover_flow.map.bind(key::Escape, Trigger::Hold, "Exit", [&] { ++quits; });
    exit.hold_hint = "Hold ESC to exit";
    cover_flow.map.bind(key::Down, Trigger::Repeat, "Down", [&] { ++moves; });
    app.map.bind(key::VolumeUp, Trigger::Repeat, "Volume", [&] { ++volume; }).always = true;
    Harness harness;

    harness.chain = {&cover_flow, &app};
    harness.dispatcher.press(key::Escape, 0);
    harness.chain = {&search, &app};  // another key opened Search before the hold was due
    harness.dispatcher.update(100);
    require(harness.hint.empty(), "the hold hint stayed over another page");
    harness.dispatcher.update(1000);
    harness.dispatcher.release(key::Escape, 1100);
    require(quits == 0, "a hold ran after its page left");

    harness.chain = {&cover_flow, &app};
    harness.dispatcher.press(key::Down, 2000);
    harness.dispatcher.press(key::VolumeUp, 2000);
    require(moves == 1 && volume == 1, "Repeat bindings did not run on key down");
    harness.chain = {&menu, &cover_flow, &app};
    harness.dispatcher.update(2000 + music::KeyDispatcher::kRepeatDelayMs);
    require(moves == 1, "a held arrow kept moving the list under a menu");
    require(volume == 2, "a menu stopped a held volume key");
    harness.dispatcher.release(key::Down, 2500);
    harness.dispatcher.release(key::VolumeUp, 2500);
}

int main()
{
    testTriggers();
    testChain();
    testText();
    testWake();
    testHelp();
    testOwnerLeaves();
    std::cout << "key dispatcher tests passed\n";
    return 0;
}
