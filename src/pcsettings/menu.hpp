// PC SETTINGS, the menu itself: pages, rows, cursor and value changes. It knows nothing about the game; bouncer_menu.cpp draws it with
// the game's own functions and feeds it the pad. Modelled on Clock Tower II's pcs_ui.c.
#pragma once

#include "port_settings.hpp"

#include <span>

namespace pcs {

enum class Kind { value, page, defaults, back };
enum class Page { root, display, none };
enum class Action { up, down, left, right, confirm, back };
enum class Sound { none, move, confirm, back };

struct Row {
    Kind kind;
    const char *label;
    port_settings::Setting setting = port_settings::kCount;  // Kind::value
    Page page = Page::none;                                  // Kind::page; none = greyed out, not made yet
};
struct PageInfo {
    const char *title;
    std::span<const Row> rows;
};
struct Value {
    std::span<const char *const> names;
    int standard;  // what DEFAULT sets
};

const PageInfo &page_info(Page page);
const Value &value_info(port_settings::Setting setting);
bool enabled(const Row &row);

struct Menu {
    Page page = Page::root;
    int cursor = 0;
    const char *notice = "";
    int notice_frames = 0;
    Sound sound = Sound::none;  // to play this frame; the caller clears it
    bool closed = false;        // left from the root page

    void open() { *this = Menu{}; }
    void act(Action action);
    void tick() { if (notice_frames > 0) --notice_frames; }

private:
    void enter(Page next, int row);
    void move(int step);
    void change(int step);
    void leave();
    void say(const char *text);
};

}  // namespace pcs
