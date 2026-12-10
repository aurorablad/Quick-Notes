// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "core/geometry.h"
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

struct sqlite3;

// A note window ("group" in Xfce Notes). Each holds one or more notes as tabs.
struct Group {
    int64_t id = 0;
    std::string name = "Notes", theme = "yellow", font = "Monospace 11", wave = "bars";
    std::string paper, ink;               // custom colours as #rrggbb; empty = use the theme
    std::string bgimage;                  // file name inside the backgrounds folder; empty = none
    bool flicker = false;                 // retro screen flicker
    bool scanlines = false;               // retro horizontal scan lines
    int bgdim = 50;                       // how much the paper colour covers the image, percent
    Rect geom{120, 120, 300, 280};
    bool visible = true, above = false, sticky = false, rolled = false;
    int opacity = 100;
};

struct Note {
    int64_t id = 0, group_id = 0;
    std::string title, body, modified;
    bool deleted = false;
    int kind = 0;                         // 0 = text note, 1 = voice note
    int64_t remind = 0;                   // reminder time (unix seconds); 0 = none
};

struct Recording {
    int64_t id = 0, duration_ms = 0;      // duration 0 = not known yet
    std::string title, file, created;     // file is a name inside the recordings folder
};

class Store {
public:
    explicit Store(const std::string &path);
    ~Store();
    Store(const Store &) = delete;
    Store &operator=(const Store &) = delete;

    static int schema_version();
    void snapshot(const std::string &path);              // consistent copy of the whole database
    bool integrity_ok();

    std::vector<Group> groups();
    Group group(int64_t id);
    int64_t add_group(const Group &g);
    void save_group(const Group &g);

    std::vector<Note> notes(int64_t group_id);          // live notes, in tab order
    std::vector<Note> search(const std::string &text, bool trash);
    Note note(int64_t id);
    int64_t add_note(int64_t group_id, const std::string &title, const std::string &body);
    void save_note(int64_t id, const std::string &title, const std::string &body);
    void set_note_kind(int64_t id, int kind);
    void set_reminder(int64_t id, int64_t when);        // 0 clears
    std::vector<Note> due_reminders(int64_t now);       // live notes whose reminder time has come
    void move_note(int64_t id, int64_t group_id);
    void trash_note(int64_t id);
    void restore_note(int64_t id);
    void purge_note(int64_t id);                        // permanent

    // Voice recordings. Deleting a recording only removes database rows; the caller removes the file.
    std::vector<Recording> recordings();
    Recording recording(int64_t id);
    int64_t add_recording(const std::string &title, const std::string &file, int64_t duration_ms);
    void rename_recording(int64_t id, const std::string &title);
    void set_recording_duration(int64_t id, int64_t duration_ms);
    void delete_recording(int64_t id);
    void attach(int64_t note_id, int64_t recording_id);
    void detach(int64_t note_id, int64_t recording_id);
    std::vector<Recording> recordings_for_note(int64_t note_id);

    std::string setting(const std::string &key);
    void set_setting(const std::string &key, const std::string &value);

private:
    sqlite3 *db_ = nullptr;
};
