// The Bouncer — Recompiled launcher (Windows, Win32 + GDI+).
// Small game-art launcher: picks the player's own disc, starts ps2run and exposes
// a few display/settings switches. All game data stays in the disc and in
// ps2-native-recomp/games; this launcher only reads launcher.ini beside itself.
#define UNICODE
#define _UNICODE
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <gdiplus.h>
#include <xinput.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <string>
#include <vector>

using namespace Gdiplus;

static const int W = 1040, H = 650;
static HWND g_hwnd;
static HINSTANCE g_inst;
static ULONG_PTR g_gdiplusToken;
static std::wstring g_base, g_ini, g_art;
static Bitmap *g_artBmp = nullptr;
static int g_scale = 2;
static bool g_fullscreen = false, g_wide = false, g_settings = false;
static int g_hover = -1;
static int g_focus = 0;
static WORD g_padPrev = 0;
static std::wstring g_disc, g_status;
static RECT g_playRc, g_setRc, g_quitRc;
static RECT g_optRc[2];
static RECT g_resRc[4];
static RECT g_sPlayRc, g_sBackRc;

static std::wstring exeDir() {
    wchar_t buf[MAX_PATH]; GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring s(buf); size_t p = s.find_last_of(L"\\/"); return p == std::wstring::npos ? L"." : s.substr(0, p);
}
static bool exists(const std::wstring &p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
static std::wstring trim(std::wstring s) {
    while (!s.empty() && (s.back() == L'\r' || s.back() == L'\n' || s.back() == L' ')) s.pop_back();
    size_t a = 0; while (a < s.size() && s[a] == L' ') ++a; return s.substr(a);
}
static std::string narrow(const std::wstring &s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string r(n, 0); WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), r.data(), n, nullptr, nullptr); return r;
}
static std::wstring widen(const std::string &s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring r(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), r.data(), n); return r;
}
static std::wstring defaultDisc() { return g_base + L"\\ps2-native-recomp\\games\\bouncer\\disc.iso"; }
static std::wstring keysIniPath() { return g_base + L"\\ps2-native-recomp\\games\\bouncer\\keys.ini"; }

// The toolkit's runtime reads resolution, picture look, 2D sharpness and key
// bindings from games/bouncer/keys.ini. The launcher writes its resolution
// choice there too, so the launcher and the F1 overlay have one source of truth.
static int readKeysScale() {
    std::ifstream f(narrow(keysIniPath()));
    std::string line;
    while (std::getline(f, line)) {
        std::string t;
        for (char ch : line) if (ch != ' ' && ch != '\t' && ch != '\r') t.push_back(ch);
        if (t.rfind("scale=", 0) == 0) { try { int v = std::stoi(t.substr(6)); if (v >= 1 && v <= 4) return v; } catch (...) {} }
    }
    return 0;
}
static void writeKeysScale(int scale) {
    std::wstring path = keysIniPath();
    std::vector<std::string> lines;
    bool had = false, found = false;
    { std::ifstream f(narrow(path)); std::string line; while (std::getline(f, line)) { had = true; if (!line.empty() && line.back() == '\r') line.pop_back(); lines.push_back(line); } }
    for (auto &line : lines) {
        std::string t;
        for (char ch : line) if (ch != ' ' && ch != '\t') t.push_back(ch);
        if (t.rfind("scale=", 0) == 0) { line = "scale = " + std::to_string(scale); found = true; }
    }
    if (!found) lines.push_back("scale = " + std::to_string(scale));
    std::ofstream f(narrow(path), std::ios::trunc);
    if (!had) f << "# written by TheBouncerRecomp launcher\n";
    for (const auto &line : lines) f << line << "\n";
}

static void loadIni() {
    g_ini = g_base + L"\\launcher.ini";
    std::ifstream f(narrow(g_ini));
    std::string line;
    while (std::getline(f, line)) {
        size_t e = line.find('='); if (e == std::string::npos) continue;
        std::string k = line.substr(0, e), v = line.substr(e + 1);
        if (k == "disc") g_disc = widen(v);
        else if (k == "fullscreen") g_fullscreen = (v == "1" || v == "true");
        else if (k == "widescreen") g_wide = (v == "1" || v == "true");
        else if (k == "scale") { try { g_scale = std::clamp(std::stoi(v), 1, 4); } catch (...) { g_scale = 2; } }
    }
    int ks = readKeysScale();
    if (ks >= 1 && ks <= 4) g_scale = ks;
    if (g_disc.empty() || !exists(g_disc)) g_disc = defaultDisc();
}
static void saveIni() {
    std::ofstream f(narrow(g_ini), std::ios::trunc);
    f << "disc=" << narrow(g_disc) << "\nfullscreen=" << (g_fullscreen ? 1 : 0)
      << "\nwidescreen=" << (g_wide ? 1 : 0) << "\nscale=" << g_scale << "\n";
    writeKeysScale(g_scale);
}

