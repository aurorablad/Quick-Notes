// SPDX-License-Identifier: GPL-3.0-or-later
#include "database/store.h"
#include <sqlite3.h>

namespace {

const int SCHEMA = 5;

// Small RAII statement with positional binding.
class Stmt {
public:
    Stmt(sqlite3 *db, const std::string &sql) : db_(db) {
        if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st_, nullptr) != SQLITE_OK) fail();
    }
    ~Stmt() { sqlite3_finalize(st_); }
    Stmt &bind(int64_t v) { check(sqlite3_bind_int64(st_, ++n_, v)); return *this; }
    Stmt &bind(const std::string &v) {
        check(sqlite3_bind_text(st_, ++n_, v.data(), static_cast<int>(v.size()), SQLITE_TRANSIENT));
        return *this;
    }
    bool row() {
        int rc = sqlite3_step(st_);
        if (rc == SQLITE_ROW) return true;
        if (rc != SQLITE_DONE) fail();
        return false;
    }
    void run() { while (row()) {} }
    int64_t num(int c) { return sqlite3_column_int64(st_, c); }
    std::string text(int c) {
        const unsigned char *t = sqlite3_column_text(st_, c);
        if (!t) return {};
        return std::string(reinterpret_cast<const char *>(t), sqlite3_column_bytes(st_, c));
    }

private:
    sqlite3 *db_;
    sqlite3_stmt *st_ = nullptr;
    int n_ = 0;
    void check(int rc) { if (rc != SQLITE_OK) fail(); }
    [[noreturn]] void fail() { throw std::runtime_error(sqlite3_errmsg(db_)); }
};

const char *GROUP_COLS = "id,name,theme,font,x,y,w,h,visible,above,sticky,rolled,opacity,wave,paper,ink,bgimage,bgdim,flicker,scanlines";
const char *NOTE_COLS = "id,group_id,title,body,datetime(modified,'localtime'),deleted,kind,remind";

Group read_group(Stmt &s) {
    Group g;
    g.id = s.num(0);
    g.name = s.text(1);
    g.theme = s.text(2);
    g.font = s.text(3);
    g.geom = {int(s.num(4)), int(s.num(5)), int(s.num(6)), int(s.num(7))};
    g.visible = s.num(8);
    g.above = s.num(9);
    g.sticky = s.num(10);
    g.rolled = s.num(11);
    g.opacity = int(s.num(12));
    g.wave = s.text(13);
    g.paper = s.text(14);
    g.ink = s.text(15);
    g.bgimage = s.text(16);
    g.bgdim = int(s.num(17));
    g.flicker = s.num(18) != 0;
    g.scanlines = s.num(19) != 0;
    return g;
}

Note read_note(Stmt &s) {
    return {s.num(0), s.num(1), s.text(2), s.text(3), s.text(4), s.num(5) != 0, int(s.num(6)), s.num(7)};
}

}  // namespace

Store::Store(const std::string &path) {
    if (sqlite3_open(path.c_str(), &db_) != SQLITE_OK) {
        std::string why = sqlite3_errmsg(db_);
        sqlite3_close(db_);
        throw std::runtime_error(why);
    }
    try {
        sqlite3_busy_timeout(db_, 3000);
        Stmt(db_, "PRAGMA journal_mode=WAL").run();
        Stmt(db_, "PRAGMA synchronous=FULL").run();
        int version;
        {
            Stmt v(db_, "PRAGMA user_version");
            v.row();
            version = int(v.num(0));
        }
        if (version > SCHEMA)
            throw std::runtime_error("database was made by a newer version of Quick Notes");
        if (version < SCHEMA) {
            Stmt(db_, "BEGIN").run();
            if (version < 1) {
                Stmt(db_, "CREATE TABLE groups(id INTEGER PRIMARY KEY, name TEXT, theme TEXT, font TEXT,"
                          " x INT, y INT, w INT, h INT, visible INT, above INT, sticky INT, rolled INT,"
                          " opacity INT)").run();
                Stmt(db_, "CREATE TABLE notes(id INTEGER PRIMARY KEY, group_id INT NOT NULL REFERENCES groups(id),"
                          " title TEXT, body TEXT, position INT, modified TEXT, deleted INT NOT NULL DEFAULT 0)").run();
                Stmt(db_, "CREATE TABLE settings(key TEXT PRIMARY KEY, value TEXT)").run();
            }
            if (version < 2) {   // version 2: voice recordings
                Stmt(db_, "CREATE TABLE recordings(id INTEGER PRIMARY KEY, title TEXT, file TEXT NOT NULL,"
                          " duration_ms INT NOT NULL DEFAULT 0, created TEXT)").run();
                Stmt(db_, "CREATE TABLE note_recordings(note_id INT NOT NULL REFERENCES notes(id),"
                          " recording_id INT NOT NULL REFERENCES recordings(id),"
                          " PRIMARY KEY(note_id, recording_id))").run();
            }
            if (version < 3) {   // version 3: voice notes (a note can be a voice note) and waveform style
                Stmt(db_, "ALTER TABLE notes ADD COLUMN kind INT NOT NULL DEFAULT 0").run();
                Stmt(db_, "ALTER TABLE groups ADD COLUMN wave TEXT NOT NULL DEFAULT 'bars'").run();
            }
            if (version < 4) {   // version 4: custom colours and background image
                Stmt(db_, "ALTER TABLE groups ADD COLUMN paper TEXT NOT NULL DEFAULT ''").run();
                Stmt(db_, "ALTER TABLE groups ADD COLUMN ink TEXT NOT NULL DEFAULT ''").run();
                Stmt(db_, "ALTER TABLE groups ADD COLUMN bgimage TEXT NOT NULL DEFAULT ''").run();
                Stmt(db_, "ALTER TABLE groups ADD COLUMN bgdim INT NOT NULL DEFAULT 50").run();
                Stmt(db_, "ALTER TABLE groups ADD COLUMN flicker INT NOT NULL DEFAULT 0").run();
                Stmt(db_, "ALTER TABLE groups ADD COLUMN scanlines INT NOT NULL DEFAULT 0").run();
            }
            if (version < 5)    // version 5: note reminders
                Stmt(db_, "ALTER TABLE notes ADD COLUMN remind INT NOT NULL DEFAULT 0").run();
            Stmt(db_, "PRAGMA user_version=" + std::to_string(SCHEMA)).run();
            Stmt(db_, "COMMIT").run();
        }
    } catch (...) {
        sqlite3_close(db_);
        throw;
    }
}

