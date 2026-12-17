// PC SETTINGS inside The Bouncer's own Options screen and Pause menu: one more tile on the top page and our page behind it, drawn and
// sounded by the game's functions. Addresses and structures: docs/OPTIONS_MENU_RE.md. The hooked instructions are listed in probes.txt.
#include "game_text.hpp"
#include "menu.hpp"
#include "wide.hpp"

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
constexpr std::uint32_t kUp = 0x1000, kRight = 0x2000, kDown = 0x4000, kLeft = 0x8000, kCross = 0x40, kCircle = 0x20, kTriangle = 0x10, kStart = 0x800;

// The Pause menu's variables; the cursor and the pad are those above. Its page is 0 on top and cursor + 1 behind a tile.
constexpr std::uint32_t kPausePage = 0x390FB8, kPausePhase = 0x346F78, kPauseLatched = 0x346F88;

// The game has three Pause menus, each a copy of the same code: in a fight (with the aim of the stage), in a scene that can be skipped,
// and a plain one.
struct Pause {
    std::uint32_t begins, tile, steer, framing, page, done;  // the hooked instructions, see pause_probe
    int alpha;                                               // the FPU register with it at "tile"
    std::uint32_t ours;                                      // the cursor of our tile
    float w;                                                 // and its width, at (128, 240)
};
constexpr Pause kPauses[] = {{0x219DA8, 0x21BF50, 0x21B6A4, 0x21C130, 0x21A2D4, 0x21A318, 21, 4, 384},
                             {0x21A478, 0x21D0B4, 0x21C814, 0x21D0D4, 0x21A9AC, 0x21A9F0, 22, 5, 192},
                             {0x21AB60, 0x21DFDC, 0x21D7AC, 0x21DFFC, 0x21B0AC, 0x21B0F0, 22, 4, 384}};
bool g_paused = false;  // the menu on the screen is a Pause menu, not the Options: their art is not loaded then

// RAM below the game that is zero in every save state looked at; one entry, string and text style, used up by each call
constexpr std::uint32_t kEntry = 0xE0000, kText = 0xE0100, kStyle = 0xE0200, kPrompts = 0xE0300, kNoText = 0xE0400,
                        kBar = 0xE0500, kLine = 0xE0700, kRowLine = 0xE0900;  // (of the prompts of the game's other screens)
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

// without the focus; the game's Pause menu has lighter ones than its Options
std::uint32_t normal_colour() { return g_paused ? 0x15 : kNormal; }
std::uint32_t green_colour() { return g_paused ? 0x05 : kExitGreen; }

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
        st32(kEntry + 0x24, 1), st32(kEntry + 0x28, 1), st32(kEntry + 0x2C, g_paused ? 0x26 : 0x46);  // one colour: black, part transparent
        call(0x20B820, 1);
    }
    void button(Box b) { g_paused ? panel(b) : (entry(4, 0, b), call(0x20C940)); }
    void frame(Box b, std::uint32_t type) { entry(g_paused ? 3 : type, 0, b), guest_call(c, 0x20CD00, {self, kEntry}, {alpha}); }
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
    static std::uint32_t write(const char *s, std::uint32_t at = kText) {  // returns where the string ends
        const std::uint32_t end = at + 2 * (kTextMax - 1);
        for (; *s && at < end; ++s) {
            int row = 0, column = 0;
            if (!pcs::glyph(*s, row, column)) row = column = 0;
            st8(at++, static_cast<std::uint8_t>(0xA0 + row));
            st8(at++, static_cast<std::uint8_t>(0xA0 + column));
        }
        st16(at, 0);
        return at;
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

void number(std::uint32_t at, float value) { st32(at, std::bit_cast<std::uint32_t>(value)); }

// With Japanese menus the game draws other entries and puts its own words in the first two while it does. So for a device without the
// symbols those two go off the screen, and the third, a symbol, becomes a copy of the English line or, with symbols, of the English symbol.
void write_japanese(std::uint32_t entries, float first, float second, std::uint32_t source, float symbol) {
    const bool symbols = port_settings::prompt(keymap::Cross).empty();
    const std::uint32_t third = entries + 0x78;
    number(entries + 8, symbols ? first : 1200.0f), number(entries + 0x3C + 8, symbols ? second : 1200.0f);
    for (std::uint32_t at = 0; at < 0x3C; at += 4) st32(third + at, ld32(source + at));
    if (symbols) number(third + 8, symbol);
}

// The game's two prompt bars, for pages that say Exit and Cancel: four entries each, two texts and the symbols of Cross and Triangle. For a
// device without these symbols the second text says it all.
void write_prompts(bool back) {
    static constexpr struct { std::uint32_t entries, text; const char *word; std::uint32_t japanese; float first, cross; } kBars[] = {
        {0x3509C8, 0x382E58, "Exit", 0x350AF8, 486, 460}, {0x350C28, 0x382E68, "Cancel", 0x350D58, 442, 416}};
    const std::string yes = port_settings::prompt(keymap::Cross), no = port_settings::prompt(keymap::Triangle);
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
        write_japanese(bar.japanese, bar.first, 532, yes.empty() ? second + 0x3C : second, bar.cross);
        const float size = yes.empty() ? 25.0f : 0.0f;  // of Triangle
        number(bar.japanese + 0xB4 + 0x10, size), number(bar.japanese + 0xB4 + 0x14, size);
    }
}

