// Self-check of the PC SETTINGS menu model and its texts (no game, no window). Run: bash tests/run.sh
#include "game_text.hpp"
#include "menu.hpp"

#include <cstdio>
#include <cstdlib>

static int g_value[port_settings::kCount];
int port_settings::get(Setting s) { return g_value[s]; }
void port_settings::set(Setting s, int v) { g_value[s] = v; }

#define CHECK(x) ((x) ? void() : (std::printf("FAILED line %d: %s\n", __LINE__, #x), std::exit(1)))

static void drawable(const char *s) {
    for (int row, column; *s; ++s)
        if (!pcs::glyph(*s, row, column)) std::printf("FAILED: the font has no '%c'\n", *s), std::exit(1);
}

int main() {
    using namespace pcs;
    for (const Page p : {Page::root, Page::display}) {
        drawable(page_info(p).title);
        for (const Row &r : page_info(p).rows) {
            drawable(r.label);
            if (r.kind == Kind::value)
                for (const char *name : value_info(r.setting).names) drawable(name);
        }
        CHECK(page_info(p).rows.back().kind == Kind::back);
    }
    int row = 0, column = 0;
    CHECK(glyph('A', row, column) && row == 3 && column == 0);
    CHECK(glyph('z', row, column) && row == 6 && column == 5);
    CHECK(glyph('.', row, column) && row == 1 && column == 8);
    CHECK(!glyph('$', row, column) && !glyph('\x7f', row, column));

    Menu m;
    m.open();
    m.act(Action::down), m.act(Action::confirm);  // Graphics is not made yet
    CHECK(m.page == Page::root && m.notice_frames > 0);
    drawable(m.notice);
    m.act(Action::up), m.act(Action::confirm);
    CHECK(m.page == Page::display && m.cursor == 0);
    for (int i = 0; i < port_settings::kCount; ++i) {  // every value goes round both ways
        const auto setting = page_info(Page::display).rows[m.cursor].setting;
        const int count = static_cast<int>(value_info(setting).names.size());
        g_value[setting] = 0;
        m.act(Action::left);
        CHECK(g_value[setting] == count - 1);
        m.act(Action::right);
        CHECK(g_value[setting] == 0);
        g_value[setting] = count - 1;
        m.act(Action::down);
    }
    CHECK(page_info(Page::display).rows[m.cursor].kind == Kind::defaults);
    m.act(Action::right);
    CHECK(page_info(Page::display).rows[m.cursor].kind == Kind::back);
    m.act(Action::left), m.act(Action::confirm);
    drawable(m.notice);
    for (int i = 0; i < port_settings::kCount; ++i) CHECK(g_value[i] == value_info(static_cast<port_settings::Setting>(i)).standard);
    m.act(Action::back);
    CHECK(m.page == Page::root && m.cursor == 0 && !m.closed);
    m.act(Action::up), m.act(Action::left);  // EXIT; nothing beside it
    CHECK(m.cursor == static_cast<int>(page_info(Page::root).rows.size()) - 1);
    m.act(Action::confirm);
    CHECK(m.closed);
    std::puts("pcs_menu_test: ok");
}