Store::~Store() { sqlite3_close(db_); }

std::vector<Group> Store::groups() {
    Stmt s(db_, std::string("SELECT ") + GROUP_COLS + " FROM groups ORDER BY id");
    std::vector<Group> out;
    while (s.row()) out.push_back(read_group(s));
    return out;
}

int Store::schema_version() { return SCHEMA; }

void Store::snapshot(const std::string &path) {
    std::string quoted;
    for (char c : path) quoted += (c == '\'' ? std::string("''") : std::string(1, c));
    Stmt(db_, "VACUUM INTO '" + quoted + "'").run();
}

bool Store::integrity_ok() {
    Stmt s(db_, "PRAGMA integrity_check");
    return s.row() && s.text(0) == "ok";
}

Group Store::group(int64_t id) {
    Stmt s(db_, std::string("SELECT ") + GROUP_COLS + " FROM groups WHERE id=?");
    s.bind(id);
    if (!s.row()) throw std::runtime_error("no such group");
    return read_group(s);
}

int64_t Store::add_group(const Group &g) {
    Stmt(db_, "INSERT INTO groups(name) VALUES('')").run();
    Group copy = g;
    copy.id = sqlite3_last_insert_rowid(db_);
    save_group(copy);
    return copy.id;
}

void Store::save_group(const Group &g) {
    Stmt s(db_, "UPDATE groups SET name=?,theme=?,font=?,x=?,y=?,w=?,h=?,visible=?,above=?,sticky=?,"
                "rolled=?,opacity=?,wave=?,paper=?,ink=?,bgimage=?,bgdim=?,flicker=?,scanlines=? WHERE id=?");
    s.bind(g.name).bind(g.theme).bind(g.font).bind(g.geom.x).bind(g.geom.y).bind(g.geom.w).bind(g.geom.h)
        .bind(g.visible).bind(g.above).bind(g.sticky).bind(g.rolled).bind(g.opacity).bind(g.wave).bind(g.paper).bind(g.ink).bind(g.bgimage).bind(g.bgdim).bind(g.flicker).bind(g.scanlines).bind(g.id).run();
}

std::vector<Note> Store::notes(int64_t group_id) {
    Stmt s(db_, std::string("SELECT ") + NOTE_COLS +
                    " FROM notes WHERE group_id=? AND deleted=0 ORDER BY position,id");
    s.bind(group_id);
    std::vector<Note> out;
    while (s.row()) out.push_back(read_note(s));
    return out;
}

std::vector<Note> Store::search(const std::string &text, bool trash) {
    // instr() instead of LIKE so that % and _ are ordinary characters.
    Stmt s(db_, std::string("SELECT ") + NOTE_COLS +
                    " FROM notes WHERE deleted=? AND (instr(lower(title),lower(?))>0 OR"
                    " instr(lower(body),lower(?))>0 OR ?='') ORDER BY modified DESC,id DESC");
    s.bind(trash).bind(text).bind(text).bind(text);
    std::vector<Note> out;
    while (s.row()) out.push_back(read_note(s));
    return out;
}

Note Store::note(int64_t id) {
    Stmt s(db_, std::string("SELECT ") + NOTE_COLS + " FROM notes WHERE id=?");
    s.bind(id);
    if (!s.row()) throw std::runtime_error("no such note");
    return read_note(s);
}

int64_t Store::add_note(int64_t group_id, const std::string &title, const std::string &body) {
    Stmt s(db_, "INSERT INTO notes(group_id,title,body,position,modified) VALUES(?,?,?,"
                "(SELECT coalesce(max(position),0)+1 FROM notes),datetime('now'))");
    s.bind(group_id).bind(title).bind(body).run();
    return sqlite3_last_insert_rowid(db_);
}

