// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <vector>

struct Rect { int x = 0, y = 0, w = 0, h = 0; };

// Keep a window reachable: its title bar must overlap some monitor by 60x20 px,
// otherwise it is moved onto the first monitor.
inline Rect keep_reachable(Rect r, const std::vector<Rect> &monitors) {
    for (const Rect &m : monitors) {
        bool wide = r.x + r.w >= m.x + 60 && r.x <= m.x + m.w - 60;
        bool tall = r.y >= m.y - 4 && r.y <= m.y + m.h - 20;
        if (wide && tall) return r;
    }
    if (!monitors.empty()) {
        r.x = monitors[0].x + 40;
        r.y = monitors[0].y + 40;
    }
    return r;
}
