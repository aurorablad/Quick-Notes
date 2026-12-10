// SPDX-License-Identifier: GPL-3.0-or-later
#undef NDEBUG
#include "database/store.h"
#include <cassert>
#include <cstdio>
#include <sqlite3.h>

int main() {
    const char *path = "test-store.db";
    for (const char *f : {path, "test-store.db-wal", "test-store.db-shm"}) std::remove(f);
    int64_t g, n;
    {
        Store s(path);
        Group group;
        group.name = "Work";
        group.theme = "green";
        group.above = true;
        group.geom = {10, 20, 333, 222};
        g = s.add_group(group);
        n = s.add_note(g, "Shopping", "Milk 100% o'brien");
        s.save_note(n, "Shopping", "Milk 100% o'brien\nBread \xc3\xa9");
    }
    {
        Store s(path);  // reopen: everything persisted
        Group r = s.group(g);
        assert(r.name == "Work" && r.theme == "green" && r.above && r.geom.w == 333);
        assert(s.note(n).body == "Milk 100% o'brien\nBread \xc3\xa9");
        assert(s.search("bread", false).size() == 1);
        assert(s.search("%", false).size() == 1);
        assert(s.search("_", false).empty());
        s.purge_note(n);
        assert(s.notes(g).size() == 1);           // purge only works on trashed notes
        s.trash_note(n);
        assert(s.notes(g).empty() && s.search("", true).size() == 1);
        s.restore_note(n);
        assert(s.notes(g).size() == 1);
        int64_t other = s.add_group(Group());
        s.move_note(n, other);
        assert(s.notes(g).empty() && s.notes(other).size() == 1);
        s.set_setting("k", "v");
        assert(s.setting("k") == "v" && s.setting("missing").empty());
    }
    {   // recordings
        Store s(path);
        int64_t r = s.add_recording("Voice note", "rec-1.ogg", 12345);
        int64_t r2 = s.add_recording("Other", "rec-2.ogg", 0);
        s.attach(n, r);
        s.attach(n, r);                                   // attaching twice is harmless
        s.attach(n, r2);
        assert(s.recordings_for_note(n).size() == 2 && s.recordings().size() == 2);
        s.rename_recording(r, "Renamed");
        s.set_recording_duration(r2, 777);
        assert(s.recording(r).title == "Renamed" && s.recording(r2).duration_ms == 777);
        s.detach(n, r2);
        assert(s.recordings_for_note(n).size() == 1);
        s.delete_recording(r);
        assert(s.recordings_for_note(n).empty() && s.recordings().size() == 1);
        s.attach(n, r2);
        s.trash_note(n);
        s.purge_note(n);                                  // links go, the recording stays in the library
        assert(s.recordings().size() == 1);
    }
    {   // voice notes and waveform style persist
        Store s(path);
        int64_t v = s.add_note(g, "V", "typed text");
        assert(s.note(v).kind == 0);
        s.set_note_kind(v, 1);
        assert(s.note(v).kind == 1 && s.note(v).body == "typed text");   // the text is kept
        Group gr = s.group(g);
        assert(gr.wave == "bars");
        gr.wave = "squiggle";
        s.save_group(gr);
        assert(s.group(g).wave == "squiggle");
        assert(gr.paper.empty() && gr.bgimage.empty() && gr.bgdim == 50 && !gr.flicker && !gr.scanlines);
        gr.paper = "#336699"; gr.ink = "#ffffff"; gr.bgimage = "bg-1.png"; gr.bgdim = 75; gr.flicker = true; gr.scanlines = true;
        s.save_group(gr);
        Group back = s.group(g);
        assert(back.paper == "#336699" && back.ink == "#ffffff" && back.bgimage == "bg-1.png" &&
               back.bgdim == 75 && back.flicker && back.scanlines);
        s.set_note_kind(v, 0);
        assert(s.note(v).kind == 0);
    }
    {   // reminders
        Store s(path);
        int64_t v = s.add_note(g, "R", "remember");
        assert(s.note(v).remind == 0 && s.due_reminders(2000000000).empty());
        s.set_reminder(v, 1000);
        assert(s.note(v).remind == 1000);
        assert(s.due_reminders(999).empty());
        assert(s.due_reminders(1000).size() == 1 && s.due_reminders(1000)[0].id == v);
        s.trash_note(v);
        assert(s.due_reminders(5000).empty());             // trashed notes never fire
        s.restore_note(v);
        s.set_reminder(v, 0);
        assert(s.due_reminders(5000).empty());
    }
    {   // upgrade from a version 1 database: notes survive, recording tables appear
        std::remove("old.db"); std::remove("old.db-wal"); std::remove("old.db-shm");
        sqlite3 *raw;
        sqlite3_open("old.db", &raw);
        sqlite3_exec(raw, "CREATE TABLE groups(id INTEGER PRIMARY KEY, name TEXT, theme TEXT, font TEXT, x INT, y INT,"
                          " w INT, h INT, visible INT, above INT, sticky INT, rolled INT, opacity INT);"
                          "CREATE TABLE notes(id INTEGER PRIMARY KEY, group_id INT NOT NULL REFERENCES groups(id),"
                          " title TEXT, body TEXT, position INT, modified TEXT, deleted INT NOT NULL DEFAULT 0);"
                          "CREATE TABLE settings(key TEXT PRIMARY KEY, value TEXT);"
                          "INSERT INTO groups(id,name,theme,font,x,y,w,h,visible,above,sticky,rolled,opacity)"
                          " VALUES(1,'Old','yellow','Monospace 11',1,2,300,200,1,0,0,0,100);"
                          "INSERT INTO notes(group_id,title,body,position,modified) VALUES(1,'T','kept',1,datetime('now'));"
                          "PRAGMA user_version=1;", nullptr, nullptr, nullptr);
        sqlite3_close(raw);
        Store s("old.db");
        assert(s.notes(1).size() == 1 && s.notes(1)[0].body == "kept");
        assert(s.add_recording("x", "x.ogg", 1) > 0);
        std::remove("old.db"); std::remove("old.db-wal"); std::remove("old.db-shm");
    }
    Rect off = keep_reachable({5000, 5000, 300, 200}, {{0, 0, 1680, 1050}});
    assert(off.x == 40 && off.y == 40);
    Rect on = keep_reachable({100, 100, 300, 200}, {{0, 0, 1680, 1050}});
    assert(on.x == 100);
    std::puts("store tests passed");
}