// The same for the Pause menu: one text on its top page; on the others two and the symbol of Triangle.
void write_pause_prompts(bool top, bool back) {
    constexpr std::uint32_t kTop = 0x349918, kFirst = 0x349A08, kSecond = kFirst + 0x3C, kSymbol = kSecond + 0x3C;
    const std::string yes = port_settings::prompt(keymap::Cross), no = port_settings::prompt(keymap::Triangle);
    const bool symbols = yes.empty();
    st16(kNoText, 0);
    if (symbols) Painter::write(" : Back", kPrompts);
    else Painter::write((yes + " : Confirm    " + no + (top ? " : Exit" : back ? " : Back" : " : Return to PAUSE MENU")).c_str(), kPrompts);
    for (const std::uint32_t line : {kTop, kSecond}) number(line + 8, symbols ? 320.0f : 32.0f), number(line + 0x10, symbols ? 310.0f : 598.0f);
    st32(kTop + 0x20, symbols ? 0x381540 : kPrompts);
    st32(kFirst + 0x20, symbols ? 0x381540 : kNoText);
    st32(kSecond + 0x20, symbols && !back ? 0x381568 : kPrompts);
    number(kFirst + 8, symbols && back ? 320.0f : 120.0f);
    number(kSymbol + 8, back ? 541.0f : 358.0f);
    number(kSymbol + 0x10, symbols ? 25.0f : 0.0f), number(kSymbol + 0x14, symbols ? 25.0f : 0.0f);

    // in Japanese; the game's words for START and Triangle are pointers that only these prompts use
    constexpr std::uint32_t kTopJapanese = 0x349990, kStartWords = 0x345B0C, kBackWords = 0x345B20, kBackWord = 0x345AE4;
    for (std::uint32_t at = 0; at < 0x3C; at += 4) st32(kTopJapanese + at, ld32(kTop + at));
    if (symbols) st32(kTopJapanese, 0x80000421), number(kTopJapanese + 0x18, 0.64f);  // the size of the Japanese font
    st32(kStartWords, symbols ? 0x37F330 : kPrompts);
    st32(kBackWords, back ? ld32(kBackWord) : 0x37F3A0);
    write_japanese(0x349AF8, back ? 320.0f : 194.0f, 320, symbols ? kSymbol : kSecond, back ? 555.0f : 430.0f);
}

// --- the prompts of the game's other screens (docs/OPTIONS_MENU_RE.md section 14) ---

