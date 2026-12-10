// SPDX-License-Identifier: GPL-3.0-or-later
#include "audio/waveform.h"
#include "core/look.h"
#include <algorithm>
#include <cmath>

Waveform::Waveform() { set_size_request(220, 60); }

void Waveform::push(double a) {
    a = std::max(0.0, std::min(1.0, a));
    ++count_;
    bars_.push_back({a, a * std::sin(double(count_) * 0.62)});
    if (bars_.size() > 300) bars_.pop_front();
    queue_draw();
}

void Waveform::clear() {
    bars_.clear();
    queue_draw();
}

void Waveform::set_style(const std::string &key) {
    style_ = key;
    queue_draw();
}

void Waveform::set_colors(const std::string &background, const std::string &foreground) {
    bg_ = Gdk::RGBA(background);
    fg_ = Gdk::RGBA(foreground);
    queue_draw();
}

void Waveform::use_group(const Group &g) {
    Colors c = colors_for(g);
    set_colors(c.paper, c.ink);
    set_style(g.wave);
}

bool Waveform::on_draw(const Cairo::RefPtr<Cairo::Context> &cr) {
    const double w = get_allocated_width(), h = get_allocated_height(), mid = h / 2;
    cr->set_source_rgba(bg_.get_red(), bg_.get_green(), bg_.get_blue(), 1);
    cr->paint();
    auto fg = [&](double alpha) { cr->set_source_rgba(fg_.get_red(), fg_.get_green(), fg_.get_blue(), alpha); };
    fg(0.35);
    cr->set_line_width(1);
    cr->move_to(0, std::floor(mid) + 0.5);
    cr->line_to(w, std::floor(mid) + 0.5);
    cr->stroke();
    if (bars_.empty()) return true;
    fg(1);
    auto lift = [&](double v) { return std::sqrt(v) * (mid - 3); };   // sqrt makes quiet speech visible

    if (style_ == "squiggle") {
        const double step = 3;
        cr->set_line_width(2);
        cr->set_line_join(Cairo::LINE_JOIN_ROUND);
        double x = w, px = 0, py = mid;
        bool first = true;
        for (auto it = bars_.rbegin(); it != bars_.rend() && x > -step; ++it, x -= step) {
            double y = mid - (it->signed_level < 0 ? -1 : 1) * lift(std::fabs(it->signed_level));
            if (first) cr->move_to(x, y);
            else cr->curve_to(px + (x - px) / 2, py, px + (x - px) / 2, y, x, y);   // smooth joins
            px = x; py = y; first = false;
        }
        cr->stroke();
    } else if (style_ == "line") {
        const double step = 3;
        std::vector<std::pair<double, double>> pts;
        double x = w;
        for (auto it = bars_.rbegin(); it != bars_.rend() && x > -step; ++it, x -= step)
            pts.push_back({x, lift(it->level)});
        if (pts.size() > 1) {
            cr->move_to(pts[0].first, mid - pts[0].second);
            for (auto &p : pts) cr->line_to(p.first, mid - p.second);
            for (auto it = pts.rbegin(); it != pts.rend(); ++it) cr->line_to(it->first, mid + it->second);
            cr->close_path();
            fg(0.3);
            cr->fill_preserve();
            fg(1);
            cr->set_line_width(1.5);
            cr->stroke();
        }
    } else if (style_ == "dots") {
        const double step = 6;
        double x = w - step;
        for (auto it = bars_.rbegin(); it != bars_.rend() && x > -step; ++it, x -= step) {
            int n = std::max(0, int(lift(it->level) / 5));
            for (int k = 0; k <= n; ++k) {
                for (int side : {-1, 1}) {
                    if (k == 0 && side == 1) continue;
                    cr->arc(x + 2, mid + side * k * 5, 1.7, 0, 2 * M_PI);
                    cr->fill();
                }
            }
        }
    } else if (style_ == "blocks") {
        const double step = 8;
        double x = w - step;
        for (auto it = bars_.rbegin(); it != bars_.rend() && x > -step; ++it, x -= step) {
            int n = std::max(1, int(std::sqrt(it->level) * (h - 4) / 6));
            for (int k = 0; k < n; ++k) {
                fg(k >= n - 1 && n > 3 ? 1.0 : 0.75);
                cr->rectangle(x, h - 3 - (k + 1) * 6 + 1, 6, 4);
                cr->fill();
            }
        }
    } else {                                       // bars
        const double step = 4;
        double x = w - step;
        for (auto it = bars_.rbegin(); it != bars_.rend() && x > -step; ++it, x -= step) {
            double half = std::max(1.0, lift(it->level));
            cr->rectangle(x, mid - half, 3, half * 2);
            cr->fill();
        }
    }
    return true;
}
