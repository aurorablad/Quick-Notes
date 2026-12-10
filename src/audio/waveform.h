// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "database/store.h"
#include <gtkmm.h>
#include <deque>

struct WaveStyle { const char *key, *label; };
inline const WaveStyle WAVE_STYLES[] = {
    {"bars", "Bars"},
    {"squiggle", "Squiggle line"},
    {"line", "Level outline"},
    {"dots", "Dots"},
    {"blocks", "Equaliser blocks"},
};

// Scrolling level display: the newest sound enters on the right.
// The shape comes from the loudness of the sound (not the raw sample curve).
class Waveform : public Gtk::DrawingArea {
public:
    Waveform();
    void push(double amplitude);
    void clear();
    void set_style(const std::string &key);
    void set_colors(const std::string &background, const std::string &foreground);
    void use_group(const Group &g);          // colours from the sticky colour, style from the window

protected:
    bool on_draw(const Cairo::RefPtr<Cairo::Context> &cr) override;

private:
    struct Sample { double level, signed_level; };
    std::deque<Sample> bars_;
    unsigned long count_ = 0;
    std::string style_ = "bars";
    Gdk::RGBA bg_{"#031403"}, fg_{"#44ff66"};
};
