// Native 16:9: the game's own projection is widened, and what it draws flat (the fight HUD, menus, text) keeps its shape. docs/WIDESCREEN.md
#include "wide.hpp"

#include "port_settings.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <bit>

using namespace ps2;

namespace {

constexpr std::uint32_t kSetProjection = 0x110FE8, kHorizontalScale = 0x3923BC;
constexpr std::uint32_t kStage = 0x1DD310;                           // runs in every frame with a stage loaded
constexpr std::uint32_t kHudBegins = 0x2D6880, kHudEnds = 0x2D6888;  // the call that draws the HUD of every kind of fight
constexpr std::int32_t kMiddle = 320 * 16, kRight = 640 * 16;        // the game's screen, in the GS's 1/16 pixels
constexpr std::int32_t kLeftHud = 284 * 16;                          // the HUD's left side ends at 278, its right side begins at 362, the timer is between

bool g_hud = false;
std::uint64_t g_stage_at = ~0ull, g_flat_at = ~0ull, g_movie_at = ~0ull;  // the last frame with each

bool lately(std::uint64_t at) { return at <= frames_run() && frames_run() - at < 5; }

// Where a flat x goes in a picture that is a third wider: the HUD's sides stay at the edges, the rest is in the middle, and what begins or
// ends at an edge of the screen still does.
std::int32_t squeezed(std::int32_t x) {
    if (g_hud && x < kLeftHud) return x * 3 / 4;
    if (g_hud && x > kRight - kLeftHud) return kRight - (kRight - x) * 3 / 4;
    return x <= 0 || x >= kRight ? x : kMiddle + (x - kMiddle) * 3 / 4;
}
static_assert(port_settings::kWideSqueeze == 0.75f);

}  // namespace

void wide::flat_screen() { g_flat_at = frames_run(); }
void wide::movie() { g_movie_at = frames_run(), port_settings::wide_scene(false); }

bool wide::probe(Cpu &c, std::uint32_t pc) {
    switch (pc) {
    case kStage: g_stage_at = frames_run(); return true;
    case kHudBegins: g_hud = true; return true;
    case kHudEnds: g_hud = false; return true;
    case kSetProjection: {
        // the game does this for flat screens too, and keeps the stage behind some of them
        const bool flat = lately(g_flat_at) || lately(g_movie_at);
        const bool on = port_settings::get(port_settings::kAspect) == 1 && lately(g_stage_at) && !flat;
        st32(kHorizontalScale, std::bit_cast<std::uint32_t>(on ? port_settings::kWideSqueeze : 1.0f));
        if (on || flat) port_settings::wide_scene(on);
        return true;
    }
    }
    const std::uint32_t instruction = ld32(pc);
    if ((instruction & 0xFFFF) != 0x6C00) return false;  // addiu r, r, 0x6C00: r is x on the screen and becomes a coordinate of the GS
    if (auto &r = c.r[instruction >> 16 & 31]; port_settings::wide()) r.sd[0] = squeezed(static_cast<std::int32_t>(r.w[0]));
    return true;
}