static void pickDisc() {
    wchar_t buf[MAX_PATH] = L"";
    if (!g_disc.empty()) wcsncpy_s(buf, g_disc.c_str(), _TRUNCATE);
    OPENFILENAMEW of{}; of.lStructSize = sizeof(of); of.hwndOwner = g_hwnd; of.lpstrFilter = L"The Bouncer disc image (*.iso;*.zip;*.7z)\0*.iso;*.zip;*.7z\0All files\0*.*\0";
    of.lpstrFile = buf; of.nMaxFile = MAX_PATH; of.lpstrTitle = L"Choose your own The Bouncer (USA) disc image";
    of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&of)) { g_disc = buf; saveIni(); }
}

static bool launchGame() {
    std::wstring exe = g_base + L"\\ps2-native-recomp\\build\\native-bouncer\\ps2run.exe";
    if (!exists(exe)) {
        MessageBoxW(g_hwnd, L"The game has not been built yet.\n\nRun tools/build.sh with your own The Bouncer (USA) ISO first, then open this launcher again.", L"The Bouncer — Recompiled", MB_ICONINFORMATION);
        return false;
    }
    if (g_disc.empty() || !exists(g_disc)) { pickDisc(); if (g_disc.empty() || !exists(g_disc)) return false; }
    // If the toolkit's prepared disc copy exists, it is the safest default when the user's selected image moved.
    std::wstring discArg = exists(defaultDisc()) ? defaultDisc() : g_disc;
    if (!exists(discArg)) discArg = g_disc;
    std::wstring cmd = L"\"" + exe + L"\" games/bouncer/disc/SLUS_200.69 --disc \"" + discArg +
        L"\" " + (g_fullscreen ? L"--fullscreen" : L"--window") + L" --game-dir games/bouncer --memcard games/bouncer/bouncer.ps2";
    if (g_wide) cmd += L" --widescreen";
    // Resolution is owned by games/bouncer/keys.ini; clear any inherited override
    // so the launcher and the in-game F1 settings stay in agreement.
    writeKeysScale(g_scale);
    SetEnvironmentVariableW(L"PS2_SCALE", nullptr);
    SetEnvironmentVariableW(L"PS2_WINDOW_TITLE", L"The Bouncer");
    STARTUPINFOW si{}; si.cb = sizeof(si); PROCESS_INFORMATION pi{};
    std::wstring wd = g_base + L"\\ps2-native-recomp";
    std::vector<wchar_t> mutableCmd(cmd.begin(), cmd.end()); mutableCmd.push_back(0);
    if (!CreateProcessW(exe.c_str(), mutableCmd.data(), nullptr, nullptr, FALSE, CREATE_NEW_PROCESS_GROUP, nullptr, wd.c_str(), &si, &pi)) {
        MessageBoxW(g_hwnd, L"Could not start ps2run.exe.", L"The Bouncer — Recompiled", MB_ICONERROR); return false;
    }
    ShowWindow(g_hwnd, SW_HIDE);
    WaitForSingleObject(pi.hProcess, INFINITE);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    ShowWindow(g_hwnd, SW_SHOW); SetForegroundWindow(g_hwnd);
    return true;
}

