// SPDX-License-Identifier: GPL-3.0-or-later
#include "notes/voice_view.h"

VoiceView::VoiceView(App &app, int64_t note_id) : Gtk::Box(Gtk::ORIENTATION_VERTICAL, 4), app_(app), note_(note_id) {
    get_style_context()->add_class("voiceview");
    set_border_width(6);
    status_.set_xalign(0);
    time_.set_xalign(0);
    wave_.set_vexpand(true);
    seek_.set_draw_value(false);
    seek_.set_range(0, 1);
    row_.pack_start(record_, Gtk::PACK_SHRINK);
    row_.pack_start(pause_, Gtk::PACK_SHRINK);
    row_.pack_start(stop_, Gtk::PACK_SHRINK);
    row_.pack_end(play_, Gtk::PACK_SHRINK);
    pack_start(status_, Gtk::PACK_SHRINK);
    pack_start(wave_, Gtk::PACK_EXPAND_WIDGET);
    pack_start(seek_, Gtk::PACK_SHRINK);
    pack_start(time_, Gtk::PACK_SHRINK);
    pack_start(row_, Gtk::PACK_SHRINK);
    for (Gtk::Button *b : {&record_, &pause_, &stop_, &play_}) b->set_can_focus(false);   // keys stay with the window

    record_.signal_clicked().connect([this] { toggle_record(); });
    pause_.signal_clicked().connect([this] { rec_.toggle_pause(); refresh_state(); });
    stop_.signal_clicked().connect([this] { stop(); });
    play_.signal_clicked().connect([this] { toggle_play(); });
    seek_.signal_change_value().connect([this](Gtk::ScrollType, double v) {
        if (loaded_) player_.seek(int64_t(v));
        return false;
    });
    rec_.signal_level.connect([this](double v) { wave_.push(v); });
    rec_.signal_finished.connect(sigc::mem_fun(*this, &VoiceView::saved));
    rec_.signal_error.connect([this](std::string text) {
        tick_.disconnect();
        refresh_state();
        Gtk::Window *top = dynamic_cast<Gtk::Window *>(get_toplevel());
        if (top) {
            Gtk::MessageDialog d(*top, text, false, Gtk::MESSAGE_ERROR);
            d.run();
        }
    });
    player_.signal_level.connect([this](double v) { wave_.push(v); });
    player_.signal_position.connect([this](int64_t pos, int64_t dur) {
        if (dur > 0 && shown_.id && shown_.duration_ms == 0) {
            shown_.duration_ms = dur;
            app_.guard([&] { app_.store.set_recording_duration(shown_.id, dur); });
        }
        set_time(pos, dur > 0 ? dur : shown_.duration_ms);
    });
    player_.signal_finished.connect([this] {
        wave_.clear();
        refresh_state();
        set_time(0, shown_.duration_ms);
    });
    player_.signal_error.connect([this](std::string) { refresh_state(); });
    show_all();
    load_latest();
    refresh_state();
    set_time(0, shown_.duration_ms);
}

void VoiceView::set_group(const Group &g) { wave_.use_group(g); }

bool VoiceView::load_latest() {
    auto mine = app_.store.recordings_for_note(note_);
    if (mine.empty()) {
        shown_ = Recording();
        return false;
    }
    shown_ = mine.back();
    return true;
}

void VoiceView::set_time(int64_t pos, int64_t dur) {
    if (dur > 0) seek_.set_range(0, double(dur));
    seek_.set_value(double(pos));
    time_.set_text(format_time(pos) + " / " + (dur > 0 ? format_time(dur) : "--:--"));
}

void VoiceView::refresh_state() {
    bool rec = rec_.active(), play = player_.playing();
    record_.set_sensitive(!rec && !play);
    pause_.set_sensitive(rec);
    pause_.set_label(rec_.paused() ? "Resume" : "Pause");
    stop_.set_sensitive(rec || player_.active());
    play_.set_sensitive(!rec && shown_.id);
    play_.set_label(play ? "Pause" : "Play");
    seek_.set_sensitive(!rec && shown_.id);
    if (rec) status_.set_text(rec_.paused() ? "PAUSED" : "● RECORDING");
    else if (play) status_.set_text("Playing");
    else status_.set_text(shown_.id ? shown_.title : "Voice note - press Rec");
}

void VoiceView::toggle_record() {
    if (rec_.active()) {
        stop();
        return;
    }
    player_.stop();
    wave_.clear();
    if (!rec_.start(app_.new_recording_path())) return;
    tick_ = Glib::signal_timeout().connect([this] {
        if (!rec_.active()) return false;
        time_.set_text("Time: " + format_time(rec_.elapsed_ms()));
        return true;
    }, 200);
    refresh_state();
}

void VoiceView::toggle_play() {
    if (rec_.active() || !shown_.id) return;
    if (player_.playing()) {
        player_.pause();
    } else {
        if (loaded_ != shown_.id || !player_.active()) {
            player_.load(Glib::build_filename(app_.recordings_dir(), shown_.file));
            loaded_ = shown_.id;
            wave_.clear();
        }
        player_.play();
    }
    refresh_state();
}

void VoiceView::stop() {
    if (rec_.active()) {
        rec_.stop();                    // the result arrives in saved()
        return;
    }
    player_.stop();
    wave_.clear();
    loaded_ = 0;
    set_time(0, shown_.duration_ms);
    refresh_state();
}

void VoiceView::saved(const std::string &path, int64_t ms) {
    tick_.disconnect();
    std::string title = "Voice note " + Glib::DateTime::create_now_local().format("%F %H:%M");
    app_.guard([&] {
        int64_t id = app_.store.add_recording(title, Glib::path_get_basename(path), ms);
        app_.store.attach(note_, id);
    });
    load_latest();
    loaded_ = 0;
    wave_.clear();
    set_time(0, shown_.duration_ms);
    refresh_state();
    app_.recordings_changed();
}
