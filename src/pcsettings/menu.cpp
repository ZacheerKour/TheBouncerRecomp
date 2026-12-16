#include "menu.hpp"

namespace pcs {
namespace {

using namespace port_settings;

constexpr Row kRoot[] = {
    {Kind::page, "Display", kCount, Page::display},
    {Kind::page, "Graphics"},
    {Kind::page, "Performance"},
    {Kind::page, "Audio"},
    {Kind::page, "Controls"},
    {Kind::page, "Buttons and Keys"},
    {Kind::page, "System"},
    {Kind::back, "EXIT"},
};
constexpr Row kDisplay[] = {
    {Kind::value, "Full Screen", kFullscreen},
    {Kind::value, "Resolution", kResolution},
    {Kind::value, "Upscaler", kUpscaler},
    {Kind::value, "Picture Look", kLook},
    {Kind::value, "Overscan Crop", kOverscan},
    {Kind::defaults, "DEFAULT"},
    {Kind::back, "BACK"},
};
constexpr PageInfo kPages[] = {{"PC SETTINGS", kRoot}, {"DISPLAY", kDisplay}};

// in the order of the numbers in port_settings.hpp
constexpr const char *kOnOff[] = {"Off", "On"};
constexpr const char *kScales[] = {"Auto", "1x", "2x", "3x", "4x"};
constexpr const char *kUpscalers[] = {"Off", "Auto", "Spatial (FSR-style)", "Sharp (cubic)"};
constexpr const char *kLooks[] = {"Crisp", "Crisp + smooth edges", "Soft", "Soft + smooth edges", "Sharp", "Sharp + smooth edges"};
constexpr const char *kCrops[] = {"Off", "3%", "5%", "7%", "10%"};
constexpr Value kValues[kCount] = {{kOnOff, 0}, {kScales, 0}, {kUpscalers, 1}, {kLooks, 5}, {kCrops, 0}};

}  // namespace

const PageInfo &page_info(Page page) { return kPages[static_cast<int>(page)]; }
const Value &value_info(Setting setting) { return kValues[setting]; }
bool enabled(const Row &row) { return row.kind != Kind::page || row.page != Page::none; }

void Menu::say(const char *text) {
    notice = text;
    notice_frames = 150;
}

void Menu::enter(Page next, int row) {
    page = next;
    cursor = row;
    notice_frames = 0;
}

void Menu::move(int step) {
    const int count = static_cast<int>(page_info(page).rows.size());
    cursor = (cursor + step + count) % count;
    notice_frames = 0;
    sound = Sound::move;
}

void Menu::change(int step) {
    const Setting setting = page_info(page).rows[cursor].setting;
    const int count = static_cast<int>(value_info(setting).names.size());
    set(setting, (get(setting) + step + count) % count);
    sound = Sound::move;
}

void Menu::leave() {
    sound = Sound::back;
    if (page == Page::root) {
        closed = true;
        return;
    }
    const auto rows = page_info(Page::root).rows;
    int from = 0;
    while (rows[from].page != page) ++from;
    enter(Page::root, from);
}

void Menu::act(Action action) {
    const auto rows = page_info(page).rows;
    const Row &row = rows[cursor];
    switch (action) {
    case Action::up: move(-1); return;
    case Action::down: move(1); return;
    case Action::left:
    case Action::right: {
        const int step = action == Action::left ? -1 : 1;
        if (row.kind == Kind::value) change(step);
        // DEFAULT and BACK sit side by side
        else if (row.kind == Kind::defaults && step > 0) move(1);
        else if (row.kind == Kind::back && step < 0 && rows[cursor - 1].kind == Kind::defaults) move(-1);
        return;
    }
    case Action::back: leave(); return;
    case Action::confirm: break;
    }
    switch (row.kind) {
    case Kind::value: change(1); return;
    case Kind::back: leave(); return;
    case Kind::page:
        if (!enabled(row)) return say("Not available yet");
        enter(row.page, 0);
        break;
    case Kind::defaults:
        for (const Row &r : rows)
            if (r.kind == Kind::value) set(r.setting, value_info(r.setting).standard);
        say("Default settings restored");
        break;
    }
    sound = Sound::confirm;
}

}  // namespace pcs