static void layout() {
    g_playRc = { 600, 250, 964, 306 }; g_setRc = { 600, 320, 964, 376 }; g_quitRc = { 600, 390, 964, 446 };
    g_optRc[0] = { 600, 204, 964, 254 }; g_optRc[1] = { 600, 264, 964, 314 };
    g_resRc[0] = { 600, 360, 684, 410 }; g_resRc[1] = { 690, 360, 774, 410 }; g_resRc[2] = { 780, 360, 864, 410 }; g_resRc[3] = { 870, 360, 954, 410 };
    g_sPlayRc = { 600, 448, 964, 500 }; g_sBackRc = { 600, 512, 964, 564 };
}
static int hit(POINT p, bool settings) {
    if (!settings) {
        if (PtInRect(&g_playRc, p)) return 0; if (PtInRect(&g_setRc, p)) return 1; if (PtInRect(&g_quitRc, p)) return 2;
    } else {
        for (int i = 0; i < 2; ++i) if (PtInRect(&g_optRc[i], p)) return 10 + i;
        for (int i = 0; i < 4; ++i) if (PtInRect(&g_resRc[i], p)) return 12 + i;
        if (PtInRect(&g_sPlayRc, p)) return 1;
        if (PtInRect(&g_sBackRc, p)) return 2;
    }
    return -1;
}

static void roundRect(Graphics &g, const Rect &r, int rad, Brush &fill, Pen &pen) {
    GraphicsPath p; int d = rad * 2;
    p.AddArc(r.X, r.Y, d, d, 180, 90); p.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    p.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90); p.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    p.CloseFigure(); g.FillPath(&fill, &p); g.DrawPath(&pen, &p);
}
static void text(Graphics &g, const wchar_t *s, float x, float y, float size, Color col, int style = FontStyleRegular, const wchar_t *fam = L"Segoe UI") {
    FontFamily ff(fam); Font f(&ff, size, style, UnitPixel); SolidBrush b(col);
    StringFormat sf; sf.SetAlignment(StringAlignmentNear); sf.SetLineAlignment(StringAlignmentNear);
    g.DrawString(s, -1, &f, PointF(x, y), &sf, &b);
}
static void centered(Graphics &g, const wchar_t *s, const RECT &rc, float size, Color col, int style = FontStyleRegular, const wchar_t *fam = L"Segoe UI") {
    FontFamily ff(fam); Font f(&ff, size, style, UnitPixel); SolidBrush b(col);
    StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(s, -1, &f, RectF((float)rc.left, (float)rc.top, (float)(rc.right - rc.left), (float)(rc.bottom - rc.top)), &sf, &b);
}
static void centered(Graphics &g, const wchar_t *s, const Rect &r, float size, Color col, int style = FontStyleRegular, const wchar_t *fam = L"Segoe UI") {
    RECT rc{ r.X, r.Y, r.X + r.Width, r.Y + r.Height }; centered(g, s, rc, size, col, style, fam);
}

