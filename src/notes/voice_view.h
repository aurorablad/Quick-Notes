// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/app.h"
#include "audio/audio.h"
#include "audio/waveform.h"

// The content of a voice note: a waveform with record and playback controls.
// A voice note keeps its recordings attached to the note; the newest one is played.
class VoiceView : public Gtk::Box {
public:
    VoiceView(App &app, int64_t note_id);
    void set_group(const Group &g);      // colours and waveform style
    void toggle_record();
    void toggle_play();
    void stop();
    bool recording() const { return rec_.active(); }
    bool busy() const { return rec_.active(); }      // playback is simply stopped when needed

private:
    App &app_;
    int64_t note_;
    Recorder rec_;
    Player player_;
    Recording shown_;
    int64_t loaded_ = 0;
    Waveform wave_;
    Gtk::Label status_, time_;
    Gtk::Scale seek_{Gtk::ORIENTATION_HORIZONTAL};
    Gtk::Box row_{Gtk::ORIENTATION_HORIZONTAL, 4};
    Gtk::Button record_{"Rec"}, pause_{"Pause"}, stop_{"Stop"}, play_{"Play"};
    sigc::connection tick_;
    bool seeking_ = false;
    void refresh_state();
    void saved(const std::string &path, int64_t ms);
    void set_time(int64_t pos, int64_t dur);
    bool load_latest();
};
