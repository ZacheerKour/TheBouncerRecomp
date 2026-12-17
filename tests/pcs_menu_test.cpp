// Self-check of the PC SETTINGS menu model and its texts (no game, no window). Run: bash tests/run.sh
#include "game_text.hpp"
#include "menu.hpp"
#include "stick_map.hpp"

#include <cstdio>
#include <cstdlib>

using namespace port_settings;

static int g_value[kCount];
static bool g_quit = false;
int port_settings::get(Setting s) { return g_value[s]; }
void port_settings::set(Setting s, int v) { g_value[s] = v; }
bool port_settings::allowed(Setting s, int v) { return s != kWindowSize || (v > 0 && v < 4); }
const char *port_settings::unavailable(Setting s) { return s == kMouseSpeed && !g_value[kMouseStick] ? "no" : nullptr; }
bool port_settings::restart_pending(Setting s) { return s == kGraphicsApi && g_value[s]; }
void port_settings::quit() { g_quit = true; }
static int g_bind = -1, g_default_keys = 0;
static std::string g_note;
std::string port_settings::binding_note() { return g_note; }
void port_settings::bind(int action) { g_bind = action, g_note.clear(); }
bool port_settings::binding() { return g_bind >= 0; }
void port_settings::default_bindings() { ++g_default_keys; }

#define CHECK(x) ((x) ? void() : (std::printf("FAILED line %d: %s\n", __LINE__, #x), std::exit(1)))

static void drawable(const char *s) {
    for (int row, column; *s; ++s)
        if (!pcs::glyph(*s, row, column)) std::printf("FAILED: the font has no '%c'\n", *s), std::exit(1);
}

