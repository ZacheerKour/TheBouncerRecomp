// Native 16:9 for The Bouncer: docs/WIDESCREEN.md
#pragma once
#include "ps2/generated.hpp"

#include <cstdint>

namespace wide {
// The probes of wide.cpp. True when this was one of them.
bool probe(ps2::Cpu &c, std::uint32_t pc);
void flat_screen();  // once in every frame of a menu that fills the screen
void movie();        // with every picture of a movie
}  // namespace wide
