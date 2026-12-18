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
#include <shellapi.h>
#include <xinput.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace Gdiplus;

static const int W = 1040, H = 650;
static HWND g_hwnd;
static HINSTANCE g_inst;
static ULONG_PTR g_gdiplusToken;
static std::wstring g_base, g_ini, g_art;
static Bitmap *g_artBmp = nullptr;
static int g_scale = 0;  // 0 auto (step down to hold 60 fps), 1 or 2 fixed
static int g_upscaler = 1;  // 0 off, 1 auto, 2 spatial (edge-directed, as in FSR 1), 3 sharp (cubic)
static bool g_fullscreen = false, g_wide = false, g_sharpTex = false, g_settings = false;
static int g_hover = -1;
static int g_focus = 0;
static WORD g_padPrev = 0;
static std::wstring g_disc, g_status, g_discStatus;
static bool g_discOk = false;
static RECT g_playRc, g_setRc, g_quitRc;
static RECT g_optRc[2];
static RECT g_upRc, g_texRc;
static RECT g_resRc[3];  // Auto, 1x, 2x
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

// --- Disc identification (content, not file name) ---------------------------
// Reads SYSTEM.CNF from a plain 2048-byte-sector ISO9660 image and checks for
// the USA The Bouncer boot program serial. Archives are built by Play.cmd and
// the resulting games/bouncer/disc.iso is picked/runs here.
static std::uint32_t le32(const unsigned char *p) {
    return (std::uint32_t)p[0] | ((std::uint32_t)p[1] << 8) | ((std::uint32_t)p[2] << 16) | ((std::uint32_t)p[3] << 24);
}
static bool readAt(std::FILE *f, std::uint64_t off, void *buf, std::size_t n) {
    if (_fseeki64(f, (__int64)off, SEEK_SET) != 0) return false;
    return std::fread(buf, 1, n, f) == n;
}
static bool endsWithIso(const std::wstring &p) {
    if (p.size() < 4) return false;
    std::wstring e = p.substr(p.size() - 4);
    for (auto &c : e) c = (wchar_t)std::towlower(c);
    return e == L".iso";
}
static void backupCard() {
    std::wstring card = g_base + L"\\ps2-native-recomp\\games\\bouncer\\bouncer.ps2";
    if (!exists(card)) return;
    std::wstring dir = g_base + L"\\saves-backup";
    CreateDirectoryW(dir.c_str(), nullptr);
    SYSTEMTIME st{}; GetLocalTime(&st);
    wchar_t name[128];
    swprintf(name, 128, L"%ls\\bouncer-%04u%02u%02u-%02u%02u%02u-%llu.ps2", dir.c_str(), st.wYear, st.wMonth, st.wDay,
             st.wHour, st.wMinute, st.wSecond, (unsigned long long)(GetTickCount64() % 1000000));
    CopyFileW(card.c_str(), name, TRUE);
    // Keep the newest 30 backups, delete only files matching our own backup name.
    std::vector<std::wstring> files;
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((dir + L"\\bouncer-*.ps2").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do files.push_back(fd.cFileName); while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(files.begin(), files.end(), [](const std::wstring &a, const std::wstring &b) { return a > b; });
    for (std::size_t i = 30; i < files.size(); ++i) DeleteFileW((dir + L"\\" + files[i]).c_str());
}
static bool endsWithArchive(const std::wstring &p) {
    if (p.size() < 4) return false;
    std::wstring e = p.substr(p.size() - 4);
    for (auto &c : e) c = (wchar_t)std::towlower(c);
    return e == L".zip" || e == L".7z";
}
static std::wstring validateDisc(const std::wstring &path) {
    if (endsWithArchive(path)) return L"Please pick an extracted .iso image. Use Play.cmd to build directly from a .zip or .7z archive.";
    if (!exists(path)) return L"Disc image not found.";
    if (!endsWithIso(path)) return L"Please pick an extracted .iso image. Use Play.cmd to build directly from a .zip or .7z archive.";
    std::FILE *f = _wfopen(path.c_str(), L"rb");
    if (!f) return L"Could not open the disc image.";
    unsigned char pvd[2048];
    if (!readAt(f, 16ull * 2048ull, pvd, sizeof pvd) || std::memcmp(pvd + 1, "CD001", 5) != 0) {
        std::fclose(f); return L"Not a PS2 DVD ISO9660 image (no primary volume descriptor).";
    }
    const std::uint32_t rootLba = le32(pvd + 156 + 2), rootLen = std::min<std::uint32_t>(le32(pvd + 156 + 10), 65536);
    if (!rootLba || rootLen < 34) { std::fclose(f); return L"Disc directory is unreadable."; }
    std::vector<unsigned char> dir(rootLen);
    if (!readAt(f, (std::uint64_t)rootLba * 2048ull, dir.data(), dir.size())) {
        std::fclose(f); return L"Could not read the disc directory.";
    }
    std::uint32_t sysLba = 0, sysLen = 0;
    for (std::size_t off = 0; off + 34 <= dir.size();) {
        const std::uint32_t recLen = dir[off];
        if (!recLen) { off = (off / 2048 + 1) * 2048; continue; }
        if (off + recLen > dir.size()) break;
        const std::size_t nameLen = dir[off + 32];
        if (nameLen && off + 33 + nameLen <= off + recLen) {
            std::string name((const char *)&dir[off + 33], nameLen);
            std::size_t semi = name.find(';');
            if (semi != std::string::npos) name.resize(semi);
            std::wstring wn(name.begin(), name.end());
            for (auto &c : wn) c = (wchar_t)std::towupper(c);
            if (wn == L"SYSTEM.CNF") {
                sysLba = le32(&dir[off + 2]); sysLen = std::max<std::uint32_t>(le32(&dir[off + 10]), 1);
                break;
            }
        }
        off += recLen;
    }
    if (!sysLba || sysLen > 65536) { std::fclose(f); return L"SYSTEM.CNF not found (not a PlayStation 2 disc, or a truncated image)."; }
    std::vector<unsigned char> cnf(sysLen);
    if (!readAt(f, (std::uint64_t)sysLba * 2048ull, cnf.data(), cnf.size())) {
        std::fclose(f); return L"Could not read SYSTEM.CNF.";
    }
    std::fclose(f);
    std::string text((const char *)cnf.data(), cnf.size());
    for (auto &c : text) c = (char)std::toupper((unsigned char)c);
    if (text.find("SLUS_200.69") != std::string::npos) return L"Verified: The Bouncer (USA), SLUS-20069.";
    if (text.find("BOOT2") == std::string::npos && text.find("BOOT =") == std::string::npos)
        return L"SYSTEM.CNF has no PlayStation boot entry.";
    return L"Wrong disc: this is not The Bouncer (USA), SLUS-20069.";
}

// The toolkit's runtime reads resolution, picture look, 2D sharpness and key
// bindings from games/bouncer/keys.ini. The launcher writes its resolution
// choice there too, so the launcher and the F1 overlay have one source of truth.
// Resolution scale: 0 = auto (starts at 2x, steps down to 1x if frames miss 60 fps), 1 or 2 fixed; 3 and 4 of older versions were too slow and count as 2.
static int readKeysScale() {
    std::ifstream f{std::filesystem::path(keysIniPath())};
    std::string line;
    int found = -1;
    while (std::getline(f, line)) {
        std::string t;
        for (char ch : line) if (ch != ' ' && ch != '\t' && ch != '\r') t.push_back((char)std::tolower((unsigned char)ch));
        if (t.rfind("scale=", 0) == 0) {
            const std::string v = t.substr(6);
            if (v == "auto" || v == "0") found = 0;
            else { try { int n = std::stoi(v); if (n >= 1 && n <= 4) found = std::min(n, 2); } catch (...) {} }
        }
    }
    return found;
}
static void writeKeysKeyValue(const std::wstring &path, const char *key, const std::string &value) {
    std::vector<std::string> lines;
    bool had = false, found = false;
    const std::string prefix = std::string(key) + "=";
    { std::ifstream f{std::filesystem::path(path)}; std::string line; while (std::getline(f, line)) { had = true; if (!line.empty() && line.back() == '\r') line.pop_back(); lines.push_back(line); } }
    for (auto &line : lines) {
        std::string t;
        for (char ch : line) if (ch != ' ' && ch != '\t') t.push_back((char)std::tolower((unsigned char)ch));
        if (t.rfind(prefix, 0) == 0) { line = std::string(key) + " = " + value; found = true; }
    }
    if (!found) lines.push_back(std::string(key) + " = " + value);
    std::ofstream f(std::filesystem::path(path), std::ios::trunc);
    if (!had) f << "# written by TheBouncerRecomp launcher\n";
    for (const auto &line : lines) f << line << "\n";
}
static void writeKeysScale(int scale) { writeKeysKeyValue(keysIniPath(), "scale", scale <= 0 ? "auto" : std::to_string(scale)); }
static const char *upscalerKeyWord(int upscaler) {
    static const char *const kWords[4] = {"off", "auto", "spatial", "sharp"};
    return kWords[upscaler >= 0 && upscaler < 4 ? upscaler : 1];
}
static const wchar_t *upscalerLabel(int upscaler) {
    static const wchar_t *const kNames[4] = { L"Off", L"Auto", L"Spatial (FSR-style)", L"Sharp (cubic)" };
    return kNames[upscaler >= 0 && upscaler < 4 ? upscaler : 1];
}
static int parseUpscaler(const std::string &raw) {
    std::string v;
    for (char ch : raw) if (ch != ' ' && ch != '\t' && ch != '\r') v.push_back((char)std::tolower((unsigned char)ch));
    if (v == "off" || v == "none" || v == "0") return 0;
    if (v == "auto" || v == "1") return 1;
    if (v == "spatial" || v == "fsr1" || v == "fsr" || v == "lanczos" || v == "2") return 2;
    if (v == "sharp" || v == "cubic" || v == "3") return 3;
    return -1;
}
static int readKeysUpscaler() {
    std::ifstream f{std::filesystem::path(keysIniPath())};
    std::string line;
    int found = -1;
    while (std::getline(f, line)) {
        std::string t;
        for (char ch : line) if (ch != ' ' && ch != '\t' && ch != '\r') t.push_back((char)std::tolower((unsigned char)ch));
        if (t.rfind("upscaler=", 0) == 0) { const int u = parseUpscaler(t.substr(9)); if (u >= 0) found = u; }
    }
    return found;
}
static void writeKeysUpscaler(int upscaler) { writeKeysKeyValue(keysIniPath(), "upscaler", upscalerKeyWord(upscaler)); }
static int readKeysFullscreen() {
    std::ifstream f{std::filesystem::path(keysIniPath())};
    std::string line;
    int found = -1;
    while (std::getline(f, line)) {
        std::string t;
        for (char ch : line) if (ch != ' ' && ch != '\t' && ch != '\r') t.push_back((char)std::tolower((unsigned char)ch));
        if (t == "fullscreen=on" || t == "fullscreen=1") found = 1;
        if (t == "fullscreen=off" || t == "fullscreen=0") found = 0;
    }
    return found;
}
static int readKeysAspect() {  // 0 the game's 4:3, 1 native 16:9
    std::ifstream f{std::filesystem::path(keysIniPath())};
    std::string line;
    int found = -1;
    while (std::getline(f, line)) {
        std::string t;
        for (char ch : line) if (ch != ' ' && ch != '\t' && ch != '\r') t.push_back((char)std::tolower((unsigned char)ch));
        if (t == "aspect=0" || t == "aspect=1") found = t.back() - '0';
    }
    return found;
}
static void writeKeysAspect(bool wide) { writeKeysKeyValue(keysIniPath(), "aspect", wide ? "1" : "0"); }
static int readKeysTextures() {  // 0 the game's own, 1 sharp
    std::ifstream f{std::filesystem::path(keysIniPath())};
    std::string line;
    int found = -1;
    while (std::getline(f, line)) {
        std::string t;
        for (char ch : line) if (ch != ' ' && ch != '\t' && ch != '\r') t.push_back((char)std::tolower((unsigned char)ch));
        if (t == "textures=0" || t == "textures=1") found = t.back() - '0';
    }
    return found;
}
static void writeKeysTextures(bool sharp) { writeKeysKeyValue(keysIniPath(), "textures", sharp ? "1" : "0"); }
static void writeKeysFullscreen(bool on) { writeKeysKeyValue(keysIniPath(), "fullscreen", on ? "on" : "off"); }
// keys.ini is the owner: the game's PC SETTINGS writes these too.
static void readKeys() {
    const int scale = readKeysScale(), upscaler = readKeysUpscaler(), fullscreen = readKeysFullscreen(), aspect = readKeysAspect(), textures = readKeysTextures();
    if (scale >= 0) g_scale = scale;
    if (upscaler >= 0) g_upscaler = upscaler;
    if (fullscreen >= 0) g_fullscreen = fullscreen == 1;
    if (aspect >= 0) g_wide = aspect == 1;
    if (textures >= 0) g_sharpTex = textures == 1;
}

static void refreshDiscStatus() {
    g_discStatus = g_disc.empty() ? L"No disc selected." : validateDisc(g_disc);
    g_discOk = g_discStatus.rfind(L"Verified:", 0) == 0;
}
static void loadIni() {
    g_ini = g_base + L"\\launcher.ini";
    std::ifstream f{std::filesystem::path(g_ini)};
    std::string line;
    while (std::getline(f, line)) {
        size_t e = line.find('='); if (e == std::string::npos) continue;
        std::string k = line.substr(0, e), v = line.substr(e + 1);
        if (k == "disc") g_disc = widen(v);
        else if (k == "fullscreen") g_fullscreen = (v == "1" || v == "true");
        else if (k == "scale") {
            if (v == "auto") g_scale = 0;
            else { try { g_scale = std::clamp(std::stoi(v), 0, 2); } catch (...) { g_scale = 0; } }
        }
        else if (k == "upscaler") { int u = parseUpscaler(v); if (u >= 0) g_upscaler = u; }
    }
    readKeys();
    if (g_disc.empty() && exists(defaultDisc())) g_disc = defaultDisc();
    refreshDiscStatus();
}
static void saveIni() {
    std::ofstream f(std::filesystem::path(g_ini), std::ios::trunc);
    f << "disc=" << narrow(g_disc) << "\nfullscreen=" << (g_fullscreen ? 1 : 0)
      << "\nscale=" << g_scale
      << "\nupscaler=" << upscalerKeyWord(g_upscaler) << "\n";
    writeKeysScale(g_scale);
    writeKeysUpscaler(g_upscaler);
    writeKeysFullscreen(g_fullscreen);
    writeKeysAspect(g_wide);
    writeKeysTextures(g_sharpTex);
}

static void pickDisc() {
    wchar_t buf[MAX_PATH] = L"";
    if (!g_disc.empty()) wcsncpy_s(buf, g_disc.c_str(), _TRUNCATE);
    OPENFILENAMEW of{}; of.lStructSize = sizeof(of); of.hwndOwner = g_hwnd; of.lpstrFilter = L"The Bouncer USA disc image (*.iso)\0*.iso\0All files\0*.*\0";
    of.lpstrFile = buf; of.nMaxFile = MAX_PATH; of.lpstrTitle = L"Choose your own The Bouncer (USA) SLUS-20069 .iso (use Play.cmd for .zip/.7z)";
    of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&of)) { g_disc = buf; saveIni(); refreshDiscStatus(); }
}

