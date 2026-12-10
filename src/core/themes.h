// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>

struct Theme { const char *key, *label, *paper, *ink, *bar, *bar_ink; };

inline const Theme THEMES[] = {
    {"yellow", "Classic Yellow", "#fff59d", "#101010", "#000080", "#ffffff"},
    {"pink", "Pink", "#ff8ae2", "#14083c", "#000080", "#ffffff"},
    {"purple", "Purple", "#cfa0ff", "#14083c", "#14146e", "#ffffff"},
    {"green", "Retro Term Green", "#041204", "#33ff55", "#06200a", "#6dff85"},
    {"amber", "Retro Term Amber", "#140d02", "#ffc21a", "#241802", "#ffd35c"},
    {"blue", "Retro Term Blue", "#020d1a", "#35e0ff", "#04182e", "#8ceeff"},
    {"purpleterm", "Retro Term Purple", "#0c0314", "#c070ff", "#1a0630", "#d9a0ff"},
};

inline const Theme &theme_for(const std::string &key) {
    for (const Theme &t : THEMES)
        if (key == t.key) return t;
    return THEMES[0];
}
