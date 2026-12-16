// The game's text code (docs/OPTIONS_MENU_RE.md section 2): two bytes a character, 0xA0 + row and 0xA0 + column of the font picture.
#pragma once

#include <cstring>

namespace pcs {

// Characters below are in the order of the font's columns; '\0'-like gaps are marked with \x7f. \x01 to \x04 are the left, right,
// up and down triangles. Returns false for a character the font does not have.
inline bool glyph(char ch, int &row, int &column) {
    static const char *const kRows[] = {
        " 0123456789!#%&?",
        "\"'()*+,-./:;<=>@[]_|~",
        "\x7f\x7f\x7f\x7f\x03\x04\x01\x02",
        "ABCDEFGHIJKLMNOPQRSTU",
        "VW\x7fXYZ",
        "abcdefghijklmnopqrstu",
        "vw\x7fxyz",
    };
    if (ch == '\0' || ch == '\x7f') return false;
    for (row = 0; row < 7; ++row)
        if (const char *at = std::strchr(kRows[row], ch)) {
            column = static_cast<int>(at - kRows[row]);
            return true;
        }
    return false;
}

}  // namespace pcs
