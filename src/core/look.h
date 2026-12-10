// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "core/themes.h"
#include "database/store.h"
#include <cstdio>
#include <cstdlib>

// The colours a note window really uses: its theme, unless custom colours were chosen.
struct Colors { std::string paper, ink; };

inline bool parse_hex(const std::string &s, int &r, int &g, int &b) {
    return s.size() == 7 && s[0] == '#' && std::sscanf(s.c_str() + 1, "%2x%2x%2x", &r, &g, &b) == 3;
}

inline std::string hex_of(int r, int g, int b) {
    char buf[8];
    std::snprintf(buf, sizeof buf, "#%02x%02x%02x", r & 255, g & 255, b & 255);
    return buf;
}

inline Colors colors_for(const Group &g) {
    const Theme &t = theme_for(g.theme);
    Colors c{t.paper, t.ink};
    int r, gr, b;
    if (parse_hex(g.paper, r, gr, b)) {
        c.paper = g.paper;
        // readable text on a custom paper: dark on light, light on dark
        c.ink = (0.299 * r + 0.587 * gr + 0.114 * b) > 140 ? "#101010" : "#f2f2f2";
    }
    if (parse_hex(g.ink, r, gr, b)) c.ink = g.ink;
    return c;
}
