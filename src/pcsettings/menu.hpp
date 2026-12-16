// PC SETTINGS, the menu itself: pages, rows, cursor and value changes. It knows nothing about the game; bouncer_menu.cpp draws it with
// the game's own functions and feeds it the pad. Modelled on Clock Tower II's pcs_ui.c.
#pragma once

#include "port_settings.hpp"

#include <span>
#include <string>

namespace pcs {

// header: a section's name, the cursor passes it. defaults and back are the buttons below the rows.
enum class Kind { header, value, bind, page, reset_all, quit, defaults, back };
enum class Page { root, display, graphics, performance, audio, controls, keys, system, count, none = count };
enum class Action { up, down, left, right, confirm, back };
enum class Sound { none, move, confirm, back };

struct Row {
    Kind kind;
    const char *label;
    port_settings::Setting setting = port_settings::kCount;  // Kind::value
    Page page = Page::none;                                  // Kind::page
    int action = 0;                                          // Kind::bind: the keymap::Action
};
struct PageInfo {
    const char *title;
    std::span<const Row> rows;
};
struct Value {
    std::span<const char *const> names;  // empty: a slider in percent
    int standard;                        // what DEFAULT sets
    int low = 0, high = 0, step = 1;     // slider
};

const PageInfo &page_info(Page page);
const Value &value_info(port_settings::Setting setting);
bool enabled(const Row &row);
bool is_button(const Row &row);  // DEFAULT, BACK, EXIT

struct Menu {
    static constexpr int kShown = 7;  // rows on the screen at once

    Page page = Page::root;
    int cursor = 0;
    int top = 0;  // first row shown
    std::string notice;
    int notice_frames = 0;
    Sound sound = Sound::none;  // to play this frame; the caller clears it
    bool closed = false;        // left from the root page

    void open() { *this = Menu{}; }
    void act(Action action);
    void point(int row);     // the mouse is over a row that is on the screen
    void slide(float part);  // the mouse holds the slider of the row, so far along it
    void tick();
    bool waiting() const { return binding; }  // for the new key or button
    std::string line() const;  // the text below the rows: the notice, or what there is to know about the row

private:
    bool armed = false;    // reset_all and quit ask for a second press
    bool binding = false;  // waiting for the new key or button

    const Row &row() const { return page_info(page).rows[cursor]; }
    void enter(Page next, int row);
    void move(int step);
    void change(int step);
    void leave();
    void say(const std::string &text);
};

}  // namespace pcs