std::uint32_t append(std::uint32_t from, std::uint32_t to) {  // a string of the game's
    while (const std::uint16_t letter = ld16(from)) st16(to, letter), from += 2, to += 2;
    st16(to, 0);
    return to;
}

constexpr std::uint32_t kSensitivity = 0x384348;  // " : Test sensitivity"

// The prompt bar to draw in place of one of the game's: the same words in one line, with the names of the keys for the symbols. The game's
// own for a device with the symbols, and with Japanese menus. A bar is a list of texts and then their symbols, in the same order.
std::uint32_t device_bar(std::uint32_t bar) {
    constexpr std::uint32_t kJapanese = 0x400, kControllerBar = 0x3577F0;  // the game fills in the third text of that bar
    if (port_settings::prompt(keymap::Cross).empty() || ld32(bar) & kJapanese) return bar;
    std::uint32_t text = bar, symbol = bar, end = kLine;
    while (ld32(symbol) & 1) symbol += 0x3C;
    for (; ld32(symbol) >> 31; text += 0x3C, symbol += 0x3C) {
        const std::uint32_t id = ld32(symbol + 4);
        if (id == 0x0F && bar == kControllerBar && ld32(kCursor) != 1) break;  // shown on that row only
        if (end != kLine) end = Painter::write("    ", end);
        end = Painter::write(pcs::in_font(port_settings::prompt(id == 0x0E ? keymap::Cross : id == 0x0D ? keymap::Triangle : keymap::Square)).c_str(), end);
        const std::uint32_t words = ld32(text + 0x20);
        end = append(ld16(words) ? words : kSensitivity, end);
    }
    if (end == kLine) return bar;
    // some screens draw a fixed number of entries, up to four, and put their own words in the third: those go off the screen
    st16(kNoText, 0);
    for (std::uint32_t i = 0; i < 4; ++i) {
        const std::uint32_t entry = kBar + i * 0x3C;
        for (std::uint32_t at = 0; at < 0x3C; at += 4) st32(entry + at, ld32(bar + at));
        st32(entry, 0x80000021);  // right-aligned
        number(entry + 8, i ? 1200.0f : 32.0f), number(entry + 0x10, 598.0f);
        st32(entry + 0x20, i ? kNoText : kLine);
    }
    const float scale = std::min(0.8f, 598.0f / (13.0f * static_cast<float>((end - kLine) / 2)));  // (as in Painter::fitted)
    number(kBar + 0x18, scale), number(kBar + 0x0C, 455 + 10 * (0.8f - scale));
    st32(kBar + 4 * 0x3C, 0);
    return kBar;
}

// Where these screens have just chosen their bar, and the register with it
constexpr struct { std::uint32_t pc; int reg; } kBarHooks[] = {
    {0x22595C, 3}, {0x22F604, 19}, {0x22F748, 19}, {0x246D38, 4}, {0x24CB58, 20}, {0x256DA8, 4}, {0x25C22C, 5}, {0x26769C, 21}, {0x27104C, 4}};

// Points a text of the game's at a line of ours for a device without the symbols, and back.
void write_line(std::uint32_t pointer, std::uint32_t original, const std::string &before, std::uint32_t words, const std::string &name) {
    if (!name.empty()) {
        const std::uint32_t end = Painter::write(pcs::in_font(before).c_str(), kLine);
        if (words) append(words, end);
    }
    st32(pointer, name.empty() ? original : kLine);
}

