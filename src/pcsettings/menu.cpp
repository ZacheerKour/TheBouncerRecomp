#include "menu.hpp"

#include <algorithm>
#include <cmath>

namespace pcs {
namespace {

using namespace port_settings;

constexpr Row kRoot[] = {
    {Kind::page, "Display", kCount, Page::display},
    {Kind::page, "Graphics", kCount, Page::graphics},
    {Kind::page, "Performance", kCount, Page::performance},
    {Kind::page, "Audio", kCount, Page::audio},
    {Kind::page, "Controls", kCount, Page::controls},
    {Kind::page, "Buttons and Keys", kCount, Page::keys},
    {Kind::page, "System", kCount, Page::system},
    {Kind::back, "EXIT"},
};
constexpr Row kDisplay[] = {
    {Kind::value, "Full Screen", kFullscreen},
    {Kind::value, "Window Size", kWindowSize},
    {Kind::value, "Aspect Ratio", kAspect},
    {Kind::value, "VSync", kVsync},
    {Kind::value, "Overscan Crop", kOverscan},
    {Kind::defaults, "DEFAULT"},
    {Kind::back, "BACK"},
};
constexpr Row kGraphics[] = {
    {Kind::value, "Resolution", kResolution},
    {Kind::value, "Upscaler", kUpscaler},
    {Kind::value, "Picture Look", kLook},
    {Kind::value, "Text and Menus", kSharp2d},
    {Kind::value, "Textures", kTextures},
    {Kind::defaults, "DEFAULT"},
    {Kind::back, "BACK"},
};
constexpr Row kPerformance[] = {
    {Kind::value, "Show Frame Rate", kShowFps},
    {Kind::value, "Graphics API", kGraphicsApi},
    {Kind::defaults, "DEFAULT"},
    {Kind::back, "BACK"},
};
constexpr Row kAudio[] = {
    {Kind::value, "Volume", kVolume},
    {Kind::value, "Mute in Background", kMuteInBackground},
    {Kind::defaults, "DEFAULT"},
    {Kind::back, "BACK"},
};
constexpr Row kControls[] = {
    {Kind::header, "CONTROLLER"},
    {Kind::value, "Vibration", kRumble},
    {Kind::value, "Stick Dead Zone", kStickDeadzone},
    {Kind::header, "MOUSE"},
    {Kind::value, "Mouse Moves", kMouseStick},
    {Kind::value, "Mouse Speed", kMouseSpeed},
    {Kind::value, "Mouse Direction", kMouseInvert},
    {Kind::defaults, "DEFAULT"},
    {Kind::back, "BACK"},
};
constexpr Row kKeys[] = {
    {Kind::header, "BUTTONS"},
    {Kind::bind, "Cross", kCount, Page::none, keymap::Cross},
    {Kind::bind, "Circle", kCount, Page::none, keymap::Circle},
    {Kind::bind, "Square", kCount, Page::none, keymap::Square},
    {Kind::bind, "Triangle", kCount, Page::none, keymap::Triangle},
    {Kind::bind, "L1", kCount, Page::none, keymap::L1},
    {Kind::bind, "R1", kCount, Page::none, keymap::R1},
    {Kind::bind, "L2", kCount, Page::none, keymap::L2},
    {Kind::bind, "R2", kCount, Page::none, keymap::R2},
    {Kind::bind, "L3", kCount, Page::none, keymap::L3},
    {Kind::bind, "R3", kCount, Page::none, keymap::R3},
    {Kind::bind, "Start", kCount, Page::none, keymap::Start},
    {Kind::bind, "Select", kCount, Page::none, keymap::Select},
    {Kind::header, "LEFT STICK"},
    {Kind::bind, "Up", kCount, Page::none, keymap::LeftUp},
    {Kind::bind, "Down", kCount, Page::none, keymap::LeftDown},
    {Kind::bind, "Left", kCount, Page::none, keymap::LeftLeft},
    {Kind::bind, "Right", kCount, Page::none, keymap::LeftRight},
    {Kind::header, "D-PAD"},
    {Kind::bind, "Up", kCount, Page::none, keymap::DpadUp},
    {Kind::bind, "Down", kCount, Page::none, keymap::DpadDown},
    {Kind::bind, "Left", kCount, Page::none, keymap::DpadLeft},
    {Kind::bind, "Right", kCount, Page::none, keymap::DpadRight},
    {Kind::header, "RIGHT STICK"},
    {Kind::bind, "Up", kCount, Page::none, keymap::RightUp},
    {Kind::bind, "Down", kCount, Page::none, keymap::RightDown},
    {Kind::bind, "Left", kCount, Page::none, keymap::RightLeft},
    {Kind::bind, "Right", kCount, Page::none, keymap::RightRight},
    {Kind::defaults, "DEFAULT"},
    {Kind::back, "BACK"},
};
constexpr Row kSystem[] = {
    {Kind::reset_all, "Reset All Settings"},
    {Kind::quit, "Quit the Game"},
    {Kind::back, "BACK"},
};
constexpr PageInfo kPages[] = {{"PC SETTINGS", kRoot}, {"DISPLAY", kDisplay}, {"GRAPHICS", kGraphics}, {"PERFORMANCE", kPerformance},
                               {"AUDIO", kAudio}, {"CONTROLS", kControls}, {"BUTTONS AND KEYS", kKeys}, {"SYSTEM", kSystem}};
static_assert(std::size(kPages) == static_cast<std::size_t>(Page::count));

constexpr const char *kOnOff[] = {"Off", "On"};
constexpr const char *kScales[] = {"Auto", "1x", "2x"};
constexpr const char *kUpscalers[] = {"Off", "Auto", "Spatial (FSR-style)", "Sharp (cubic)"};
constexpr const char *kLooks[] = {"Crisp", "Crisp + smooth edges", "Soft", "Soft + smooth edges", "Sharp", "Sharp + smooth edges"};
constexpr const char *kCrops[] = {"Off", "3%", "5%", "7%", "10%"};
constexpr const char *kSizes[] = {"Custom", "480p", "720p", "960p", "1080p", "1200p", "1440p", "2160p"};
constexpr const char *kAspects[] = {"4:3", "16:9"};
constexpr const char *kTextureLooks[] = {"Original", "Sharp"};
constexpr const char *kVsyncs[] = {"Off", "On", "Fast (no tearing)"};
constexpr const char *kFilters[] = {"Soft", "Sharp", "Sharpest"};
constexpr const char *kApis[] = {"Automatic", "Direct3D 12", "Vulkan"};
constexpr const char *kSticks[] = {"Nothing", "Left Stick", "Right Stick"};
constexpr const char *kInverts[] = {"Normal", "Left and right reversed", "Up and down reversed", "Both reversed"};
static_assert(std::size(kSizes) == std::size(kWindowHeights) + 1);

// in the order of the numbers in port_settings.hpp
constexpr Value kValues[] = {
    {kOnOff, 0}, {kScales, 0}, {kUpscalers, 1}, {kLooks, 5}, {kCrops, 0}, {kSizes, 2}, {kVsyncs, 2}, {kFilters, 1}, {kApis, 0}, {kOnOff, 0},
    {{}, 100, 0, 100, 5},   // volume
    {kOnOff, 0},
    {{}, 100, 0, 100, 10},  // vibration
    {{}, 0, 0, 50, 5},      // dead zone
    {kSticks, 0},
    {{}, 100, 10, 300, 10},  // mouse speed
    {kInverts, 0},
    {kAspects, 0},
    {kTextureLooks, 0},
};
static_assert(std::size(kValues) == kCount);

}  // namespace

const PageInfo &page_info(Page page) { return kPages[static_cast<int>(page)]; }
const Value &value_info(Setting setting) { return kValues[setting]; }
bool is_button(const Row &row) { return row.kind == Kind::defaults || row.kind == Kind::back; }
bool enabled(const Row &row) {
    return row.kind != Kind::value || !unavailable(row.setting);
}

void Menu::tick() {
    if (notice_frames > 0) --notice_frames;
    if (!binding) return;
    const std::string note = binding_note();
    if (!port_settings::binding()) {
        binding = false;
        say(note);
        sound = Sound::confirm;
    } else if (!note.empty()) {
        say(note);  // why the press was not taken
    }
}

std::string Menu::line() const {
    if (notice_frames > 0) return notice;
    if (binding) return "Press the new key or button. Esc or wait: no change";
    if (row().kind != Kind::value) return "";
    if (const char *why = unavailable(row().setting)) return why;
    return restart_pending(row().setting) ? "Used when the game starts the next time" : "";
}

void Menu::say(const std::string &text) {
    notice = text;
    notice_frames = 150;
}

void Menu::enter(Page next, int at) {
    page = next;
    cursor = at;
    top = 0;
    notice_frames = 0;
    if (row().kind == Kind::header) ++cursor;
}

void Menu::move(int step) {
    const auto rows = page_info(page).rows;
    const int count = static_cast<int>(rows.size());
    do cursor = (cursor + step + count) % count;
    while (rows[cursor].kind == Kind::header);
    if (!is_button(rows[cursor])) {
        // a section's name comes into view with its first row
        const int first = cursor > 0 && rows[cursor - 1].kind == Kind::header ? cursor - 1 : cursor;
        top = std::clamp(top, cursor - kShown + 1, first);
    }
    notice_frames = 0;
    sound = Sound::move;
}

void Menu::change(int step) {
    const Setting setting = row().setting;
    if (const char *why = unavailable(setting)) return say(why);
    const Value &v = value_info(setting);
    const int now = get(setting);
    int to = now;
    if (v.names.empty()) {
        to = std::clamp(now + step * v.step, v.low, v.high);
    } else {
        const int count = static_cast<int>(v.names.size());
        do to = (to + step + count) % count;
        while (to != now && !allowed(setting, to));
    }
    if (to == now) return;
    set(setting, to);
    sound = Sound::move;
}

void Menu::point(int at) {
    if (binding || at == cursor || page_info(page).rows[at].kind == Kind::header) return;
    cursor = at;
    armed = false;
    notice_frames = 0;
    sound = Sound::move;
}

void Menu::slide(float part) {
    const Setting setting = row().setting;
    if (const char *why = unavailable(setting)) return say(why);
    const Value &v = value_info(setting);
    const int to = v.low + v.step * static_cast<int>(std::lround(std::clamp(part, 0.0f, 1.0f) * static_cast<float>(v.high - v.low) / static_cast<float>(v.step)));
    if (to == get(setting)) return;
    set(setting, to);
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
    if (binding) return;
    const bool again = armed;
    armed = false;
    const auto rows = page_info(page).rows;
    switch (action) {
    case Action::up: move(-1); return;
    case Action::down: move(1); return;
    case Action::left:
    case Action::right: {
        const int step = action == Action::left ? -1 : 1;
        if (row().kind == Kind::value) change(step);
        // DEFAULT and BACK sit side by side
        else if (row().kind == Kind::defaults && step > 0) move(1);
        else if (row().kind == Kind::back && step < 0 && rows[cursor - 1].kind == Kind::defaults) move(-1);
        return;
    }
    case Action::back: leave(); return;
    case Action::confirm: break;
    }
    switch (row().kind) {
    case Kind::header: return;
    case Kind::value:
        if (!value_info(row().setting).names.empty()) change(1);  // (a slider moves with left and right)
        return;
    case Kind::back: leave(); return;
    case Kind::bind:
        notice_frames = 0;
        binding = true;
        bind(row().action);
        break;
    case Kind::page:
        enter(row().page, 0);
        break;
    case Kind::defaults:
        for (const Row &r : rows)
            if (r.kind == Kind::value) set(r.setting, value_info(r.setting).standard);
        if (page == Page::keys) default_bindings();
        say("Default settings restored");
        break;
    case Kind::reset_all:
        if (again) {
            for (int i = 0; i < kCount; ++i) set(static_cast<Setting>(i), kValues[i].standard);
            default_bindings();
            say("All PC settings are back to their defaults");
        } else {
            armed = true;
            say("Press again to reset every page");
        }
        break;
    case Kind::quit:
        if (again) {
            say("The game closes");
            quit();
        } else {
            armed = true;
            say("Press again to quit. Progress since the last save is lost.");
        }
        break;
    }
    sound = Sound::confirm;
}

}  // namespace pcs
