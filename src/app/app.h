// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "database/store.h"
#include <gtkmm.h>
#include <functional>
#include <map>
#include <memory>

class NoteWindow;
class Organizer;
class RecorderWindow;
class PlayerWindow;
class RecordingsWindow;

class App {
public:
    explicit App(Store &store);
    ~App();

    Store &store;
    void start();
    void show_all();
    void hide_all();
    void new_group();
    void open_group(int64_t id, int64_t note_id = 0);
    void reload_group(int64_t id);
    void show_organizer();
    void reminders_changed() {}                   // reserved: reminders are checked on a timer
    void changed();                       // refresh the organizer list
    void flush();                         // write any pending edits
    void quit();
    int import_xfce();                    // returns number of notes imported
    bool autostart() const;
    void set_autostart(bool on);
    bool hide_from_taskbar();
    void set_hide_from_taskbar(bool on);
    // Runs a database write; shows an error and returns false if it fails.
    std::string recordings_dir() const;
    std::string backgrounds_dir() const;         // copies of chosen background images
    void record(int64_t note_id);                 // open the recorder; note_id 0 = not attached
    void play_recording(int64_t id, int64_t note_id = 0);   // note_id: the waveform takes that note's colours
    std::string recording_format() const;          // "ogg" or "wav"
    void set_recording_format(const std::string &f);
    std::string new_recording_path() const;       // unused file name in the recordings folder
    void stop_playing(int64_t id);                // before a recording's file is deleted
    void show_recordings();
    void recordings_changed();                    // refresh the list and the note footers
    void recover_recordings();                    // adopt .part and unlisted files at start
    bool guard(const std::function<void()> &write);

private:
    std::map<int64_t, std::unique_ptr<NoteWindow>> windows_;
    std::unique_ptr<Organizer> organizer_;
    std::unique_ptr<RecorderWindow> recorder_;
    std::unique_ptr<PlayerWindow> player_;
    std::unique_ptr<RecordingsWindow> recordings_;
    Glib::RefPtr<Gtk::StatusIcon> tray_;
    std::unique_ptr<Gtk::Menu> tray_menu_;
    NoteWindow &window(int64_t id);
    sigc::connection remind_tick_;
    void check_reminders();
    void make_tray();
};

bool confirm(Gtk::Window &parent, const std::string &question);
