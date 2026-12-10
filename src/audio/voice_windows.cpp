// SPDX-License-Identifier: GPL-3.0-or-later
#include "audio/voice_windows.h"
#include <algorithm>
#include <cmath>
#include <glib/gstdio.h>

namespace {
const char *STYLE =
    "window.voice, window.voice box { background: #031403; }"
    "window.voice label { color: #44ff66; font-family: Monospace; }"
    "window.voice label.status { font-size: 14pt; font-weight: bold; }"
    "window.voice label.error { color: #ff5050; }"
    "window.voice button { background: #0b2a0b; color: #44ff66; border: 2px outset #2f9a3f; border-radius: 0;"
    " font-family: Monospace; box-shadow: none; padding: 4px 8px; }"
    "window.voice button:disabled { color: #1d5a28; }"
    "window.voice levelbar block.filled { background: #44ff66; }"
    "window.voice levelbar block.empty { background: #0b2a0b; }"
    "window.voice scale trough { background: #0b2a0b; min-height: 8px; }"
    "window.voice scale highlight { background: #44ff66; }"
    "window.voice scale slider { background: #c0c0c0; border-radius: 0; min-width: 10px; min-height: 16px; }"
    "window.voice treeview { background: #031403; color: #44ff66; font-family: Monospace; }"
    "window.voice treeview:selected { background: #44ff66; color: #031403; }"
    "window.voice treeview header button { background: #0b2a0b; color: #44ff66; }";

void style(Gtk::Window &w) {
    static Glib::RefPtr<Gtk::CssProvider> css;
    if (!css) {
        css = Gtk::CssProvider::create();
        css->load_from_data(STYLE);
        Gtk::StyleContext::add_provider_for_screen(Gdk::Screen::get_default(), css,
                                                   GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    }
    w.get_style_context()->add_class("voice");
    w.set_border_width(10);
}

// Waveform colours follow the sticky colour of the note the sound belongs to.
void look_for(Waveform &w, App &app, int64_t note_id) {
    w.set_colors("#031403", "#44ff66");
    w.set_style("bars");
    if (!note_id) return;
    try {
        w.use_group(app.store.group(app.store.note(note_id).group_id));
    } catch (const std::exception &) {
    }
}

void error_box(Gtk::Window &parent, const std::string &text) {
    Gtk::MessageDialog d(parent, text, false, Gtk::MESSAGE_ERROR);
    d.run();
}
}  // namespace

// ---------------------------------------------------------------- Recorder window

RecorderWindow::RecorderWindow(App &app) : app_(app) {
    set_title("Quick Notes - Voice Recorder");
    set_default_size(420, -1);
    style(*this);
    status_.get_style_context()->add_class("status");
    status_.set_xalign(0);
    time_.set_xalign(0);
    hint_.set_xalign(0);
    hint_.set_text("Space: record / stop and save    P: pause    Esc: close");
    mic_.set_min_value(0);
    mic_.set_max_value(1);
    mic_.set_size_request(-1, 10);
    row_.pack_start(record_, Gtk::PACK_SHRINK);
    row_.pack_start(pause_, Gtk::PACK_SHRINK);
    row_.pack_start(stop_, Gtk::PACK_SHRINK);
    box_.pack_start(status_, Gtk::PACK_SHRINK);
    box_.pack_start(wave_, Gtk::PACK_SHRINK);
    box_.pack_start(time_, Gtk::PACK_SHRINK);
    box_.pack_start(mic_, Gtk::PACK_SHRINK);
    box_.pack_start(row_, Gtk::PACK_SHRINK);
    box_.pack_start(hint_, Gtk::PACK_SHRINK);
    Gtk::Window::add(box_);
    box_.show_all();
    record_.signal_clicked().connect([this] { start(); });
    pause_.signal_clicked().connect([this] { rec_.toggle_pause(); update_ui(); });
    stop_.signal_clicked().connect([this] { rec_.stop(); });
    rec_.signal_level.connect([this](double v) { wave_.push(v); mic_.set_value(v); });
    rec_.signal_finished.connect(sigc::mem_fun(*this, &RecorderWindow::saved));
    rec_.signal_error.connect([this](std::string text) {
        tick_.disconnect();
        update_ui();
        status_.set_text("Recording stopped by an error");
        error_box(*this, text);
    });
    update_ui();
}

void RecorderWindow::open(int64_t note_id) {
    if (rec_.active()) {
        present();
        return;
    }
    note_ = note_id;
    look_for(wave_, app_, note_id);
    wave_.clear();
    mic_.set_value(0);
    time_.set_text("Time: 0:00");
    status_.set_text(note_ ? "Ready - this will be attached to the open note" : "Ready");
    status_.get_style_context()->remove_class("error");
    update_ui();
    present();
}

void RecorderWindow::start() {
    std::string path = app_.new_recording_path();
    wave_.clear();
    if (!rec_.start(path)) return;
    tick_ = Glib::signal_timeout().connect([this] { update_ui(); return true; }, 200);
    update_ui();
}

void RecorderWindow::update_ui() {
    bool on = rec_.active();
    record_.set_sensitive(!on);
    pause_.set_sensitive(on);
    pause_.set_label(rec_.paused() ? "Resume (P)" : "Pause (P)");
    stop_.set_sensitive(on);
    if (on) {
        status_.set_text(rec_.paused() ? "PAUSED" : "● RECORDING...");
        time_.set_text("Time: " + format_time(rec_.elapsed_ms()));
    }
}

void RecorderWindow::saved(const std::string &path, int64_t ms) {
    tick_.disconnect();
    std::string title = "Voice note " + Glib::DateTime::create_now_local().format("%F %H:%M");
    int64_t id = 0;
    bool ok = app_.guard([&] {
        id = app_.store.add_recording(title, Glib::path_get_basename(path), ms);
        if (note_) app_.store.attach(note_, id);
    });
    mic_.set_value(0);
    update_ui();
    time_.set_text("Time: " + format_time(ms));
    status_.set_text(ok ? "Saved: " + title : "Saved to disk but not listed - see message");
    app_.recordings_changed();
}

bool RecorderWindow::on_delete_event(GdkEventAny *) {
    if (rec_.active()) rec_.stop();      // never throw a recording away: it saves, then the window closes
    hide();
    return true;
}

bool RecorderWindow::on_key_press_event(GdkEventKey *e) {
    if (e->keyval == GDK_KEY_space) {
        if (rec_.active()) rec_.stop(); else start();
        return true;
    }
    if (e->keyval == GDK_KEY_p || e->keyval == GDK_KEY_P) { rec_.toggle_pause(); update_ui(); return true; }
    if (e->keyval == GDK_KEY_Escape) { on_delete_event(nullptr); return true; }
    return Gtk::Window::on_key_press_event(e);
}

// ---------------------------------------------------------------- Player window

PlayerWindow::PlayerWindow(App &app) : app_(app) {
    set_title("Quick Notes - Voice Playback");
    set_default_size(420, -1);
    style(*this);
    name_.set_xalign(0);
    time_.set_xalign(0);
    seek_.set_draw_value(false);
    seek_.set_range(0, 1);
    volume_.set_draw_value(false);
    volume_.set_range(0, 100);
    volume_.set_value(80);
    volume_.set_size_request(110, -1);
    row_.pack_start(toggle_, Gtk::PACK_SHRINK);
    row_.pack_start(stop_, Gtk::PACK_SHRINK);
    row_.pack_end(volume_, Gtk::PACK_SHRINK);
    row_.pack_end(*Gtk::manage(new Gtk::Label("Volume")), Gtk::PACK_SHRINK);
    box_.pack_start(name_, Gtk::PACK_SHRINK);
    box_.pack_start(wave_, Gtk::PACK_SHRINK);
    box_.pack_start(seek_, Gtk::PACK_SHRINK);
    box_.pack_start(time_, Gtk::PACK_SHRINK);
    box_.pack_start(row_, Gtk::PACK_SHRINK);
    Gtk::Window::add(box_);
    box_.show_all();
    toggle_.signal_clicked().connect([this] { toggle(); });
    stop_.signal_clicked().connect([this] {
        player_.stop();
        wave_.clear();
        toggle_.set_label("Play");
        seek_.set_value(0);
        set_time(0, rec_.duration_ms);
    });
    volume_.signal_value_changed().connect([this] { player_.set_volume(volume_.get_value() / 100.0); });
    seek_.signal_change_value().connect([this](Gtk::ScrollType, double v) {
        player_.seek(int64_t(v));
        return false;
    });
    player_.set_volume(0.8);
    player_.signal_level.connect([this](double v) { wave_.push(v); });
    player_.signal_position.connect([this](int64_t pos, int64_t dur) {
        if (dur > 0 && rec_.id && rec_.duration_ms == 0) {   // learn the length of recovered files
            rec_.duration_ms = dur;
            app_.guard([&] { app_.store.set_recording_duration(rec_.id, dur); });
            app_.recordings_changed();
        }
        set_time(pos, dur > 0 ? dur : rec_.duration_ms);
    });
    player_.signal_finished.connect([this] {
        toggle_.set_label("Play");
        wave_.clear();
        seek_.set_value(0);
        set_time(0, rec_.duration_ms);
    });
    player_.signal_error.connect([this](std::string text) {
        toggle_.set_label("Play");
        error_box(*this, text);
    });
}

void PlayerWindow::set_time(int64_t pos, int64_t dur) {
    if (dur > 0) seek_.set_range(0, double(dur));
    if (pos >= 0) seek_.set_value(double(pos));
    time_.set_text(format_time(pos) + " / " + (dur > 0 ? format_time(dur) : "--:--"));
}

void PlayerWindow::open(const Recording &r, int64_t note_id) {
    player_.stop();
    look_for(wave_, app_, note_id);
    wave_.clear();
    rec_ = r;
    name_.set_text(r.title);
    set_title("Quick Notes - " + r.title);
    player_.load(Glib::build_filename(app_.recordings_dir(), r.file));
    seek_.set_value(0);
    set_time(0, r.duration_ms);
    present();
    toggle();
}

void PlayerWindow::toggle() {
    if (player_.playing()) {
        player_.pause();
        toggle_.set_label("Play");
    } else if (player_.play()) {
        toggle_.set_label("Pause");
    }
}

void PlayerWindow::stop_if(int64_t id) {
    if (rec_.id == id) player_.stop();
}

bool PlayerWindow::on_delete_event(GdkEventAny *) {
    player_.stop();
    hide();
    return true;
}

bool PlayerWindow::on_key_press_event(GdkEventKey *e) {
    if (e->keyval == GDK_KEY_space) { toggle(); return true; }
    if (e->keyval == GDK_KEY_s || e->keyval == GDK_KEY_S) { stop_.clicked(); return true; }
    if (e->keyval == GDK_KEY_Escape) { on_delete_event(nullptr); return true; }
    return Gtk::Window::on_key_press_event(e);
}

// ---------------------------------------------------------------- Recordings window

RecordingsWindow::RecordingsWindow(App &app) : app_(app) {
    set_title("Quick Notes - Recordings");
    set_default_size(520, 340);
    style(*this);
    model_ = Gtk::ListStore::create(cols_);
    view_.set_model(model_);
    view_.append_column("Name", cols_.title);
    view_.append_column("Length", cols_.length);
    view_.append_column("Recorded", cols_.created);
    view_.get_column(0)->set_expand(true);
    scroll_.add(view_);
    auto button = [this](const char *label, std::function<void()> act) {
        auto *b = Gtk::manage(new Gtk::Button(label));
        b->signal_clicked().connect([act] { act(); });
        buttons_.pack_start(*b, Gtk::PACK_SHRINK);
    };
    auto play = [this] {
        if (int64_t id = selected()) app_.play_recording(id);
    };
    button("New recording", [this] { app_.record(0); });
    button("Play", play);
    button("Rename", [this] {
        int64_t id = selected();
        if (!id) return;
        Recording r = app_.store.recording(id);
        Gtk::Dialog d("Rename recording", *this, true);
        Gtk::Entry entry;
        entry.set_text(r.title);
        entry.set_activates_default(true);
        d.get_content_area()->pack_start(entry, Gtk::PACK_SHRINK, 8);
        d.add_button("Cancel", Gtk::RESPONSE_CANCEL);
        d.add_button("OK", Gtk::RESPONSE_OK);
        d.set_default_response(Gtk::RESPONSE_OK);
        d.show_all_children();
        if (d.run() != Gtk::RESPONSE_OK || entry.get_text().empty()) return;
        app_.guard([&] { app_.store.rename_recording(id, entry.get_text()); });
        app_.recordings_changed();
    });
    button("Delete", [this] {
        int64_t id = selected();
        if (!id) return;
        Recording r = app_.store.recording(id);
        if (!confirm(*this, "Permanently delete the recording \"" + r.title +
                                "\" and its audio file? This cannot be undone."))
            return;
        app_.stop_playing(id);
        if (!app_.guard([&] { app_.store.delete_recording(id); })) return;
        g_unlink(Glib::build_filename(app_.recordings_dir(), r.file).c_str());
        app_.recordings_changed();
    });
    view_.signal_row_activated().connect([play](const Gtk::TreeModel::Path &, Gtk::TreeViewColumn *) { play(); });
    box_.pack_start(scroll_);
    box_.pack_start(buttons_, Gtk::PACK_SHRINK);
    Gtk::Window::add(box_);
    box_.show_all();
    refresh();
}

int64_t RecordingsWindow::selected() {
    auto it = view_.get_selection()->get_selected();
    return it ? int64_t((*it)[cols_.id]) : 0;
}

void RecordingsWindow::refresh() {
    int64_t keep = selected();
    model_->clear();
    for (const Recording &r : app_.store.recordings()) {
        auto row = *model_->append();
        row[cols_.id] = r.id;
        row[cols_.title] = r.title;
        row[cols_.length] = r.duration_ms > 0 ? format_time(r.duration_ms) : "--:--";
        row[cols_.created] = r.created;
        if (r.id == keep) view_.get_selection()->select(row);
    }
}
