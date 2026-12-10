// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/app.h"
#include "audio/audio.h"
#include "audio/waveform.h"
#include <deque>

class RecorderWindow : public Gtk::Window {
public:
    explicit RecorderWindow(App &app);
    void open(int64_t note_id);          // note_id 0: the recording is not attached to a note

protected:
    bool on_delete_event(GdkEventAny *) override;
    bool on_key_press_event(GdkEventKey *e) override;

private:
    App &app_;
    Recorder rec_;
    int64_t note_ = 0;
    Waveform wave_;
    Gtk::Box box_{Gtk::ORIENTATION_VERTICAL, 8}, row_{Gtk::ORIENTATION_HORIZONTAL, 8};
    Gtk::Label status_, time_, hint_;
    Gtk::LevelBar mic_;
    Gtk::Button record_{"Record (Space)"}, pause_{"Pause (P)"}, stop_{"Stop and save (Space)"};
    sigc::connection tick_;
    void start();
    void update_ui();
    void saved(const std::string &path, int64_t ms);
};

class PlayerWindow : public Gtk::Window {
public:
    explicit PlayerWindow(App &app);
    void open(const Recording &r, int64_t note_id = 0);
    void stop_if(int64_t recording_id);

protected:
    bool on_delete_event(GdkEventAny *) override;
    bool on_key_press_event(GdkEventKey *e) override;

private:
    App &app_;
    Player player_;
    Recording rec_;
    Waveform wave_;
    Gtk::Box box_{Gtk::ORIENTATION_VERTICAL, 8}, row_{Gtk::ORIENTATION_HORIZONTAL, 8};
    Gtk::Label name_, time_;
    Gtk::Scale seek_{Gtk::ORIENTATION_HORIZONTAL}, volume_{Gtk::ORIENTATION_HORIZONTAL};
    Gtk::Button toggle_{"Play"}, stop_{"Stop"};
    void toggle();
    void set_time(int64_t pos, int64_t dur);
};

class RecordingsWindow : public Gtk::Window {
public:
    explicit RecordingsWindow(App &app);
    void refresh();

private:
    struct Columns : Gtk::TreeModel::ColumnRecord {
        Columns() { add(id); add(title); add(length); add(created); }
        Gtk::TreeModelColumn<int64_t> id;
        Gtk::TreeModelColumn<Glib::ustring> title, length, created;
    } cols_;
    App &app_;
    Gtk::Box box_{Gtk::ORIENTATION_VERTICAL, 6}, buttons_{Gtk::ORIENTATION_HORIZONTAL, 6};
    Gtk::ScrolledWindow scroll_;
    Gtk::TreeView view_;
    Glib::RefPtr<Gtk::ListStore> model_;
    int64_t selected();
};