static void draw(Graphics &g) {
    layout();
    LinearGradientBrush bg(Point(0, 0), Point(W, H), Color(255, 8, 12, 20), Color(255, 22, 30, 46));
    g.FillRectangle(&bg, 0, 0, W, H);
    // top header strip
    SolidBrush strip(Color(255, 5, 8, 14)); g.FillRectangle(&strip, 0, 0, W, 82);
    SolidBrush red(Color(255, 196, 36, 48)); g.FillRectangle(&red, 0, 80, W, 2);
    text(g, L"THE BOUNCER", 40, 16, 36, Color(255, 230, 234, 240), FontStyleBold, L"Bahnschrift");
    text(g, L"RECOMPILED  ·  PC EDITION", 410, 33, 15, Color(255, 196, 36, 48), FontStyleBold);
    text(g, L"USA  ·  SLUS-20069  ·  PS2", W - 300, 34, 13, Color(255, 140, 155, 175));

    // Art panel
    Rect art(36, 112, 520, 406);
    SolidBrush panel(Color(255, 12, 17, 27)); Pen edge(Color(255, 54, 68, 90), 1.5f);
    roundRect(g, art, 6, panel, edge);
    if (g_artBmp && g_artBmp->GetLastStatus() == Ok) {
        float iw = (float)g_artBmp->GetWidth(), ih = (float)g_artBmp->GetHeight();
        float boxW = (float)art.Width - 12, boxH = (float)art.Height - 12;
        float s = std::min(boxW / iw, boxH / ih);
        float dw = iw * s, dh = ih * s, dx = art.X + (art.Width - dw) / 2, dy = art.Y + (art.Height - dh) / 2;
        g.SetClip(Rect(art.X + 4, art.Y + 4, art.Width - 8, art.Height - 8));
        g.DrawImage(g_artBmp, (int)dx, (int)dy, (int)dw, (int)dh);
        g.ResetClip();
    } else {
        centered(g, L"THE BOUNCER", art, 44, Color(255, 190, 200, 215), FontStyleBold, L"Bahnschrift");
        centered(g, L"art: launcher-art.png", RECT{ art.X, art.Y + 60, art.X + art.Width, art.Y + art.Height }, 13, Color(255, 100, 115, 135));
    }
    text(g, L"Native static recompilation. No emulator. No game data in the download.", 38, 532, 13, Color(255, 125, 140, 162));
    text(g, L"Your own disc is read at run time. Saves go to games\\bouncer\\bouncer.ps2.", 38, 554, 6.0f * 2.1f, Color(255, 125, 140, 162));
    text(g, L"Keyboard + mouse + controller  ·  F1 quick menu  ·  F11 fullscreen", 38, 598, 13, Color(255, 92, 108, 132));

    if (!g_settings) {
        Color fill = Color(255, 196, 36, 48);
        auto button = [&](RECT rc, const wchar_t *label, bool primary, int id) {
            bool foc = (!g_settings && g_focus == id);
            SolidBrush b(primary ? fill : (foc ? Color(255, 40, 54, 78) : Color(255, 26, 35, 52)));
            Pen p((primary || foc) ? Color(255, 255, 110, 118) : Color(255, 70, 86, 112), foc ? 2.2f : 1.4f);
            roundRect(g, Rect(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top), 6, b, p);
            centered(g, label, rc, primary ? 20 : 16, primary ? Color(255, 255, 255, 255) : Color(255, 226, 232, 242), FontStyleBold);
        };
        button(g_playRc, L"PLAY", true, 0); button(g_setRc, L"SETTINGS", false, 1); button(g_quitRc, L"QUIT", false, 2);
        text(g, L"Disc", 600, 486, 13, Color(255, 120, 136, 160), FontStyleBold);
        std::wstring d = g_disc; if (d.size() > 48) d = L"…" + d.substr(d.size() - 47);
        text(g, d.c_str(), 600, 506, 12, Color(255, 190, 200, 214));
        text(g, L"Memory card: games\\bouncer\\bouncer.ps2", 600, 540, 12, Color(255, 120, 136, 160));
        text(g, L"Enter / click PLAY to start  ·  S settings  ·  Esc quit", 600, 582, 12, Color(255, 92, 108, 132));
    } else {
        text(g, L"SETTINGS", 600, 118, 26, Color(255, 232, 236, 242), FontStyleBold, L"Bahnschrift");
        text(g, L"Display", 600, 170, 13, Color(255, 196, 36, 48), FontStyleBold);
        auto row = [&](int i, const wchar_t *label, const wchar_t *value, bool active) {
            RECT rc = g_optRc[i]; bool foc = g_settings && g_focus == i; SolidBrush b((active || foc) ? Color(255, 40, 54, 78) : Color(255, 22, 30, 44)); Pen p((foc || active) ? Color(255, 120, 240, 180) : Color(255, 66, 82, 108), foc ? 2.0f : 1.2f);
            roundRect(g, Rect(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top), 5, b, p);
            text(g, label, (float)rc.left + 14, (float)rc.top + 13, 15, Color(255, 220, 226, 238));
            StringFormat sf; sf.SetAlignment(StringAlignmentFar); sf.SetLineAlignment(StringAlignmentCenter);
            FontFamily ff(L"Segoe UI"); Font f(&ff, 14, active ? FontStyleBold : FontStyleRegular, UnitPixel);
            SolidBrush tb(active ? Color(255, 120, 240, 180) : Color(255, 160, 172, 192));
            g.DrawString(value, -1, &f, RectF((float)rc.left, (float)rc.top, (float)(rc.right - rc.left - 14), (float)(rc.bottom - rc.top)), &sf, &tb);
        };
        row(0, L"Fullscreen", g_fullscreen ? L"ON" : L"OFF", g_fullscreen);
        row(1, L"Widescreen 16:9", g_wide ? L"ON" : L"OFF", g_wide);
        text(g, L"Resolution", 600, 330, 13, Color(255, 196, 36, 48), FontStyleBold);
        for (int i = 0; i < 4; ++i) {
            RECT rc = g_resRc[i]; bool on = (g_scale == i + 1);
            bool rf = g_settings && g_focus == 2; SolidBrush b((on || rf) ? Color(255, 40, 54, 78) : Color(255, 22, 30, 44)); Pen p((on || rf) ? Color(255, 120, 240, 180) : Color(255, 66, 82, 108), (on || rf) ? 1.8f : 1.2f);
            roundRect(g, Rect(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top), 5, b, p);
            static const wchar_t *labels[4] = { L"1x native", L"2x sharp", L"3x high", L"4x ultra" };
            centered(g, labels[i], rc, 14, on ? Color(255, 120, 240, 180) : Color(255, 220, 226, 238), on ? FontStyleBold : FontStyleRegular);
        }
        text(g, L"Changes are saved to launcher.ini and apply on the next Play.", 600, 424, 12, Color(255, 125, 140, 162));
        SolidBrush bs(Color(255, 196, 36, 48)); Pen ps(Color(255, 255, 110, 118), g_focus == 3 ? 2.4f : 1.4f);
        roundRect(g, Rect(g_sPlayRc.left, g_sPlayRc.top, 364, 52), 6, bs, ps); centered(g, L"PLAY", g_sPlayRc, 20, Color(255, 255, 255, 255), FontStyleBold);
        SolidBrush bq(g_focus == 4 ? Color(255, 40, 54, 78) : Color(255, 26, 35, 52)); Pen pback(g_focus == 4 ? Color(255, 120, 240, 180) : Color(255, 70, 86, 112), g_focus == 4 ? 2.2f : 1.4f); roundRect(g, Rect(g_sBackRc.left, g_sBackRc.top, 364, 52), 6, bq, pback);
        centered(g, L"BACK", g_sBackRc, 16, Color(255, 226, 232, 242), FontStyleBold);
        text(g, L"Enter / click PLAY to start  ·  Esc / S back", 600, 590, 12, Color(255, 92, 108, 132));
    }
}