// The row "Test sensitivity" of CONTROLLER SETTINGS: a symbol and a text, between the edge of the row and its gauge.
void write_sensitivity_row() {
    constexpr std::uint32_t kPointer = 0x35723C, kSymbol = 0x358434, kRow = 0x35859C, kInJapanese = 0x346F78;
    const std::string name = ld32(kInJapanese) == 1 ? "" : port_settings::prompt(keymap::Square);
    const bool symbol = name.empty();
    float scale = 0.8f;
    if (!symbol) {
        const std::uint32_t end = append(kSensitivity, Painter::write(pcs::in_font(name).c_str(), kRowLine));
        scale = std::min(scale, 182.0f / (11.0f * static_cast<float>((end - kRowLine) / 2)));  // a letter is about 11 wide at scale 1
    }
    st32(kPointer, symbol ? kSensitivity : kRowLine);
    number(kSymbol + 0x10, symbol ? 25.0f : 0.0f), number(kSymbol + 0x14, symbol ? 25.0f : 0.0f);
    number(kRow + 8, symbol ? 262.0f : 238.0f), number(kRow + 0x0C, 239 + 10 * (0.8f - scale)), number(kRow + 0x18, scale);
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

// Makes room for our tile: the window is one row taller and the aim of the stage (first menu only) one row lower. The menu for scenes has
// an empty place.
void make_room() {
    static constexpr struct { std::uint32_t at; float value; } kMoved[] = {
        {0x349DC8 + 0x14, 320}, {0x349E40 + 0xC, 304}, {0x349EB8 + 0xC, 304}, {0x349F6C + 0xC, 315}, {0x34AD08 + 0xC, 343}, {0x34AD44 + 0xC, 371}, {0x349FE8 + 0x14, 224}};
    for (const auto &m : kMoved) st32(m.at, std::bit_cast<std::uint32_t>(m.value));
}

void draw_pause_tile(Cpu &c, const Pause &menu) {
    Painter p{c, c.r[22].w[0], std::bit_cast<float>(c.f[menu.alpha])};
    const Box b{128, 240, menu.w, 64};
    const bool focus = ld32(kCursor) == menu.ours, idle = ld32(kPausePhase) == 1, pressed = focus && idle && ld32(kPauseLatched) == kCross;
    p.panel(b, pressed);
    if (!focus) p.shade(b);
    p.text("PC SETTINGS", b.x, b.y + 21, b.w, focus ? kWhite : normal_colour(), kBold, kCentre, 1.0f, 1.0f);
    if (focus && idle && !pressed) p.frame(b, 3);
}

// Runs when the game would move its cursor (s4 = directions); no button is held then. Our tile is below the two columns, or in the menu
// for scenes below the left one, with SKIP (4) beside it.
void steer_pause(Cpu &c, const Pause &menu) {
    static std::uint32_t above = 1;  // the tile that the cursor came from
    const Mouse mouse = read_mouse();
    const std::uint32_t pressed = c.r[20].w[0], at = ld32(kCursor), ours = menu.ours;
    const bool scene = ours == 5;
    const Box tiles[] = {{128, 112, 192, 64}, {128, 176, 192, 64}, {320, 112, 192, 64}, {320, 176, 192, 64}, {scene ? 320.0f : 128.0f, 240, menu.w, 64}, {128, 240, menu.w, 64}};
    std::uint32_t to = at, over = mouse.now.moved || mouse.now.click ? 0 : ours + 1;
    while (over <= ours && !tiles[over].has(mouse.x, mouse.y)) ++over;
    if (over <= ours) {
        to = over;
        if (mouse.now.click) port_settings::press_confirm();
    } else if (at == ours) {
        to = pressed & kUp ? above : scene && (pressed & kRight) ? 4 : at;
    } else if (((pressed & kDown) && (at == 1 || (at == 3 && !scene))) || (scene && at == 4 && (pressed & kLeft))) {
        to = ours;
    } else {
        return;  // the game's own step
    }
    c.r[20].d[0] = 0;
    if (to == at) return;
    if (to == ours) above = at == 3 && !scene ? 3 : 1;
    st32(kCursor, to);
    play(c, pcs::Sound::move);
}

// --- our page ---

constexpr int kFadeFrames = 10;
pcs::Menu g_menu;
int g_fade = 0;  // 0 gone to kFadeFrames there
bool g_leaving = false, g_drawn = false;
bool g_resume = false;  // START was pressed on our page of the Pause menu
int g_held = 0;  // frames a direction has been down

void open_page() {
    g_menu.open();
    g_fade = 0;
    g_leaving = g_resume = false;
}

void read_pad() {
    const std::uint32_t port = 2 * std::min(ld32(kPadIndex), 3u), now = ld16(kPadNow + port);
    std::uint32_t pressed = ld16(kPadPressed + port);
    if (g_paused && (pressed & kStart)) {
        g_resume = true, g_menu.sound = pcs::Sound::back;
        return;
    }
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
    if (pcs::is_button(page.rows[i])) return {page.rows[i].kind == pcs::Kind::back ? 416.0f : 32.0f, g_paused ? 392.0f : 384.0f, 192, g_paused ? 32.0f : 48.0f};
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
    const std::uint32_t colour = !pcs::enabled(row) ? kDark : focus ? kWhite : normal_colour();
    if (row.kind == pcs::Kind::header) {
        p.text(row.label, x, y + 8, 576, green_colour(), kBold, 0, 0.9f, 1.0f);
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

void draw_options_window(Painter &p, const char *title, float slide) {
    guest_call(p.c, 0x241620, {p.self, 0});     // background
    guest_call(p.c, 0x240AF0, {p.self});        // the strips at the top and bottom
    guest_call(p.c, 0x240B38, {p.self, 0, 0});  // OPTIONS
    guest_call(p.c, 0x241288, {p.self, 0, 0});  // Confirm, Exit
    p.text(title, slide, 36, 561, 0x19, kBold, kRightAligned, 1.0f, 1.0f);
    p.icon(0x1A, {564 + slide, 21, 54, 40}, kScreenIcon);
}

// like the window of the game's STATUS page (0x34A150), and wide enough for our rows
void draw_pause_window(Painter &p, const char *title) {
    const Box head{8, 24, 624, 32}, body{8, 56, 624, 384};  // (a panel is built from pieces 32 high)
    guest_call(p.c, 0x220500, {p.self, 1});  // darkens the game
    Painter::entry(0x103, (guest_call(p.c, 0x20AE60, {}) + 1) << 16, {head.x, head.y, head.w, head.h + body.h});  // with the border in the colour of the player
    p.call(0x20B820, 1);
    for (const Box &b : {head, body}) p.panel(b), p.shade(b);
    p.text("PAUSE", head.x + 8, head.y, 376, 0x0F, kBold, 0, 1.4f, 1.0f);
    p.text(title, head.x, head.y + 7, head.w - 22, kNormal, kBold, kRightAligned, 0.8f, -6.0f);
    guest_call(p.c, 0x2205C8, {p.self, 1});     // the strip at the bottom
    guest_call(p.c, 0x2206B8, {p.self, 1, 1});  // its prompts
}

void draw_page(Cpu &c, std::uint32_t self) {
    Painter p{c, self};
    const pcs::PageInfo &page = pcs::page_info(g_menu.page);
    p.alpha = static_cast<float>(g_fade) / kFadeFrames;
    const float slide = g_paused ? 0.0f : 72.0f * (1.0f - p.alpha);
    if (g_paused) draw_pause_window(p, page.title);
    else draw_options_window(p, page.title, slide);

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
            p.text(row.label, b.x, b.y + (g_paused ? 5 : 13), b.w, back ? (focus ? kGreen : green_colour()) : (focus ? kWhite : normal_colour()), kBold, kCentre, 1.0f, 1.0f);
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
    return g_resume || (g_leaving && g_fade <= 0);
}

void pause_probe(Cpu &c, std::uint32_t pc, const Pause &menu) {
    const std::uint32_t our_page = menu.ours + 1, page = ld32(kPausePage);
    if (pc == menu.begins) {  // once a frame
        g_paused = true;
        port_settings::menu_frame(page == 0 || page == our_page);
        if (port_settings::wide()) port_settings::wide_scene();  // the game holds still behind it and makes no new picture
        make_room();
        write_pause_prompts(page == 0, page == our_page && g_menu.page != pcs::Page::root);
    } else if (pc == menu.tile) {  // the top page has drawn its labels (the object is in s6)
        draw_pause_tile(c, menu);
    } else if (pc == menu.steer) {
        steer_pause(c, menu);
    } else if (pc == menu.framing) {  // "is a button held (v0)?", else the game frames its tile at the cursor: it has none for ours
        if (ld32(kCursor) == menu.ours) c.r[2].sd[0] = 1;
    } else if (pc == menu.page) {  // the page number is none of the game's; t1 = what the page wants: 0 to stay, 1 the top page, 4 to resume
        if (page != our_page) return;
        c.r[9].sd[0] = !run_page(c, c.r[23].w[0]) ? 0 : g_resume ? 4 : 1;
        g_drawn = true;
    } else if (g_drawn) {  // done: the game has just put page 0 in place of ours, which is right when it resumes
        if (!g_resume) st32(kPausePage, our_page);
        g_drawn = false;
    } else if (page == 0 && c.r[9].w[0] == our_page) {  // done: the top page has chosen ours
        open_page();
    }
}

// a frame of a menu that fills the screen
void flat_menu(bool follows_pointer) {
    port_settings::menu_frame(follows_pointer);
    wide::flat_screen();
}

void on_probe(Cpu &c, std::uint32_t pc) {
    if (wide::probe(c, pc)) return;
    for (const Pause &menu : kPauses)
        for (const std::uint32_t at : {menu.begins, menu.tile, menu.steer, menu.framing, menu.page, menu.done})
            if (pc == at) return pause_probe(c, pc, menu);
    for (const auto &bar : kBarHooks)
        if (pc == bar.pc) {
            flat_menu(false);
            if (pc == 0x26769C) write_sensitivity_row();
            c.r[bar.reg].sd[0] = device_bar(c.r[bar.reg].w[0]);
            return;
        }
    switch (pc) {
    // two screens that find their bar in a list begin to draw: Bouncer Points Exchange, and LANGUAGE SELECTION while it opens and closes
    case 0x211A08: return flat_menu(false), st32(0x3484A4, device_bar(0x347238));
    case 0x225108: return flat_menu(false), st32(0x34C900, device_bar(0x34BD60));
    case 0x20DA60: {  // the story's character selection: one prompt, "Display/hide EXTRA SKILLS" with Square
        const std::string name = port_settings::prompt(keymap::Square);
        flat_menu(false);
        for (const std::uint32_t size : {0x346194, 0x346198}) number(size, name.empty() ? 25.0f : 0.0f);
        return write_line(0x346348, 0x380F50, name, 0x380F50, name);
    }
    case 0x2289E8: {  // "Do you want to commence the game anyway?", Yes or No
        const std::string yes = port_settings::prompt(keymap::Cross);
        flat_menu(false);
        return write_line(0x34CE38, 0x382690, "(" + yes + " : Yes   " + port_settings::prompt(keymap::Triangle) + " : No)", 0, yes);
    }
    case 0x228C30: {  // "To commence the game anyway, press the START button": no menu, so the key is the one of the game
        const std::string start = port_settings::prompt(keymap::Start);
        return write_line(0x34CE54, 0x382868, "press " + start + ".)", 0, start);
    }
    case 0x29BF90:  // a movie's next picture: the title, with its "Press START button", is the end of \MOVIE1\DEMO.DAT
        wide::movie();
        if (const std::uint32_t name = ld32(0x391710) + 0x17E000; ld32(name + 8) == 0x4D45445C && ld32(name + 12) == 0x41442E4F) port_settings::title_frame();
        return;
    case 0x240058: {  // the Options screen's frame begins
        const std::uint32_t page = ld32(kPage);
        g_paused = false;
        flat_menu(page == 0 || page == kOurPage);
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