void Store::save_note(int64_t id, const std::string &title, const std::string &body) {
    Stmt s(db_, "UPDATE notes SET title=?,body=?,modified=datetime('now') WHERE id=?");
    s.bind(title).bind(body).bind(id).run();
}

void Store::move_note(int64_t id, int64_t group_id) {
    Stmt(db_, "UPDATE notes SET group_id=? WHERE id=?").bind(group_id).bind(id).run();
}

void Store::set_note_kind(int64_t id, int kind) {
    Stmt(db_, "UPDATE notes SET kind=? WHERE id=?").bind(kind).bind(id).run();
}

void Store::set_reminder(int64_t id, int64_t when) {
    Stmt(db_, "UPDATE notes SET remind=? WHERE id=?").bind(when).bind(id).run();
}

std::vector<Note> Store::due_reminders(int64_t now) {
    Stmt s(db_, std::string("SELECT ") + NOTE_COLS +
                    " FROM notes WHERE deleted=0 AND remind>0 AND remind<=? ORDER BY remind,id");
    s.bind(now);
    std::vector<Note> out;
    while (s.row()) out.push_back(read_note(s));
    return out;
}

void Store::trash_note(int64_t id) { Stmt(db_, "UPDATE notes SET deleted=1 WHERE id=?").bind(id).run(); }

void Store::restore_note(int64_t id) { Stmt(db_, "UPDATE notes SET deleted=0 WHERE id=?").bind(id).run(); }

void Store::purge_note(int64_t id) {
    Stmt(db_, "DELETE FROM note_recordings WHERE note_id=? AND (SELECT deleted FROM notes WHERE id=?)=1")
        .bind(id).bind(id).run();
    Stmt(db_, "DELETE FROM notes WHERE id=? AND deleted=1").bind(id).run();
}

namespace {
const char *REC_COLS = "id,title,file,duration_ms,datetime(created,'localtime')";
Recording read_rec(Stmt &s) { return {s.num(0), s.num(3), s.text(1), s.text(2), s.text(4)}; }
}  // namespace

std::vector<Recording> Store::recordings() {
    Stmt s(db_, std::string("SELECT ") + REC_COLS + " FROM recordings ORDER BY created DESC,id DESC");
    std::vector<Recording> out;
    while (s.row()) out.push_back(read_rec(s));
    return out;
}

Recording Store::recording(int64_t id) {
    Stmt s(db_, std::string("SELECT ") + REC_COLS + " FROM recordings WHERE id=?");
    s.bind(id);
    if (!s.row()) throw std::runtime_error("no such recording");
    return read_rec(s);
}

int64_t Store::add_recording(const std::string &title, const std::string &file, int64_t duration_ms) {
    Stmt(db_, "INSERT INTO recordings(title,file,duration_ms,created) VALUES(?,?,?,datetime('now'))")
        .bind(title).bind(file).bind(duration_ms).run();
    return sqlite3_last_insert_rowid(db_);
}

void Store::rename_recording(int64_t id, const std::string &title) {
    Stmt(db_, "UPDATE recordings SET title=? WHERE id=?").bind(title).bind(id).run();
}

void Store::set_recording_duration(int64_t id, int64_t duration_ms) {
    Stmt(db_, "UPDATE recordings SET duration_ms=? WHERE id=?").bind(duration_ms).bind(id).run();
}

void Store::delete_recording(int64_t id) {
    Stmt(db_, "BEGIN").run();
    try {
        Stmt(db_, "DELETE FROM note_recordings WHERE recording_id=?").bind(id).run();
        Stmt(db_, "DELETE FROM recordings WHERE id=?").bind(id).run();
    } catch (...) {
        sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
    Stmt(db_, "COMMIT").run();
}

void Store::attach(int64_t note_id, int64_t recording_id) {
    Stmt(db_, "INSERT OR IGNORE INTO note_recordings VALUES(?,?)").bind(note_id).bind(recording_id).run();
}

void Store::detach(int64_t note_id, int64_t recording_id) {
    Stmt(db_, "DELETE FROM note_recordings WHERE note_id=? AND recording_id=?").bind(note_id).bind(recording_id).run();
}

std::vector<Recording> Store::recordings_for_note(int64_t note_id) {
    Stmt s(db_, std::string("SELECT ") + REC_COLS + " FROM recordings WHERE id IN"
                " (SELECT recording_id FROM note_recordings WHERE note_id=?) ORDER BY created,id");
    s.bind(note_id);
    std::vector<Recording> out;
    while (s.row()) out.push_back(read_rec(s));
    return out;
}

std::string Store::setting(const std::string &key) {
    Stmt s(db_, "SELECT value FROM settings WHERE key=?");
    s.bind(key);
    return s.row() ? s.text(0) : std::string();
}

void Store::set_setting(const std::string &key, const std::string &value) {
    Stmt(db_, "INSERT OR REPLACE INTO settings VALUES(?,?)").bind(key).bind(value).run();
}