// --- Building the game (tools/build.sh --game), shown on the main page --------
// What build.sh prints goes to build/setup.log. Its steps ("== [3/6] ...") give the line and the place of the bar, and the compiler's
// own count ("[120/431]", in a log of the toolkit) moves the bar on within a step.
struct SetupStep { const char *mark; const wchar_t *label; int from, to; };  // from, to: percent of the whole time, measured on a first build
static const SetupStep kSetupSteps[] = {
    { "", L"Checking the toolkit", 0, 8 },
    { "== [1/6]", L"Reading your disc", 8, 9 },
    { "== [2/6]", L"Reading the game's program", 9, 10 },
    { "== [3/6]", L"Translating the game to C++", 10, 15 },
    { "== [4/6]", L"Compiling", 15, 28 },  // the PS2 hardware first; a second build has that already
    { "runtime: built", L"Compiling the game", 28, 88 },
    { "== [5/6]", L"Translating the vector programs", 88, 89 },
    { "== [6/6]", L"Finishing the build", 89, 100 },
};
struct SetupView { std::wstring label, last; int percent = 0; };
static SetupView readSetup(const std::string &log, const std::string &ninja) {
    const SetupStep *step = kSetupSteps;
    SetupView view;
    std::string line;
    for (std::istringstream in(log); std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty()) continue;
        view.last = widen(line);
        for (const SetupStep &s : kSetupSteps)
            if (*s.mark && line.rfind(s.mark, 0) == 0) step = &s;
    }
    view.label = step->label;
    view.percent = step->from;
    int done = 0, all = 0, n = 0, m = 0;
    for (std::istringstream in(ninja); std::getline(in, line);)
        if (std::sscanf(line.c_str(), "[%d/%d]", &n, &m) == 2) { done = n; all = m; }
    if (done < all) {  // a full count can be the one of the step before
        view.percent += (step->to - step->from) * done / all;
        view.label += L"  (" + std::to_wstring(done) + L" of " + std::to_wstring(all) + L")";
    }
    return view;
}
static std::string readFile(const std::wstring &path) {  // the build has it open
    const HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return "";
    std::string text;
    char part[4096];
    for (DWORD got = 0; ReadFile(f, part, sizeof part, &got, nullptr) && got;) text.append(part, got);
    CloseHandle(f);
    return text;
}
static std::string compilerCount(ULONGLONG since) {  // the newest ninja.log of the toolkit's build folders that this build wrote
    const std::wstring root = g_base + L"\\ps2-native-recomp\\build\\";
    std::wstring newest;
    WIN32_FIND_DATAW dir{};
    const HANDLE h = FindFirstFileW((root + L"*").c_str(), &dir);
    if (h == INVALID_HANDLE_VALUE) return "";
    do {
        const std::wstring path = root + dir.cFileName + L"\\ninja.log";
        WIN32_FILE_ATTRIBUTE_DATA file{};
        if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &file)) continue;
        const ULONGLONG written = (ULONGLONG)file.ftLastWriteTime.dwHighDateTime << 32 | file.ftLastWriteTime.dwLowDateTime;
        if (written >= since) { since = written; newest = path; }
    } while (FindNextFileW(h, &dir));
    FindClose(h);
    return newest.empty() ? "" : readFile(newest);
}
static std::wstring setupLog() { return g_base + L"\\build\\setup.log"; }
static std::wstring gameExe() { return g_base + L"\\ps2-native-recomp\\build\\native-bouncer\\ps2run.exe"; }
static HANDLE g_setup = nullptr, g_setupJob = nullptr;  // the running build, and the job that ends all of it with the launcher
static ULONGLONG g_setupStart = 0, g_setupFileTime = 0;
static SetupView g_setupView;
static bool g_setupFailed = false;

