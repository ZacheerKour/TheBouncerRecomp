// PC SETTINGS inside The Bouncer's own Options screen: a fifth tile on its top page and our page behind it, drawn and sounded by the
// game's functions. Addresses and structures: docs/OPTIONS_MENU_RE.md. The hooked instructions are listed in probes.txt.
#include "game_text.hpp"
#include "menu.hpp"

#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

using namespace ps2;

namespace {

// The Options screen's variables
constexpr std::uint32_t kCursor = 0x390FB0, kSubPage = 0x391318, kPage = 0x391340, kFrame = 0x346F74, kReady = 0x346F7C,
                        kPressedButton = 0x346F84, kPadIndex = 0x391134, kPadPressed = 0x390E58, kPadNow = 0x390E68;
// The game uses cursor 0 to 3 for its tiles and 4 for EXIT, and opens page cursor + 1.
constexpr std::uint32_t kExit = 4, kOurTile = 5, kOurPage = kOurTile + 1;
constexpr std::uint32_t kUp = 0x1000, kRight = 0x2000, kDown = 0x4000, kLeft = 0x8000, kCross = 0x40, kCircle = 0x20, kTriangle = 0x10;

// RAM below the game that is zero in every save state looked at; one entry, string and text style, used up by each call
constexpr std::uint32_t kEntry = 0xE0000, kText = 0xE0100, kStyle = 0xE0200, kPrompts = 0xE0300, kNoText = 0xE0400;
constexpr std::size_t kTextMax = (kStyle - kText) / 2;

struct Box {
    float x, y, w, h;
    bool has(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

// Text colours (docs/OPTIONS_MENU_RE.md section 10). Each belongs to a font: the bold ones are garbage or another colour in the thin font.
constexpr std::uint32_t kGreen = 0x03, kWhite = 0x13, kNormal = 0x17, kExitGreen = 0x07, kDark = 0x18;  // bold
constexpr std::uint32_t kThinFocus = 0x25, kThinNormal = 0x29;                                             // thin
constexpr std::uint32_t kThin = 0, kBold = 2;  // fonts
constexpr int kScreenIcon = 0;  // a TV screen, in the sheet of the Options icons but used by no page of this version
constexpr std::uint32_t kCentre = 0x10, kRightAligned = 0x20;

struct Painter {
    Cpu &c;
    std::uint32_t self;  // the game's menu object
    float alpha = 1.0f;

    void call(std::uint32_t function, std::uint32_t a2 = 0, std::uint32_t a3 = 0) { guest_call(c, function, {self, kEntry, a2, a3}, {alpha}); }

    static void entry(std::uint32_t flags, std::uint32_t id, Box b, float scale = 1.0f, float spacing = 0.0f, std::uint32_t text = 0x391330) {
        for (std::uint32_t at = 0; at < 0x3C; at += 4) st32(kEntry + at, 0);
        st32(kEntry, 0x80000000u | flags);
        st32(kEntry + 4, id);
        const float numbers[] = {b.x, b.y, b.w, b.h, scale, spacing};
        for (std::uint32_t i = 0; i < 6; ++i) st32(kEntry + 8 + 4 * i, std::bit_cast<std::uint32_t>(numbers[i]));
        st32(kEntry + 0x20, text);
    }
    void panel(Box b, bool pressed = false) { entry(3, 0, b), call(0x20C0B8, pressed); }
    void shade(Box b) {  // what the game puts over everything that has no focus
        entry(2, 0, b);
        st32(kEntry + 0x24, 1), st32(kEntry + 0x28, 1), st32(kEntry + 0x2C, 0x46);  // one colour: black, part transparent
        call(0x20B820, 1);
    }
    void button(Box b, bool pressed = false) { entry(4, 0, b), call(0x20C940, pressed); }
    void frame(Box b, std::uint32_t type) { entry(type, 0, b), guest_call(c, 0x20CD00, {self, kEntry}, {alpha}); }
    void icon(std::uint32_t sheet, Box b, int number) {
        entry(0x200, sheet, b);
        st32(kEntry + 0x24, 3);
        call(0x20D6C8, static_cast<std::uint32_t>(number));
    }
    // the thin font, smaller when the text would not fit (a letter is about 13 wide at scale 1)
    void fitted(const std::string &s, float x, float y, float w, std::uint32_t colour, float scale) {
        const float fits = std::min(scale, w / (13.0f * static_cast<float>(std::max<std::size_t>(s.size(), 1))));
        text(pcs::in_font(s).c_str(), x, y + 10 * (scale - fits), w, colour, kThin, kCentre, fits);
    }
    void text(const char *s, float x, float y, float w, std::uint32_t colour, std::uint32_t font, std::uint32_t align = 0, float scale = 1.0f, float spacing = 0.0f) {
        write(s);
        entry(1 | align, colour << 16 | font, {x, y, w, 0.0f}, scale, spacing, kText);
        call(0x20B820, 1);
    }
    // The label of a tile that is being pressed: white with a blue glow, which layout entries cannot ask for (0x241FE0 to 0x2420A0)
    void glowing_text(const char *s, float x, float y) {
        write(s);
        guest_call(c, 0x2047B0, {kStyle, 0, 2, 1});
        st32(kStyle + 0x14, 0), st32(kStyle + 0x20, 0);
        entry(1, 0x00170002, {x, y, 162, 0}, 1.0f, 1.2f, kText);
        guest_call(c, 0x20AE78, {kEntry, kStyle});
        st32(kStyle, 3), st32(kStyle + 8, 1), st32(kStyle + 0x10, 0x0B);
        for (const std::uint32_t at : {kStyle + 0x54, kStyle + 0x58}) st32(at, std::bit_cast<std::uint32_t>(std::bit_cast<float>(ld32(at)) + 2.0f));
        guest_call(c, 0x204870, {kStyle, self, kText}, {x, y});
        guest_call(c, 0x204850, {kStyle, 2});
    }
    static void write(const char *s, std::uint32_t at = kText) {
        const std::uint32_t end = at + 2 * (kTextMax - 1);
        for (; *s && at < end; ++s) {
            int row = 0, column = 0;
            if (!pcs::glyph(*s, row, column)) row = column = 0;
            st8(at++, static_cast<std::uint8_t>(0xA0 + row));
            st8(at++, static_cast<std::uint8_t>(0xA0 + column));
        }
        st16(at, 0);
    }
};

void play(Cpu &c, pcs::Sound sound) {
    if (sound == pcs::Sound::none) return;
    const std::uint32_t volume = guest_call(c, 0x1FD1E8, {1});
    guest_call(c, 0x28D3B0, {1, sound == pcs::Sound::move ? 5u : sound == pcs::Sound::confirm ? 6u : 7u, volume, volume});
}

// --- the mouse, and the prompts of the Options screen ---

struct Mouse {
    float x, y;  // in the units of the layout entries: 11 lines of the picture show 12 of them
    port_settings::Pointer now;
};
Mouse read_mouse() {
    const port_settings::Pointer p = port_settings::pointer();
    return {p.x * 640.0f, (p.y * 448.0f + 3.0f) * 12.0f / 11.0f, p};
}

// The game's two prompt bars, for pages that say Exit and Cancel: four entries each, two texts and the symbols of Cross and Triangle. For a
// device without these symbols the second text says it all.
void write_prompts(bool back) {
    static constexpr struct { std::uint32_t entries, text; const char *word; } kBars[] = {{0x3509C8, 0x382E58, "Exit"}, {0x350C28, 0x382E68, "Cancel"}};
    const auto number = [](std::uint32_t at, float value) { st32(at, std::bit_cast<std::uint32_t>(value)); };
    const std::string yes = port_settings::prompt(false), no = port_settings::prompt(true);
    std::uint32_t text = kPrompts;
    st16(kNoText, 0);
    for (const auto &bar : kBars) {
        const std::uint32_t second = bar.entries + 0x3C;
        st32(bar.entries + 0x20, yes.empty() ? 0x382E40 : kNoText);
        number(second + 8, yes.empty() ? 532.0f : 32.0f), number(second + 0x10, yes.empty() ? 98.0f : 598.0f);
        st32(second + 0x20, yes.empty() ? bar.text : text);
        for (const std::uint32_t symbol : {second + 0x3C, second + 0x78}) number(symbol + 0x10, yes.empty() ? 25.0f : 0.0f), number(symbol + 0x14, yes.empty() ? 25.0f : 0.0f);
        Painter::write((yes + " : Confirm    " + no + " : " + (back ? "Back" : bar.word)).c_str(), text);
        text += 0x80;
    }
}

// --- the tile on the game's top page ---

enum Phase { kIdle, kOpening, kClosing };

// Moves the game's tiles and ours by the same table: a record of 0x38 bytes with first and last frame, two alphas and two offsets.
void draw_tile(Cpu &c, std::uint32_t self, Phase phase) {
    Painter p{c, self};
    Box b{32, 272, 288, 96};
    if (phase != kIdle) {
        const std::uint32_t record = phase == kOpening ? 0x351BF0 : 0x351D40;  // the one of the top row
        const int frame = static_cast<int>(ld32(kFrame)), first = static_cast<std::int16_t>(ld16(record + 4)), last = static_cast<std::int16_t>(ld16(record + 6));
        if (phase == kOpening ? frame < first : frame > last) return;
        const auto number = [&](std::uint32_t at) { return std::bit_cast<float>(ld32(record + at)); };
        if (frame >= first && frame <= last && last > first) {
            const float part = static_cast<float>(frame - first) / static_cast<float>(last - first);
            p.alpha = number(8) + (number(12) - number(8)) * part;
            b.x += number(16) + (number(20) - number(16)) * part;
        }
    }
    const bool focus = phase == kIdle && ld32(kCursor) == kOurTile, pressed = focus && ld32(kPressedButton) == kCross;
    const float push = pressed ? 2.0f : 0.0f;
    const std::uint32_t colour = focus ? kWhite : kNormal;
    p.panel(b, pressed);
    if (!focus) p.shade(b);
    p.icon(pressed ? 0x18u : focus ? 0x10019u : 0x30019u, {b.x + 186 + push, b.y + 15 + push, 90, 67}, kScreenIcon);
    const struct { const char *label; float y; } lines[] = {{"PC", b.y + 21}, {"SETTINGS", b.y + 53}};
    for (const auto &line : lines)
        if (pressed) p.glowing_text(line.label, b.x + 20, line.y + push);
        else p.text(line.label, b.x + 20, line.y, 162, colour, kBold, 0, 1.0f, 1.2f);
    if (focus && !pressed) p.frame(b, 3);
}

// Runs after the game has read the pad and before it moves its cursor (s4 = directions, s2 and s0 = buttons pressed and held).
// Our tile is below SOUND SETTINGS (1) and left of EXIT (4); the game handles every other step, and the buttons.
void steer_tile(Cpu &c) {
    const Mouse mouse = read_mouse();
    const std::uint32_t pressed = c.r[20].w[0], buttons = kCross | kTriangle;
    if (ld32(kReady) == 0 || ld32(kPressedButton) != 0 || ((c.r[16].w[0] | c.r[18].w[0]) & buttons)) return;
    const std::uint32_t at = ld32(kCursor);
    static constexpr Box kTiles[] = {{32, 80, 288, 96}, {32, 176, 288, 96}, {320, 80, 288, 96}, {320, 176, 288, 96}, {416, 384, 192, 48}, {32, 272, 288, 96}};  // by cursor
    for (std::uint32_t i = 0; i < std::size(kTiles); ++i) {
        if (!(mouse.now.moved || mouse.now.click) || !kTiles[i].has(mouse.x, mouse.y)) continue;
        if (i != at) st32(kCursor, i), play(c, pcs::Sound::move);
        if (mouse.now.click) port_settings::press_confirm();
        c.r[20].d[0] = 0;
        return;
    }
    std::uint32_t to = at;
    if (at == 1 && (pressed & kDown)) to = kOurTile;
    else if (at == kExit && (pressed & kLeft)) to = kOurTile;
    else if (at == kOurTile) to = pressed & kUp ? 1 : pressed & (kRight | kDown) ? kExit : at;
    if (to == at && at != kOurTile) return;
    c.r[20].d[0] = 0;  // this step is ours
    if (to == at) return;
    st32(kCursor, to);
    play(c, pcs::Sound::move);
}

// --- our page ---

constexpr int kFadeFrames = 10;
pcs::Menu g_menu;
int g_fade = 0;  // 0 gone to kFadeFrames there
bool g_leaving = false, g_drawn = false;
int g_held = 0;  // frames a direction has been down

void open_page() {
    g_menu.open();
    g_fade = 0;
    g_leaving = false;
}

void read_pad() {
    const std::uint32_t port = 2 * std::min(ld32(kPadIndex), 3u), now = ld16(kPadNow + port);
    std::uint32_t pressed = ld16(kPadPressed + port);
    const std::uint32_t directions = kUp | kDown | kLeft | kRight;
    g_held = now & directions ? g_held + 1 : 0;
    if (g_held > 24 && g_held % 6 == 0) pressed |= now & directions;
    using pcs::Action;
    static constexpr struct { std::uint32_t button; Action action; } kActions[] = {
        {kTriangle | kCircle, Action::back}, {kCross, Action::confirm}, {kUp, Action::up}, {kDown, Action::down}, {kLeft, Action::left}, {kRight, Action::right}};
    for (const auto &a : kActions)
        if (pressed & a.button) return g_menu.act(a.action);
}

// where a row is; scrolled out of sight it has no size
Box place(const pcs::PageInfo &page, int i) {
    if (pcs::is_button(page.rows[i])) return {page.rows[i].kind == pcs::Kind::back ? 416.0f : 32.0f, 384, 192, 48};
    if (i < g_menu.top || i >= g_menu.top + pcs::Menu::kShown) return {};
    return {32, 80.0f + 36.0f * static_cast<float>(i - g_menu.top), 576, 32};
}
constexpr float kValueX = 240;                          // from the start of the row to its value
constexpr Box kAbove{608, 80, 32, 32}, kBelow{608, 300, 32, 32};  // the signs for more rows

void use_mouse(bool ready) {
    static bool dragging = false;
    const Mouse mouse = read_mouse();
    if (!ready || g_menu.waiting()) return;
    using pcs::Action;
    for (int n = std::min(std::abs(mouse.now.wheel), 3); n > 0; --n) g_menu.act(mouse.now.wheel > 0 ? Action::up : Action::down);
    const pcs::PageInfo &page = pcs::page_info(g_menu.page);
    const int count = static_cast<int>(page.rows.size());
    if (!mouse.now.held) dragging = false;
    if (!dragging && (mouse.now.moved || mouse.now.click)) {
        int over = 0;
        while (over < count && !place(page, over).has(mouse.x, mouse.y)) ++over;
        if (over < count && page.rows[over].kind != pcs::Kind::header) {
            g_menu.point(over);
            const pcs::Row &row = page.rows[over];
            const bool value = row.kind == pcs::Kind::value, slider = value && pcs::value_info(row.setting).names.empty();
            const float along = mouse.x - place(page, over).x - kValueX;
            if (mouse.now.click && slider) dragging = along >= 0;
            else if (mouse.now.click) g_menu.act(value && along >= 0 && along < 48 ? Action::left : Action::confirm);
        } else if (mouse.now.click && g_menu.top > 0 && kAbove.has(mouse.x, mouse.y)) {
            g_menu.point(g_menu.top), g_menu.act(Action::up);
        } else if (mouse.now.click && kBelow.has(mouse.x, mouse.y)) {
            if (const int last = g_menu.top + pcs::Menu::kShown - 1; last + 1 < count && !pcs::is_button(page.rows[last + 1])) g_menu.point(last), g_menu.act(Action::down);
        }
    }
    if (dragging) g_menu.slide((mouse.x - place(page, g_menu.cursor).x - kValueX) / (576 - kValueX));
}

void draw_row(Painter &p, const pcs::Row &row, bool focus, float x, float y) {
    const std::uint32_t colour = !pcs::enabled(row) ? kDark : focus ? kWhite : kNormal;
    if (row.kind == pcs::Kind::header) {
        p.text(row.label, x, y + 8, 576, kExitGreen, kBold, 0, 0.9f, 1.0f);
        if (g_menu.page == pcs::Page::keys) {
            p.text("Key or Mouse", x + 176, y + 10, 268, kThinNormal, kThin, kCentre, 0.8f);
            p.text("Controller", x + 444, y + 10, 132, kThinNormal, kThin, kCentre, 0.8f);
        }
        return;
    }
    if (row.kind == pcs::Kind::bind) {  // the key, and the button of a controller
        const Box cells[] = {{x, y, 176, 32}, {x + 176, y, 268, 32}, {x + 444, y, 132, 32}}, all{x, y, 576, 32};
        for (const Box &cell : cells) p.panel(cell);
        if (!focus) p.shade(all);
        const std::uint32_t thin = focus ? kThinFocus : kThinNormal;
        p.text(row.label, x, y + 6, 176, colour, kBold, kCentre, 0.9f, 1.0f);
        const bool waiting = focus && g_menu.waiting();
        p.fitted(waiting ? "..." : port_settings::keys(row.action), cells[1].x + 6, y + 6, cells[1].w - 12, thin, 0.9f);
        p.fitted(waiting ? "..." : port_settings::pad_button(row.action), cells[2].x + 6, y + 6, cells[2].w - 12, thin, 0.9f);
        if (focus) p.frame(all, 3);
        return;
    }
    const Box label{x, y, kValueX, 32}, value{x + kValueX, y, 576 - kValueX, 32}, whole{x, y, 576, 32};
    if (row.kind != pcs::Kind::value) {
        p.panel(whole);
        if (!focus) p.shade(whole);
        p.text(row.label, whole.x + 20, y + 6, 300, colour, kBold, 0, 0.9f, 1.0f);
        if (focus) p.frame(whole, 3);
        return;
    }
    const pcs::Value &info = pcs::value_info(row.setting);
    const int now = port_settings::get(row.setting);
    const float alpha = p.alpha;
    char percent[16];
    std::snprintf(percent, sizeof percent, "%d%%", now);
    p.panel(label), p.panel(value);
    if (!focus) p.shade(whole);
    if (info.names.empty()) {  // a slider: the part it has not reached is darker
        const float reached = value.w * static_cast<float>(now - info.low) / static_cast<float>(info.high - info.low);
        if (reached < value.w) p.shade({value.x + reached, y, value.w - reached, 32});
    }
    p.text(row.label, label.x, y + 6, label.w, colour, kBold, kCentre, 0.9f, 1.0f);
    if (!pcs::enabled(row)) p.alpha *= 0.4f;  // (the thin font has no dark colour)
    p.text(info.names.empty() ? percent : info.names[now], value.x, y + 6, value.w, focus ? kThinFocus : kThinNormal, kThin, kCentre, 0.9f);
    p.alpha = alpha;
    if (focus) {
        if (pcs::enabled(row)) {
            p.text("\x01", value.x + 12, y + 6, 24, kThinFocus, kThin, 0, 0.9f);
            p.text("\x02", value.x + value.w - 32, y + 6, 24, kThinFocus, kThin, 0, 0.9f);
        }
        p.frame(whole, 3);
    }
}

void draw_page(Cpu &c, std::uint32_t self) {
    Painter p{c, self};
    const pcs::PageInfo &page = pcs::page_info(g_menu.page);
    p.alpha = static_cast<float>(g_fade) / kFadeFrames;
    const float slide = 72.0f * (1.0f - p.alpha);
    guest_call(c, 0x241620, {self, 0});     // background
    guest_call(c, 0x240AF0, {self});        // the strips at the top and bottom
    guest_call(c, 0x240B38, {self, 0, 0});  // OPTIONS
    guest_call(c, 0x241288, {self, 0, 0});  // Confirm, Exit
    p.text(page.title, slide, 36, 561, 0x19, kBold, kRightAligned, 1.0f, 1.0f);
    p.icon(0x1A, {564 + slide, 21, 54, 40}, kScreenIcon);

    const int count = static_cast<int>(page.rows.size());
    for (int i = 0; i < count; ++i) {
        const pcs::Row &row = page.rows[i];
        const bool focus = i == g_menu.cursor;
        if (pcs::is_button(row)) {
            const bool back = row.kind == pcs::Kind::back;
            Box b = place(page, i);
            b.x -= slide;
            p.button(b);
            if (!focus) p.shade(b);
            p.text(row.label, b.x, 397, b.w, back ? (focus ? kGreen : kExitGreen) : (focus ? kWhite : kNormal), kBold, kCentre, 1.0f, 1.0f);
            if (focus) p.frame(b, 4);
        } else if (const Box b = place(page, i); b.w > 0) {
            draw_row(p, row, focus, b.x - slide, b.y);
        }
    }
    // there is more above or below
    if (g_menu.top > 0) p.text("\x03", 614 - slide, 84, 24, kThinFocus, kThin, 0, 0.8f);
    if (const int last = g_menu.top + pcs::Menu::kShown; last < count && !pcs::is_button(page.rows[last])) p.text("\x04", 614 - slide, 304, 24, kThinFocus, kThin, 0, 0.8f);
    if (const std::string line = g_menu.line(); !line.empty()) p.fitted(line, 32, 346, 576, kThinFocus, 0.8f);
}

// One frame of our page. True when it has been left.
bool run_page(Cpu &c, std::uint32_t self) {
    const pcs::Page before = g_menu.page;
    if (g_leaving) --g_fade;
    else if (g_fade < kFadeFrames) ++g_fade;
    else read_pad();
    use_mouse(!g_leaving && g_fade == kFadeFrames && g_menu.page == before);
    g_menu.tick();
    if (g_menu.page != before) g_fade = 1;
    if (g_menu.closed) g_leaving = true;
    play(c, g_menu.sound);
    g_menu.sound = pcs::Sound::none;
    draw_page(c, self);
    return g_leaving && g_fade <= 0;
}

void on_probe(Cpu &c, std::uint32_t pc) {
    switch (pc) {
    case 0x240058: {  // the Options screen's frame begins
        const std::uint32_t page = ld32(kPage);
        port_settings::menu_frame(page == 0 || page == kOurPage);
        return write_prompts(page == kOurPage && g_menu.page != pcs::Page::root);
    }
    // the top page has drawn its tiles and labels, and goes on with the strips (the object is in s6 or s0)
    case 0x2409D8: return draw_tile(c, c.r[22].w[0], kIdle);
    case 0x2405F0: return draw_tile(c, c.r[16].w[0], kOpening);
    case 0x240A70: return draw_tile(c, c.r[16].w[0], kClosing);
    case 0x2407AC: return steer_tile(c);
    case 0x240550:  // "is the tile chosen (v0) below EXIT (v1)?", else Options closes: ours is a page too
        if (c.r[2].w[0] == kOurTile) c.r[3].sd[0] = kOurTile + 1, open_page();
        return;
    case 0x240104:  // the page number (a1) is none of the game's: it draws nothing (the object is in a2)
        if (c.r[5].w[0] != kOurPage) return;
        c.r[4].sd[0] = run_page(c, c.r[6].w[0]) ? 1 : 0;  // not 0: the game goes back to its top page
        g_drawn = true;
        return;
    case 0x240108:  // the game has just put page 0 in place of ours
        if (g_drawn) st32(kPage, kOurPage), g_drawn = false;
        return;
    default: std::fprintf(stderr, "[pcs] no hook for probe %08X\n", pc);
    }
}

[[maybe_unused]] const bool g_installed = (set_probe_handler(on_probe), true);

}  // namespace