int main() {
    using namespace pcs;
    int seen[kCount] = {}, bound[keymap::ActionCount] = {};
    for (int i = 0; i < static_cast<int>(Page::count); ++i) {
        const PageInfo &page = page_info(static_cast<Page>(i));
        drawable(page.title);
        for (const Row &r : page.rows) {
            drawable(r.label);
            if (r.kind == Kind::bind) ++bound[r.action];
            if (r.kind != Kind::value) continue;
            ++seen[r.setting];
            for (const char *name : value_info(r.setting).names) drawable(name);
        }
        CHECK(page.rows.back().kind == Kind::back);
    }
    for (int i = 0; i < kCount; ++i) CHECK(seen[i] == 1);  // every setting has one row
    for (int a = 0; a <= keymap::Select; ++a) CHECK(bound[a] == 1);  // and every button of the console's controller
    for (char ch = ' '; ch < '\x7f'; ++ch) drawable(in_font(std::string(1, ch)).c_str());
    CHECK(in_font("Keypad \\") == "Keypad Backslash");
    int row = 0, column = 0;
    CHECK(glyph('A', row, column) && row == 3 && column == 0);
    CHECK(glyph('z', row, column) && row == 6 && column == 5);
    CHECK(glyph('.', row, column) && row == 1 && column == 8);
    CHECK(!glyph('$', row, column) && !glyph('\x7f', row, column));

    std::uint8_t x = 0, y = 0;  // a dead zone of 20%: a small push is none, half way is 3/8, and the edge is still reached
    stick_map::to_bytes(6000, 0, x, y, 0.2);
    CHECK(x == 128 && y == 128);
    stick_map::to_bytes(16384, 0, x, y, 0.2);
    CHECK(x == 176 && y == 128);
    stick_map::to_bytes(32767, -32768, x, y, 0.2);
    CHECK(x == 255 && y == 0);

    Menu m;
    m.open();
    const auto focus = [&]() -> const Row & { return page_info(m.page).rows[m.cursor]; };
    const auto defaults = [&] { for (int i = 0; i < kCount; ++i) g_value[i] = value_info(static_cast<Setting>(i)).standard; };
    defaults();
    for (; focus().kind == Kind::page; m.act(Action::down)) {
        const int from = m.cursor;
        m.act(Action::confirm);
        CHECK(m.page != Page::root && focus().kind != Kind::header);
        const int rows = static_cast<int>(page_info(m.page).rows.size());
        for (int i = 0; i < rows; ++i, m.act(Action::down)) {  // every value goes both ways and stays in its range
            CHECK(is_button(focus()) || (m.cursor >= m.top && m.cursor < m.top + Menu::kShown));
            if (focus().kind != Kind::value) continue;
            const Setting s = focus().setting;
            const Value &v = value_info(s);
            const int high = v.names.empty() ? v.high : static_cast<int>(v.names.size()) - 1, low = v.names.empty() ? v.low : 0, now = g_value[s];
            if (!enabled(focus())) {
                m.act(Action::right);
                CHECK(g_value[s] == now && !m.line().empty());
                continue;
            }
            for (const Action a : {Action::left, Action::right})
                for (int n = 0; n < 60; ++n) m.act(a), CHECK(g_value[s] >= low && g_value[s] <= high && allowed(s, g_value[s]));
            if (v.names.empty()) CHECK(g_value[s] == high);
        }
        m.act(Action::back);
        CHECK(m.page == Page::root && m.cursor == from && !m.closed);
    }
    CHECK(focus().kind == Kind::back);

    // 3x and 4x say that they can be slow
    m.open();
    m.act(Action::down), m.act(Action::confirm);
    for (int v = 0; v < 5; ++v) {
        g_value[kResolution] = v;
        CHECK(focus().setting == kResolution && m.line().empty() == (v < 3));
    }
    drawable(m.line().c_str());

    // DEFAULT sets the rows of its page, and sits beside BACK
    for (int &v : g_value) v = 1;
    m.open();
    m.act(Action::down), m.act(Action::confirm), m.act(Action::up), m.act(Action::left);
    CHECK(m.page == Page::graphics && focus().kind == Kind::defaults);
    m.act(Action::right);
    CHECK(focus().kind == Kind::back);
    m.act(Action::left), m.act(Action::confirm);
    drawable(m.line().c_str());
    CHECK(g_value[kLook] == 5 && g_value[kShowFps] == 1);
    m.act(Action::back);
    m.act(Action::down), m.act(Action::confirm), m.act(Action::down);
    CHECK(focus().setting == kGraphicsApi && !m.line().empty());  // used at the next start
    drawable(m.line().c_str());
    m.act(Action::back);

    // a row that waits for its new key takes no other press, shows why one was refused, and then what came of it
    m.open();
    for (int i = 0; i < 5; ++i) m.act(Action::down);
    m.act(Action::confirm), m.act(Action::down), m.act(Action::confirm);
    CHECK(m.page == Page::keys && g_bind == keymap::Circle && m.waiting());
    drawable(m.line().c_str());
    const std::string ask = m.line();
    m.act(Action::down), m.act(Action::back);
    CHECK(focus().action == keymap::Circle);
    g_note = "no", m.tick();
    CHECK(m.waiting() && m.line() == "no");
    g_note = "yes", g_bind = -1, m.tick();
    CHECK(!m.waiting() && m.line() == "yes");
    m.act(Action::confirm);
    CHECK(m.line() == ask);
    g_bind = -1, m.tick();
    while (focus().kind != Kind::defaults) m.act(Action::down);
    m.act(Action::confirm);
    CHECK(g_default_keys == 1);
    m.act(Action::back);

    // the mouse: a row it is over, never a header, and a slider to its ends and between
    m.open();
    for (int i = 0; i < 4; ++i) m.act(Action::down);
    m.act(Action::confirm);
    CHECK(m.page == Page::controls);
    m.point(0);
    CHECK(m.cursor == 1);
    m.point(2);
    CHECK(focus().setting == kStickDeadzone);
    m.slide(-1), CHECK(g_value[kStickDeadzone] == 0);
    m.slide(0.52f), CHECK(g_value[kStickDeadzone] == 25);
    m.slide(2), CHECK(g_value[kStickDeadzone] == 50);

    // what cannot be taken back asks twice, and forgets the first press when the cursor moves
    m.open();
    for (int i = 0; i < 6; ++i) m.act(Action::down);
    m.act(Action::confirm);
    CHECK(focus().kind == Kind::reset_all);
    m.act(Action::confirm), drawable(m.line().c_str());
    CHECK(g_value[kShowFps] == 1);
    m.act(Action::down), m.act(Action::confirm), drawable(m.line().c_str());
    CHECK(focus().kind == Kind::quit && !g_quit);
    m.act(Action::up), m.act(Action::down), m.act(Action::confirm);
    CHECK(!g_quit);
    m.act(Action::confirm);
    CHECK(g_quit);
    m.act(Action::up), m.act(Action::confirm), m.act(Action::confirm), drawable(m.line().c_str());
    for (int i = 0; i < kCount; ++i) CHECK(g_value[i] == value_info(static_cast<Setting>(i)).standard);
    m.act(Action::back), m.act(Action::down), m.act(Action::left);  // EXIT; nothing beside it
    CHECK(m.page == Page::root && focus().kind == Kind::back);
    m.act(Action::confirm);
    CHECK(m.closed);
    std::puts("pcs_menu_test: ok");
}
