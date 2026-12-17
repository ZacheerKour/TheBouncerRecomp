// The Auto render scale: falls when frames are late, comes back when the card is free again, and stops trying on a slow card.
#include <cstdio>

#include "auto_scale.hpp"

constexpr double kPeriod = 1001.0 / 60.0;
int failed = 0;

void expect(const char *what, int got, int want) {
    if (got == want) return;
    ++failed;
    std::printf("FAIL %s: got %d, expected %d\n", what, got, want);
}

// Runs frames that take ms1 at 1x and ms2 at 2x, and counts the changes.
int run(AutoScale &a, int &scale, int frames, double ms1, double ms2) {
    int changes = 0;
    for (int i = 0; i < frames; ++i) {
        const int next = a.frame(scale > 1 ? ms2 : ms1, kPeriod, scale);
        changes += next != scale;
        scale = next;
    }
    return changes;
}

int main() {
    AutoScale a;
    int scale = 2;
    expect("60 fps at 2x stays", run(a, scale, 6000, 16.7, 16.7), 0);
    a.frame(200, kPeriod, scale), a.frame(900, kPeriod, scale);
    expect("hitches do not change it", run(a, scale, 600, 16.7, 16.7), 0);
    run(a, scale, 60, 16.7, 23);
    expect("a busy card: down to 1x", scale, 1);
    run(a, scale, 1700, 16.7, 16.7);
    expect("not back at once", scale, 1);
    run(a, scale, 200, 16.7, 16.7);
    expect("back to 2x after 30 s", scale, 2);
    expect("and stays there", run(a, scale, 36000, 16.7, 16.7), 0);

    AutoScale slow;
    scale = 2;
    expect("a slow card: down once and three tries", run(slow, scale, 216000, 16.7, 25), 7);
    expect("then 1x", scale, 1);

    AutoScale slower;
    scale = 2;
    expect("late at 1x too: no tries", run(slower, scale, 36000, 20, 25), 1);

    AutoScale fixed;
    scale = 4;
    expect("a fast card keeps what it has", run(fixed, scale, 6000, 16.7, 16.7), 0);
    if (!failed) std::printf("auto scale: ok\n");
    return failed != 0;
}
