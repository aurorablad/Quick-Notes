// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <glibmm.h>
#include <gst/gst.h>
#include <sigc++/sigc++.h>
#include <cstdint>
#include <chrono>
#include <string>

inline std::string format_time(int64_t ms) {
    if (ms <= 0) return "0:00";
    int64_t s = ms / 1000;
    char buf[32];
    std::snprintf(buf, sizeof buf, "%lld:%02lld", (long long)(s / 60), (long long)(s % 60));
    return buf;
}

// Records the microphone to an Ogg Vorbis file. The audio is written to "<path>.part" and renamed
// to <path> when recording stops, so a crash leaves a recoverable .part file, never a broken file.
// The microphone is opened only inside start() and released when the recording ends.
class Recorder {
public:
    Recorder() = default;
    ~Recorder();
    sigc::signal<void, double> signal_level;                   // 0..1 peak, about 20 times a second
    sigc::signal<void, std::string> signal_error;              // text fit to show the user
    sigc::signal<void, std::string, int64_t> signal_finished;  // final path, recorded milliseconds

    bool start(const std::string &final_path);
    void toggle_pause();
    void stop();
    bool active() const { return pipe_ != nullptr; }
    bool paused() const { return paused_; }
    int64_t elapsed_ms() const {
        return banked_ms_ + (running_ ? ms_since(since_) : 0);
    }

private:
    GstElement *pipe_ = nullptr;
    guint watch_ = 0;
    bool paused_ = false;
    std::string final_, part_;
    using Clock = std::chrono::steady_clock;
    static int64_t ms_since(Clock::time_point t) {
        return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t).count();
    }
    Clock::time_point since_;
    int64_t banked_ms_ = 0;
    bool running_ = false;
    void clock_start() { since_ = Clock::now(); running_ = true; }
    void clock_stop() { if (running_) banked_ms_ += ms_since(since_); running_ = false; }
    sigc::connection force_;
    void teardown();
    void finish(bool ok, const std::string &error);
    static gboolean on_bus(GstBus *, GstMessage *msg, gpointer self);
};

class Player {
public:
    Player() = default;
    ~Player();
    sigc::signal<void, double> signal_level;
    sigc::signal<void, int64_t, int64_t> signal_position;  // position and duration in ms (duration 0 = unknown)
    sigc::signal<void> signal_finished;
    sigc::signal<void, std::string> signal_error;

    void load(const std::string &path) { stop(); path_ = path; }
    bool play();                 // starts or resumes
    void pause();
    void stop();
    void seek(int64_t ms);
    void set_volume(double v) { volume_ = v; if (pipe_) g_object_set(pipe_, "volume", v, nullptr); }
    bool playing() const { return pipe_ && !paused_; }
    bool active() const { return pipe_ != nullptr; }

private:
    GstElement *pipe_ = nullptr;
    guint watch_ = 0;
    bool paused_ = false;
    double volume_ = 0.8;
    std::string path_;
    sigc::connection tick_;
    void teardown();
    void poll();
    static gboolean on_bus(GstBus *, GstMessage *msg, gpointer self);
};