static void adjust(int dir) {
    if (!g_settings) return;
    if (g_focus == 0) g_fullscreen = !g_fullscreen;
    else if (g_focus == 1) g_wide = !g_wide;
    else if (g_focus == 2) g_scale = std::clamp(g_scale + dir, 1, 4);
    else return;
    saveIni(); InvalidateRect(g_hwnd, nullptr, FALSE);
}
static void activate(int n) {
    if (!g_settings) {
        if (n == 0) launchGame();
        else if (n == 1) { g_settings = true; g_focus = 0; InvalidateRect(g_hwnd, nullptr, FALSE); }
        else if (n == 2) PostQuitMessage(0);
        return;
    }
    if (n == 0) { g_fullscreen = !g_fullscreen; saveIni(); }
    else if (n == 1) { g_wide = !g_wide; saveIni(); }
    else if (n == 2) { g_scale = (g_scale % 4) + 1; saveIni(); }
    else if (n == 3) { launchGame(); return; }
    else if (n == 4) { g_settings = false; g_focus = 0; }
    InvalidateRect(g_hwnd, nullptr, FALSE);
}
static void pad_poll() {
    if (GetForegroundWindow() != g_hwnd) return;
    XINPUT_STATE xs{}; if (XInputGetState(0, &xs) != ERROR_SUCCESS) return;
    WORD b = xs.Gamepad.wButtons, pressed = b & ~g_padPrev; g_padPrev = b;
    if (!pressed) return;
    int top = g_settings ? 4 : 2;
    if (pressed & XINPUT_GAMEPAD_DPAD_UP) { g_focus = g_focus == 0 ? top : g_focus - 1; InvalidateRect(g_hwnd, nullptr, FALSE); }
    if (pressed & XINPUT_GAMEPAD_DPAD_DOWN) { g_focus = g_focus == top ? 0 : g_focus + 1; InvalidateRect(g_hwnd, nullptr, FALSE); }
    if (pressed & XINPUT_GAMEPAD_DPAD_LEFT) adjust(-1);
    if (pressed & XINPUT_GAMEPAD_DPAD_RIGHT) adjust(1);
    if (pressed & XINPUT_GAMEPAD_A) activate(g_focus);
    if (pressed & XINPUT_GAMEPAD_B) { if (g_settings) { g_settings = false; g_focus = 0; InvalidateRect(g_hwnd, nullptr, FALSE); } else PostQuitMessage(0); }
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        g_hwnd = h; layout();
        g_art = exists(g_base + L"\\launcher-art.png") ? g_base + L"\\launcher-art.png" : g_base + L"\\docs\\screenshots\\title-main-menu.png";
        if (exists(g_art)) g_artBmp = new Bitmap(g_art.c_str());
        SetTimer(h, 1, 40, nullptr);
        return 0; }
    case WM_TIMER: pad_poll(); return 0;
    case WM_MOUSEMOVE: { POINT p{ LOWORD(l), HIWORD(l) }; int n = hit(p, g_settings); if (n != g_hover) { g_hover = n; InvalidateRect(h, nullptr, FALSE); } return 0; }
    case WM_LBUTTONUP: {
        POINT p{ LOWORD(l), HIWORD(l) }; int n = hit(p, g_settings);
        if (!g_settings) {
            if (n == 0) launchGame(); else if (n == 1) { g_settings = true; g_focus = 0; InvalidateRect(h, nullptr, FALSE); }
            else if (n == 2) PostQuitMessage(0);
        } else {
            if (n == 10) { g_fullscreen = !g_fullscreen; saveIni(); }
            else if (n == 11) { g_wide = !g_wide; saveIni(); }
            else if (n == 12) { g_scale = 1; saveIni(); }
            else if (n == 13) { g_scale = 2; saveIni(); }
            else if (n == 14) { g_scale = 3; saveIni(); }
            else if (n == 15) { g_scale = 4; saveIni(); }
            else if (n == 1) { launchGame(); }
            else if (n == 2) { g_settings = false; g_focus = 0; }
            InvalidateRect(h, nullptr, FALSE);
        }
        return 0; }
    case WM_KEYDOWN: {
        int top = g_settings ? 4 : 2;
        if (w == VK_ESCAPE) { if (g_settings) { g_settings = false; g_focus = 0; InvalidateRect(h, nullptr, FALSE); } else PostQuitMessage(0); }
        else if (w == VK_RETURN) activate(g_focus);
        else if (w == 'S') { g_settings = !g_settings; g_focus = 0; InvalidateRect(h, nullptr, FALSE); }
        else if (w == VK_UP) { g_focus = g_focus == 0 ? top : g_focus - 1; InvalidateRect(h, nullptr, FALSE); }
        else if (w == VK_DOWN) { g_focus = g_focus == top ? 0 : g_focus + 1; InvalidateRect(h, nullptr, FALSE); }
        else if (w == VK_LEFT) adjust(-1);
        else if (w == VK_RIGHT) adjust(1);
        return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        Graphics screen(dc); Bitmap buf(W, H, PixelFormat32bppPARGB); Graphics g(&buf);
        g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit); g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        draw(g); screen.DrawImage(&buf, 0, 0);
        EndPaint(h, &ps); return 0; }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    // Per-monitor DPI awareness v2 so the launcher is drawn at native pixels on 4K/high-DPI displays.
    if (HMODULE u = GetModuleHandleW(L"user32.dll")) {
        typedef BOOL (WINAPI *SetDpiCtxFn)(HANDLE);
        auto setCtx = reinterpret_cast<SetDpiCtxFn>(GetProcAddress(u, "SetProcessDpiAwarenessContext"));
        if (setCtx) setCtx(reinterpret_cast<HANDLE>(-4)); else SetProcessDPIAware();
    }
    g_inst = inst; g_base = exeDir();
    GdiplusStartupInput si; GdiplusStartup(&g_gdiplusToken, &si, nullptr);
    loadIni(); g_disc = g_disc; // may point to default disc.iso
    if (!exists(g_disc)) g_disc = defaultDisc();
    WNDCLASSW wc{}; wc.lpfnWndProc = proc; wc.hInstance = inst; wc.lpszClassName = L"TheBouncerRecompLauncher"; wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH); RegisterClassW(&wc);
    RECT r{ 0, 0, W, H }; DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&r, style, FALSE);
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"The Bouncer — Recompiled Launcher", style, (GetSystemMetrics(SM_CXSCREEN) - (r.right - r.left)) / 2,
        (GetSystemMetrics(SM_CYSCREEN) - (r.bottom - r.top)) / 2, r.right - r.left, r.bottom - r.top, nullptr, nullptr, inst, nullptr);
    ShowWindow(hwnd, show); UpdateWindow(hwnd);
    MSG msg; while (GetMessageW(&msg, nullptr, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    delete g_artBmp; GdiplusShutdown(g_gdiplusToken); return 0;
}