static std::wstring findBash() {
    for (const wchar_t *place : { L"%ProgramFiles%\\Git\\bin\\bash.exe", L"%ProgramFiles(x86)%\\Git\\bin\\bash.exe", L"%LOCALAPPDATA%\\Programs\\Git\\bin\\bash.exe" }) {
        wchar_t path[MAX_PATH];
        if (ExpandEnvironmentStringsW(place, path, MAX_PATH) && exists(path)) return path;
    }
    wchar_t path[MAX_PATH];
    return SearchPathW(nullptr, L"bash.exe", nullptr, MAX_PATH, path, nullptr) ? path : L"";
}
static bool startSetup(const std::wstring &disc) {
    if (g_setup) return true;
    const std::wstring bash = findBash();
    if (bash.empty()) {
        MessageBoxW(g_hwnd, L"Git Bash was not found. Install Git for Windows, then try again.", L"The Bouncer - Recompiled", MB_ICONWARNING);
        return false;
    }
    CreateDirectoryW((g_base + L"\\build").c_str(), nullptr);
    SECURITY_ATTRIBUTES inherit{ sizeof inherit, nullptr, TRUE };
    const HANDLE log = CreateFileW(setupLog().c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_ALWAYS, 0, nullptr);
    const HANDLE none = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{}; si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES; si.hStdInput = none; si.hStdOutput = si.hStdError = log;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + bash + L"\" tools/build.sh --game \"" + disc + L"\"";
    g_setupJob = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
    limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(g_setupJob, JobObjectExtendedLimitInformation, &limit, sizeof limit);
    const bool ok = log != INVALID_HANDLE_VALUE &&
                    CreateProcessW(bash.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, g_base.c_str(), &si, &pi);
    if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
    CloseHandle(none);
    if (!ok) {
        CloseHandle(g_setupJob); g_setupJob = nullptr;
        MessageBoxW(g_hwnd, L"The build could not be started.", L"The Bouncer - Recompiled", MB_ICONERROR);
        return false;
    }
    AssignProcessToJobObject(g_setupJob, pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    g_setup = pi.hProcess;
    g_setupStart = GetTickCount64();
    FILETIME now; GetSystemTimeAsFileTime(&now);
    g_setupFileTime = (ULONGLONG)now.dwHighDateTime << 32 | now.dwLowDateTime;
    g_setupFailed = g_settings = false;
    g_setupView = readSetup("", "");
    g_focus = 2;  // QUIT, the only button meanwhile
    InvalidateRect(g_hwnd, nullptr, FALSE);
    return true;
}
static void pollSetup() {
    if (!g_setup) return;
    static int calls = 0;  // the timer is for the pad; twice a second is enough here
    if (++calls % 12) return;
    const bool ended = WaitForSingleObject(g_setup, 0) == WAIT_OBJECT_0;
    const SetupView now = readSetup(readFile(setupLog()), compilerCount(g_setupFileTime));
    const int before = g_setupView.percent;
    g_setupView = now;
    g_setupView.percent = std::max(before, now.percent);  // a log of an earlier build, or a second round of compiling, does not take it back
    if (ended) {
        DWORD code = 1;
        GetExitCodeProcess(g_setup, &code);
        CloseHandle(g_setup); CloseHandle(g_setupJob);
        g_setup = g_setupJob = nullptr;
        g_setupFailed = code != 0 || !exists(gameExe());
        if (!g_setupFailed && !g_discOk && exists(defaultDisc())) { g_disc = defaultDisc(); saveIni(); }  // it came in an archive
        refreshDiscStatus();
        g_focus = 0;
        MessageBeep(g_setupFailed ? MB_ICONWARNING : MB_OK);
    }
    InvalidateRect(g_hwnd, nullptr, FALSE);
}
static bool mayClose() {
    return !g_setup || MessageBoxW(g_hwnd, L"The game is still being built. Stop it?\n\nThe next start goes on from here.", L"The Bouncer - Recompiled", MB_YESNO | MB_ICONQUESTION) == IDYES;
}

static bool launchGame() {
    if (g_setup) return false;
    const std::wstring exe = gameExe();
    if (!exists(exe)) {
        if (!g_discOk) pickDisc();
        if (g_discOk) return startSetup(g_disc);
        MessageBoxW(g_hwnd, (g_discStatus + L"\n\nThe game is built from your own The Bouncer (USA, SLUS-20069) disc. Pick its .iso, or drop a .zip or .7z archive on Play.cmd.").c_str(), L"The Bouncer - Recompiled", MB_ICONWARNING);
        return false;
    }
    refreshDiscStatus();
    if (!g_discOk) {
        pickDisc();
        refreshDiscStatus();
        if (!g_discOk) {
            std::wstring why = g_discStatus + L"\n\nPick your own The Bouncer (USA, SLUS-20069) .iso. For a .zip or .7z archive, use Play.cmd.";
            MessageBoxW(g_hwnd, why.c_str(), L"The Bouncer - Recompiled", MB_ICONWARNING);
            return false;
        }
    }
    // Always use the disc the player picked; never silently replace it with another copy.
    std::wstring discArg = g_disc;
    std::wstring cmd = L"\"" + exe + L"\" games/bouncer/disc/SLUS_200.69 --disc \"" + discArg +
        L"\" " + (g_fullscreen ? L"--fullscreen" : L"--window") + L" --game-dir games/bouncer --memcard games/bouncer/bouncer.ps2";
    // Resolution is owned by games/bouncer/keys.ini; clear any inherited override
    // so the launcher and the in-game F1 settings stay in agreement.
    writeKeysScale(g_scale);
    writeKeysUpscaler(g_upscaler);
    writeKeysFullscreen(g_fullscreen);
    writeKeysAspect(g_wide);
    writeKeysTextures(g_sharpTex);
    SetEnvironmentVariableW(L"PS2_SCALE", nullptr);
    SetEnvironmentVariableW(L"PS2_WINDOW_TITLE", L"The Bouncer");
    backupCard();
    STARTUPINFOW si{}; si.cb = sizeof(si); PROCESS_INFORMATION pi{};
    std::wstring wd = g_base + L"\\ps2-native-recomp";
    std::vector<wchar_t> mutableCmd(cmd.begin(), cmd.end()); mutableCmd.push_back(0);
    if (!CreateProcessW(exe.c_str(), mutableCmd.data(), nullptr, nullptr, FALSE, CREATE_NEW_PROCESS_GROUP, nullptr, wd.c_str(), &si, &pi)) {
        MessageBoxW(g_hwnd, L"Could not start ps2run.exe.", L"The Bouncer - Recompiled", MB_ICONERROR); return false;
    }
    ShowWindow(g_hwnd, SW_HIDE);
    WaitForSingleObject(pi.hProcess, INFINITE);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    backupCard();
    readKeys();  // what the player changed in the game
    ShowWindow(g_hwnd, SW_SHOW); SetForegroundWindow(g_hwnd);
    return true;
}

static void layout() {
    g_playRc = { 600, 250, 964, 306 }; g_setRc = { 600, 320, 964, 376 }; g_quitRc = { 600, 390, 964, 446 };
    g_optRc[0] = { 600, 190, 964, 236 }; g_optRc[1] = { 600, 242, 964, 288 };
    g_upRc = { 600, 294, 964, 340 }; g_texRc = { 600, 346, 964, 392 };
    for (int i = 0; i < 3; ++i) g_resRc[i] = { 600 + i * 124, 426, 600 + i * 124 + 116, 466 };
    g_sPlayRc = { 600, 494, 964, 542 }; g_sBackRc = { 600, 550, 964, 598 };
}
static int hit(POINT p, bool settings) {
    if (!settings) {
        if (g_setup) return PtInRect(&g_quitRc, p) ? 2 : -1;
        if (PtInRect(&g_playRc, p)) return 0; if (PtInRect(&g_setRc, p)) return 1; if (PtInRect(&g_quitRc, p)) return 2;
    } else {
        for (int i = 0; i < 2; ++i) if (PtInRect(&g_optRc[i], p)) return 10 + i;
        if (PtInRect(&g_upRc, p)) return 17;
        if (PtInRect(&g_texRc, p)) return 18;
        for (int i = 0; i < 3; ++i) if (PtInRect(&g_resRc[i], p)) return 12 + i;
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
        if (g_setup) {
            text(g, L"Building the game from your disc", 600, 236, 17, Color(255, 226, 232, 242), FontStyleBold);
            SolidBrush back(Color(255, 26, 35, 52)), bar(Color(255, 196, 36, 48));
            g.FillRectangle(&back, 600, 270, 364, 14);
            g.FillRectangle(&bar, 600, 270, 364 * g_setupView.percent / 100, 14);
            const ULONGLONG seconds = (GetTickCount64() - g_setupStart) / 1000;
            wchar_t time[64];
            swprintf(time, 64, L"%d %%  -  %llu:%02llu", g_setupView.percent, (unsigned long long)(seconds / 60), (unsigned long long)(seconds % 60));
            text(g, g_setupView.label.c_str(), 600, 294, 14, Color(255, 190, 200, 214));
            text(g, time, 600, 316, 14, Color(255, 190, 200, 214));
            text(g, L"This is needed once and takes some minutes.", 600, 346, 12, Color(255, 120, 136, 160));
        } else {
            button(g_playRc, exists(gameExe()) ? L"PLAY" : L"BUILD THE GAME", true, 0); button(g_setRc, L"SETTINGS", false, 1);
            if (g_setupFailed) {
                text(g, L"The build failed. Details: build\\setup.log", 600, 172, 14, Color(255, 255, 130, 130), FontStyleBold);
                text(g, g_setupView.last.substr(0, 60).c_str(), 600, 196, 12, Color(255, 190, 200, 214));
                text(g, L"Press the button to try again.", 600, 216, 12, Color(255, 120, 136, 160));
            }
        }
        button(g_quitRc, L"QUIT", false, 2);
        text(g, L"Disc", 600, 482, 13, Color(255, 120, 136, 160), FontStyleBold);
        std::wstring d = g_disc; if (d.size() > 48) d = L"..." + d.substr(d.size() - 45);
        text(g, d.c_str(), 600, 500, 12, Color(255, 190, 200, 214));
        text(g, g_discStatus.c_str(), 600, 519, 12, g_discOk ? Color(255, 120, 240, 180) : Color(255, 255, 130, 130), FontStyleBold);
        text(g, L"Memory card: games\\bouncer\\bouncer.ps2", 600, 544, 12, Color(255, 120, 136, 160));
        if (!g_setup) text(g, L"Enter / click PLAY to start  -  S settings  -  Esc quit", 600, 582, 12, Color(255, 92, 108, 132));
    } else {
        text(g, L"SETTINGS", 600, 118, 26, Color(255, 232, 236, 242), FontStyleBold, L"Bahnschrift");
        text(g, L"Display", 600, 170, 13, Color(255, 196, 36, 48), FontStyleBold);
        auto row = [&](RECT rc, bool foc, const wchar_t *label, const wchar_t *value, bool active) {
            SolidBrush b((active || foc) ? Color(255, 40, 54, 78) : Color(255, 22, 30, 44)); Pen p((foc || active) ? Color(255, 120, 240, 180) : Color(255, 66, 82, 108), foc ? 2.0f : 1.2f);
            roundRect(g, Rect(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top), 5, b, p);
            text(g, label, (float)rc.left + 14, (float)rc.top + 10, 15, Color(255, 220, 226, 238));
            StringFormat sf; sf.SetAlignment(StringAlignmentFar); sf.SetLineAlignment(StringAlignmentCenter);
            FontFamily ff(L"Segoe UI"); Font f(&ff, 14, active ? FontStyleBold : FontStyleRegular, UnitPixel);
            SolidBrush tb(active ? Color(255, 120, 240, 180) : Color(255, 160, 172, 192));
            g.DrawString(value, -1, &f, RectF((float)rc.left, (float)rc.top, (float)(rc.right - rc.left - 14), (float)(rc.bottom - rc.top)), &sf, &tb);
        };
        row(g_optRc[0], g_settings && g_focus == 0, L"Fullscreen", g_fullscreen ? L"ON" : L"OFF", g_fullscreen);
        row(g_optRc[1], g_settings && g_focus == 1, L"Aspect ratio", g_wide ? L"16:9" : L"4:3", g_wide);
        row(g_upRc, g_settings && g_focus == 2, L"Output upscaler", upscalerLabel(g_upscaler), g_upscaler != 0);
        row(g_texRc, g_settings && g_focus == 3, L"Textures (next start)", g_sharpTex ? L"Sharp" : L"Original", g_sharpTex);
        text(g, L"Resolution", 600, 400, 13, Color(255, 196, 36, 48), FontStyleBold);
        for (int i = 0; i < 3; ++i) {
            RECT rc = g_resRc[i]; bool on = (g_scale == i);
            bool rf = g_settings && g_focus == 4; SolidBrush b((on || rf) ? Color(255, 40, 54, 78) : Color(255, 22, 30, 44)); Pen p((on || rf) ? Color(255, 120, 240, 180) : Color(255, 66, 82, 108), (on || rf) ? 1.8f : 1.2f);
            roundRect(g, Rect(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top), 5, b, p);
            static const wchar_t *labels[3] = { L"Auto", L"1x native", L"2x sharp" };
            centered(g, labels[i], rc, i == 0 ? 15 : 13, on ? Color(255, 120, 240, 180) : Color(255, 220, 226, 238), on ? FontStyleBold : FontStyleRegular);
        }
        text(g, L"Auto scale: 2x -> 1x to hold 60. Upscaler Auto uses spatial when enlarging.", 600, 472, 11, Color(255, 125, 140, 162));
        SolidBrush bs(Color(255, 196, 36, 48)); Pen ps(Color(255, 255, 110, 118), g_focus == 5 ? 2.4f : 1.4f);
        roundRect(g, Rect(g_sPlayRc.left, g_sPlayRc.top, 364, 48), 6, bs, ps); centered(g, L"PLAY", g_sPlayRc, 20, Color(255, 255, 255, 255), FontStyleBold);
        SolidBrush bq(g_focus == 6 ? Color(255, 40, 54, 78) : Color(255, 26, 35, 52)); Pen pback(g_focus == 6 ? Color(255, 120, 240, 180) : Color(255, 70, 86, 112), g_focus == 6 ? 2.2f : 1.4f); roundRect(g, Rect(g_sBackRc.left, g_sBackRc.top, 364, 48), 6, bq, pback);
        centered(g, L"BACK", g_sBackRc, 16, Color(255, 226, 232, 242), FontStyleBold);
        text(g, L"Enter / click PLAY to start  ·  Esc / S back", 600, 608, 12, Color(255, 92, 108, 132));
    }
}

static void adjust(int dir) {
    if (!g_settings) return;
    if (g_focus == 0) g_fullscreen = !g_fullscreen;
    else if (g_focus == 1) g_wide = !g_wide;
    else if (g_focus == 2) g_upscaler = (g_upscaler + dir + 4) % 4;
    else if (g_focus == 3) g_sharpTex = !g_sharpTex;
    else if (g_focus == 4) g_scale = (g_scale + dir + 3) % 3;
    else return;
    saveIni(); InvalidateRect(g_hwnd, nullptr, FALSE);
}
static void activate(int n) {
    if (!g_settings) {
        if (n == 0) launchGame();
        else if (n == 1) { g_settings = true; g_focus = 0; InvalidateRect(g_hwnd, nullptr, FALSE); }
        else if (n == 2) PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
        return;
    }
    if (n == 0) { g_fullscreen = !g_fullscreen; saveIni(); }
    else if (n == 1) { g_wide = !g_wide; saveIni(); }
    else if (n == 2) { g_upscaler = (g_upscaler + 1) % 4; saveIni(); }
    else if (n == 3) { g_sharpTex = !g_sharpTex; saveIni(); }
    else if (n == 4) { g_scale = (g_scale + 1) % 3; saveIni(); }
    else if (n == 5) { launchGame(); return; }
    else if (n == 6) { g_settings = false; g_focus = 0; }
    InvalidateRect(g_hwnd, nullptr, FALSE);
}
static void pad_poll() {
    if (GetForegroundWindow() != g_hwnd) return;
    // Loaded here, not linked: LLVM-MinGW links XINPUT1_3.dll, which Windows 10 and 11 do not have, and then the launcher does not start.
    static const HMODULE xinput = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    static const auto getState = xinput ? reinterpret_cast<DWORD (WINAPI *)(DWORD, XINPUT_STATE *)>(GetProcAddress(xinput, "XInputGetState")) : nullptr;
    XINPUT_STATE xs{}; if (!getState || getState(0, &xs) != ERROR_SUCCESS) return;
    WORD b = xs.Gamepad.wButtons, pressed = b & ~g_padPrev; g_padPrev = b;
    if (g_setup) pressed &= XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B;
    if (!pressed) return;
    int top = g_settings ? 6 : 2;
    if (pressed & XINPUT_GAMEPAD_DPAD_UP) { g_focus = g_focus == 0 ? top : g_focus - 1; InvalidateRect(g_hwnd, nullptr, FALSE); }
    if (pressed & XINPUT_GAMEPAD_DPAD_DOWN) { g_focus = g_focus == top ? 0 : g_focus + 1; InvalidateRect(g_hwnd, nullptr, FALSE); }
    if (pressed & XINPUT_GAMEPAD_DPAD_LEFT) adjust(-1);
    if (pressed & XINPUT_GAMEPAD_DPAD_RIGHT) adjust(1);
    if (pressed & XINPUT_GAMEPAD_A) activate(g_focus);
    if (pressed & XINPUT_GAMEPAD_B) { if (g_settings) { g_settings = false; g_focus = 0; InvalidateRect(g_hwnd, nullptr, FALSE); } else PostMessageW(g_hwnd, WM_CLOSE, 0, 0); }
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        g_hwnd = h; layout();
        g_art = exists(g_base + L"\\launcher-art.png") ? g_base + L"\\launcher-art.png" : g_base + L"\\docs\\screenshots\\title-main-menu.png";
        if (exists(g_art)) g_artBmp = new Bitmap(g_art.c_str());
        SetTimer(h, 1, 40, nullptr);
        return 0; }
    case WM_TIMER: pad_poll(); pollSetup(); return 0;
    case WM_MOUSEMOVE: { POINT p{ LOWORD(l), HIWORD(l) }; int n = hit(p, g_settings); if (n != g_hover) { g_hover = n; InvalidateRect(h, nullptr, FALSE); } return 0; }
    case WM_LBUTTONUP: {
        POINT p{ LOWORD(l), HIWORD(l) }; int n = hit(p, g_settings);
        if (!g_settings) {
            if (n == 0) launchGame(); else if (n == 1) { g_settings = true; g_focus = 0; InvalidateRect(h, nullptr, FALSE); }
            else if (n == 2) PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
        } else {
            if (n == 10) { g_fullscreen = !g_fullscreen; saveIni(); }
            else if (n == 11) { g_wide = !g_wide; saveIni(); }
            else if (n == 17) { g_upscaler = (g_upscaler + 1) % 4; saveIni(); }
            else if (n == 18) { g_sharpTex = !g_sharpTex; saveIni(); }
            else if (n >= 12 && n <= 14) { g_scale = n - 12; saveIni(); }
            else if (n == 1) { launchGame(); }
            else if (n == 2) { g_settings = false; g_focus = 0; }
            InvalidateRect(h, nullptr, FALSE);
        }
        return 0; }
    case WM_KEYDOWN: {
        int top = g_settings ? 6 : 2;
        if (g_setup && w != VK_ESCAPE && w != VK_RETURN) return 0;
        if (w == VK_ESCAPE) { if (g_settings) { g_settings = false; g_focus = 0; InvalidateRect(h, nullptr, FALSE); } else PostMessageW(g_hwnd, WM_CLOSE, 0, 0); }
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
    case WM_CLOSE: if (mayClose()) DestroyWindow(h); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

// --selftest [report.txt]: no window, no game data needed. Builds a tiny synthetic
// ISO9660 image in %TEMP%, checks the disc content validator accepts a USA
// SLUS_200.69 SYSTEM.CNF and rejects wrong serials/archives/missing files.
static bool run_selftest(const std::wstring &reportPath) {
    wchar_t tmp[MAX_PATH], iso[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    swprintf(iso, MAX_PATH, L"%lsbouncer_selftest_%lu.iso", tmp, (unsigned long)GetCurrentProcessId());
    auto be32 = [](unsigned char *p, std::uint32_t v) { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; };
    auto le32w = [](unsigned char *p, std::uint32_t v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24); };
    auto both32 = [&](unsigned char *p, std::uint32_t v) { le32w(p, v); be32(p + 4, v); };
    auto makeIso = [&](const char *bootSerial) {
        std::vector<unsigned char> img(20 * 2048, 0);
        unsigned char *pvd = &img[16 * 2048];
        pvd[0] = 1; std::memcpy(pvd + 1, "CD001", 5); pvd[6] = 1;
        unsigned char *root = pvd + 156;
        root[0] = 34; both32(root + 2, 17); both32(root + 10, 2048); root[25] = 2;
        both32(root + 28, 1); root[32] = 1; root[33] = 0;
        unsigned char *ent = &img[17 * 2048];
        const char *name = "SYSTEM.CNF;1";
        const std::uint32_t nameLen = 12, recLen = 46;
        ent[0] = (unsigned char)recLen; both32(ent + 2, 18);
        std::string cnf = std::string("BOOT2 = cdrom0:\\") + bootSerial + ";1\r\nVER = 1.00\r\nVMODE = NTSC\r\n";
        both32(ent + 10, (std::uint32_t)cnf.size()); ent[25] = 0; both32(ent + 28, 1); ent[32] = (unsigned char)nameLen;
        std::memcpy(ent + 33, name, nameLen);
        std::memcpy(&img[18 * 2048], cnf.data(), cnf.size());
        FILE *f = _wfopen(iso, L"wb");
        if (!f) return false;
        bool ok = std::fwrite(img.data(), 1, img.size(), f) == img.size();
        std::fclose(f);
        return ok;
    };
    bool ok = makeIso("SLUS_200.69");
    const std::wstring good = ok ? validateDisc(iso) : L"(could not create test image)";
    ok = ok && good.find(L"Verified:") == 0;
    ok = ok && makeIso("SLUS_999.99");
    const std::wstring wrong = ok ? validateDisc(iso) : L"(could not create test image)";
    ok = ok && wrong.find(L"Wrong disc:") == 0;
    _wremove(iso);
    ok = ok && validateDisc(L"missing.iso").find(L"not found") != std::wstring::npos;
    ok = ok && validateDisc(L"archive.zip").find(L"Play.cmd") != std::wstring::npos;
    // settings in a folder with an accent
    const std::wstring folder = std::wstring(tmp) + L"bouncer selftest \u00e9", ini = folder + L"\\keys.ini";
    CreateDirectoryW(folder.c_str(), nullptr);
    writeKeysKeyValue(ini, "scale", "2");
    const bool accent = readFile(ini).find("scale = 2") != std::string::npos;
    DeleteFileW(ini.c_str());
    RemoveDirectoryW(folder.c_str());
    ok = ok && accent;
    // the progress of a build: the last step that began, moved on by the compiler's count; the count is ignored when there is none
    const SetupView begin = readSetup("", ""), disc = readSetup("patches applied\n== [1/6] disc\r\ncopying\n", "");
    const SetupView half = readSetup("== [1/6] disc\n== [4/6] exploring\nruntime: built 63 files\n", "[1/10] a\nninja: x\n[5/10] b\n"), full = readSetup("== [6/6] builds\nDone.\n", "[3/3] c\n");
    const int from = kSetupSteps[5].from, to = kSetupSteps[5].to;
    const bool progress = begin.percent == 0 && disc.label == kSetupSteps[1].label && disc.last == L"copying" && disc.percent == kSetupSteps[1].from &&
                          half.percent == (from + to) / 2 && half.label.find(L"(5 of 10)") != std::wstring::npos && full.percent == kSetupSteps[7].from && full.last == L"Done.";
    ok = ok && progress;
    std::string out = std::string("selftest ") + (ok ? "ok" : "FAILED") + "\nverified_case: " + narrow(good) +
        "\nwrong_serial_case: " + narrow(wrong) + "\naccent_case: " + (accent ? "ok" : "FAILED") + "\nprogress_case: " + (progress ? "ok" : "FAILED") + "\n";
    std::ofstream f(std::filesystem::path(reportPath), std::ios::trunc);
    f << out;
    return ok;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmdLine, int show) {
    // Per-monitor DPI awareness v2 so the launcher is drawn at native pixels on 4K/high-DPI displays.
    if (HMODULE u = GetModuleHandleW(L"user32.dll")) {
        typedef BOOL (WINAPI *SetDpiCtxFn)(HANDLE);
        auto setCtx = reinterpret_cast<SetDpiCtxFn>(GetProcAddress(u, "SetProcessDpiAwarenessContext"));
        if (setCtx) setCtx(reinterpret_cast<HANDLE>(-4)); else SetProcessDPIAware();
    }
    g_inst = inst; g_base = exeDir();
    std::wstring setupDisc;
    if (cmdLine) {
        int argc = 0;
        PWSTR *argv = CommandLineToArgvW(cmdLine, &argc);
        if (argv) {
            for (int i = 0; i < argc; ++i) {
                if (wcscmp(argv[i], L"--selftest") == 0) {
                    std::wstring report = (i + 1 < argc) ? std::wstring(argv[i + 1]) : L"selftest.txt";
                    bool ok = run_selftest(report);
                    LocalFree(argv);
                    return ok ? 0 : 1;
                }
                if (wcscmp(argv[i], L"--setup") == 0 && i + 1 < argc) setupDisc = argv[++i];
                if (wcscmp(argv[i], L"--check-disc") == 0 && i + 2 < argc) {
                    std::wstring status = validateDisc(argv[i + 1]);
                    std::ofstream f(std::filesystem::path(argv[i + 2]), std::ios::trunc);
                    f << narrow(status) << "\n";
                    bool ok = status.rfind(L"Verified:", 0) == 0;
                    LocalFree(argv);
                    return ok ? 0 : 1;
                }
            }
            LocalFree(argv);
        }
    }
    GdiplusStartupInput si; GdiplusStartup(&g_gdiplusToken, &si, nullptr);
    loadIni();
    // One launcher per install folder (keyed by its path).
    std::uint64_t h = 1469598103934665603ull;
    for (wchar_t c : g_base) { h ^= (std::uint64_t)c; h *= 1099511628211ull; }
    wchar_t mutexName[96];
    swprintf(mutexName, 96, L"Local\\TheBouncerRecompLauncher_%016llx", (unsigned long long)h);
    HANDLE one = CreateMutexW(nullptr, TRUE, mutexName);
    if (one && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND old = FindWindowW(L"TheBouncerRecompLauncher", nullptr)) { ShowWindow(old, SW_RESTORE); SetForegroundWindow(old); }
        if (one) CloseHandle(one);
        GdiplusShutdown(g_gdiplusToken);
        return 0;
    }
    WNDCLASSW wc{}; wc.lpfnWndProc = proc; wc.hInstance = inst; wc.lpszClassName = L"TheBouncerRecompLauncher"; wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH); RegisterClassW(&wc);
    RECT r{ 0, 0, W, H }; DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&r, style, FALSE);
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"The Bouncer — Recompiled Launcher", style, (GetSystemMetrics(SM_CXSCREEN) - (r.right - r.left)) / 2,
        (GetSystemMetrics(SM_CYSCREEN) - (r.bottom - r.top)) / 2, r.right - r.left, r.bottom - r.top, nullptr, nullptr, inst, nullptr);
    ShowWindow(hwnd, show); UpdateWindow(hwnd);
    if (!setupDisc.empty()) {  // Play.cmd --setup; an archive is checked by the build
        if (!endsWithArchive(setupDisc)) { g_disc = setupDisc; refreshDiscStatus(); }
        if (g_discOk || endsWithArchive(setupDisc)) startSetup(setupDisc);
        if (g_discOk) saveIni();
    }
    MSG msg; while (GetMessageW(&msg, nullptr, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    delete g_artBmp; GdiplusShutdown(g_gdiplusToken); return 0;
}
