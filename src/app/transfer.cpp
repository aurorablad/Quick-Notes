// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/transfer.h"
#include <algorithm>
#include <giomm.h>
#include <glib/gstdio.h>
#include <glibmm.h>
#include <cstring>
#include <set>

#ifndef VERSION
#define VERSION "dev"
#endif

namespace {

std::string join(const std::string &a, const std::string &b) { return Glib::build_filename(a, b); }
bool exists(const std::string &p) { return g_file_test(p.c_str(), G_FILE_TEST_EXISTS); }
bool is_dir(const std::string &p) { return g_file_test(p.c_str(), G_FILE_TEST_IS_DIR); }

// Runs a program without a shell. Returns its exit status (or -1) and captures output.
int run(const std::vector<std::string> &argv, std::string *out, std::string *err) {
    std::vector<char *> args;
    for (const std::string &a : argv) args.push_back(const_cast<char *>(a.c_str()));
    args.push_back(nullptr);
    gchar *so = nullptr, *se = nullptr;
    gint status = 0;
    GError *e = nullptr;
    if (!g_spawn_sync(nullptr, args.data(), nullptr, G_SPAWN_SEARCH_PATH, nullptr, nullptr, &so, &se, &status, &e)) {
        if (err) *err = e ? e->message : "could not start the program";
        g_clear_error(&e);
        return -1;
    }
    if (out) *out = so ? so : "";
    if (err) *err = se ? se : "";
    g_free(so);
    g_free(se);
    return g_spawn_check_exit_status(status, nullptr) ? 0 : (WIFEXITED(status) ? WEXITSTATUS(status) : -1);
}

void remove_tree(const std::string &path) {
    if (is_dir(path) && !g_file_test(path.c_str(), G_FILE_TEST_IS_SYMLINK)) {
        try {
            for (const std::string &name : Glib::Dir(path)) remove_tree(join(path, name));
        } catch (const Glib::Error &) {
        }
    }
    g_remove(path.c_str());
}

std::string stamp() { return Glib::DateTime::create_now_local().format("%Y%m%d-%H%M%S"); }

// A file name that is safe on every system, never empty, never longer than ~80 bytes.
std::string safe_name(const std::string &raw) {
    Glib::ustring in(raw), out;
    for (gunichar c : in) {
        if (c < 32 || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' ||
            c == '>' || c == '|')
            c = '_';
        out += c;
    }
    while (!out.empty() && (out[0] == ' ' || out[0] == '.')) out.erase(0, 1);
    while (!out.empty() && (out[out.size() - 1] == ' ' || out[out.size() - 1] == '.')) out.erase(out.size() - 1, 1);
    while (out.bytes() > 80) out.erase(out.size() - 1, 1);
    return out.empty() ? "Untitled" : std::string(out);
}

std::string unique_in(const std::string &dir, const std::string &stem, const std::string &ext, std::set<std::string> &used) {
    std::string name = stem + ext;
    for (int n = 2; used.count(Glib::ustring(name).lowercase()) || exists(join(dir, name)); ++n)
        name = stem + " (" + std::to_string(n) + ")" + ext;
    used.insert(Glib::ustring(name).lowercase());
    return name;
}

bool copy_file(const std::string &from, const std::string &to) {
    try {
        Gio::File::create_for_path(from)->copy(Gio::File::create_for_path(to), Gio::FILE_COPY_OVERWRITE);
        return true;
    } catch (const Glib::Error &) {
        return false;
    }
}

}  // namespace

std::string data_root() {
    std::string dir = join(Glib::get_user_data_dir(), "lcos-notes");   // folder name kept from earlier versions
    g_mkdir_with_parents(dir.c_str(), 0700);
    return dir;
}

// ---------------------------------------------------------------- backup

bool make_backup(Store &store, const std::string &archive, std::string &error) {
    std::string root = data_root();
    for (const char *sub : {"recordings", "backgrounds"}) g_mkdir_with_parents(join(root, sub).c_str(), 0700);
    gchar *tmp_c = g_dir_make_tmp("quick-notes-XXXXXX", nullptr);
    if (!tmp_c) {
        error = "Could not create a temporary folder.";
        return false;
    }
    std::string tmp = tmp_c;
    g_free(tmp_c);
    bool ok = false;
    try {
        store.snapshot(join(tmp, "notes.db"));      // a consistent copy, even while notes are being edited
        std::string manifest = "Quick Notes backup\nformat: 1\napp: " VERSION "\nschema: " +
                               std::to_string(Store::schema_version()) + "\ncreated: " +
                               Glib::DateTime::create_now_local().format("%F %T") + "\n";
        if (!g_file_set_contents(join(tmp, "MANIFEST.txt").c_str(), manifest.c_str(), -1, nullptr))
            throw std::runtime_error("Could not write the backup manifest.");
        std::string part = archive + ".part", log;
        int rc = run({"tar", "-czf", part, "-C", tmp, "notes.db", "MANIFEST.txt", "-C", root, "recordings", "backgrounds"},
                     nullptr, &log);
        if (rc != 0) {
            g_remove(part.c_str());
            throw std::runtime_error("The archive could not be written" + (log.empty() ? "." : ": " + log));
        }
        if (g_rename(part.c_str(), archive.c_str()) != 0) {
            g_remove(part.c_str());
            throw std::runtime_error("Could not save the backup file to that place.");
        }
        ok = true;
    } catch (const std::exception &e) {
        error = e.what();
    }
    remove_tree(tmp);
    return ok;
}

// ---------------------------------------------------------------- restore

bool stage_restore(const std::string &archive, std::string &error) {
    std::string root = data_root(), stage = join(root, "restore-staging");
    remove_tree(stage);
    try {
        if (!exists(archive)) throw std::runtime_error("That backup file was not found.");
        // 1. Look at the list of files before unpacking anything.
        std::string names, verbose, log;
        if (run({"tar", "-tzf", archive}, &names, &log) != 0 || run({"tar", "-tvzf", archive}, &verbose, &log) != 0)
            throw std::runtime_error("That file is not a readable backup archive.");
        std::vector<std::string> n = Glib::Regex::split_simple("\n", names), v = Glib::Regex::split_simple("\n", verbose);
        bool has_db = false, has_manifest = false;
        for (size_t i = 0; i < n.size(); ++i) {
            if (n[i].empty()) continue;
            std::string p = n[i];
            bool bad = p[0] == '/' || p.find("..") != std::string::npos || (i < v.size() && !v[i].empty() &&
                       v[i][0] != '-' && v[i][0] != 'd');          // only plain files and folders
            std::string top = p.substr(0, p.find('/'));
            if (top != "notes.db" && top != "MANIFEST.txt" && top != "recordings" && top != "backgrounds") bad = true;
            if (bad) throw std::runtime_error("That archive is not a Quick Notes backup (unexpected content: " + p + ").");
            has_db = has_db || p == "notes.db";
            has_manifest = has_manifest || p == "MANIFEST.txt";
        }
        if (!has_db || !has_manifest) throw std::runtime_error("That archive is not a Quick Notes backup.");
        // 2. Unpack into a staging folder, never over the live data.
        g_mkdir_with_parents(stage.c_str(), 0700);
        if (run({"tar", "-xzf", archive, "-C", stage, "--no-same-owner"}, nullptr, &log) != 0)
            throw std::runtime_error("Could not unpack the backup: " + log);
        // 3. Check it.
        gchar *text = nullptr;
        g_file_get_contents(join(stage, "MANIFEST.txt").c_str(), &text, nullptr, nullptr);
        std::string manifest = text ? text : "";
        g_free(text);
        if (manifest.rfind("Quick Notes backup", 0) != 0) throw std::runtime_error("That archive is not a Quick Notes backup.");
        {
            Store check(join(stage, "notes.db"));             // refuses databases from a newer version
            if (!check.integrity_ok()) throw std::runtime_error("The database inside the backup is damaged.");
        }
        g_mkdir_with_parents(join(stage, "recordings").c_str(), 0700);
        g_mkdir_with_parents(join(stage, "backgrounds").c_str(), 0700);
        if (!g_file_set_contents(join(stage, "READY").c_str(), "ok\n", -1, nullptr))
            throw std::runtime_error("Could not prepare the restore.");
        return true;
    } catch (const std::exception &e) {
        error = e.what();
        remove_tree(stage);
        return false;
    }
}

bool apply_staged_restore(std::string &message) {
    std::string root = data_root(), stage = join(root, "restore-staging");
    if (!exists(join(stage, "READY"))) return false;
    std::string old = join(root, "before-restore-" + stamp());
    g_mkdir_with_parents(old.c_str(), 0700);
    const char *items[] = {"notes.db", "notes.db-wal", "notes.db-shm", "recordings", "backgrounds"};
    std::vector<std::string> moved_old, moved_new;
    auto undo = [&] {
        for (const std::string &i : moved_new) g_rename(join(root, i).c_str(), join(stage, i).c_str());
        for (const std::string &i : moved_old) g_rename(join(old, i).c_str(), join(root, i).c_str());
    };
    for (const char *i : items)
        if (exists(join(root, i))) {
            if (g_rename(join(root, i).c_str(), join(old, i).c_str()) != 0) {
                undo();
                message = "The restore could not be applied (could not move the current data). Nothing was changed.";
                return false;
            }
            moved_old.push_back(i);
        }
    for (const char *i : {"notes.db", "recordings", "backgrounds"})
        if (exists(join(stage, i))) {
            if (g_rename(join(stage, i).c_str(), join(root, i).c_str()) != 0) {
                undo();
                message = "The restore could not be applied. Your previous data was put back.";
                return false;
            }
            moved_new.push_back(i);
        }
    remove_tree(stage);
    message = "Backup restored. Your previous data was kept in: " + old;
    return true;
}

// ---------------------------------------------------------------- export / import

bool export_notes(Store &store, const std::string &dir, ExportResult &result, std::string &error) {
    try {
        g_mkdir_with_parents(dir.c_str(), 0755);
        if (!is_dir(dir)) throw std::runtime_error("The export folder could not be created.");
        std::string rec_dir = join(data_root(), "recordings");
        std::set<std::string> top;
        for (const Group &g : store.groups()) {
            std::vector<Note> notes = store.notes(g.id);
            if (notes.empty()) continue;
            std::string gdir = join(dir, unique_in(dir, safe_name(g.name), "", top));
            g_mkdir_with_parents(gdir.c_str(), 0755);
            std::set<std::string> used;
            for (const Note &n : notes) {
                std::string stem = safe_name(n.title);
                bool wrote = false;
                if (!n.body.empty() || n.kind == 0) {
                    std::string f = unique_in(gdir, stem, ".txt", used);
                    if (!g_file_set_contents(join(gdir, f).c_str(), n.body.c_str(), -1, nullptr))
                        throw std::runtime_error("Could not write " + f);
                    wrote = true;
                }
                int k = 0;
                for (const Recording &r : store.recordings_for_note(n.id)) {
                    std::string ext = r.file.find('.') == std::string::npos ? "" : r.file.substr(r.file.rfind('.'));
                    std::string f = unique_in(gdir, stem + " - voice " + std::to_string(++k), ext, used);
                    if (copy_file(join(rec_dir, r.file), join(gdir, f))) ++result.recordings;
                }
                if (wrote || k) ++result.notes;
            }
        }
        // Recordings that are not attached to any note.
        std::string loose = join(dir, "Recordings");
        std::set<std::string> used;
        for (const Recording &r : store.recordings()) {
            std::string ext = r.file.find('.') == std::string::npos ? "" : r.file.substr(r.file.rfind('.'));
            g_mkdir_with_parents(loose.c_str(), 0755);
            std::string f = unique_in(loose, safe_name(r.title), ext, used);
            if (copy_file(join(rec_dir, r.file), join(loose, f))) ++result.recordings;
        }
        return true;
    } catch (const std::exception &e) {
        error = e.what();
        return false;
    }
}

bool import_notes(Store &store, const std::string &dir, ImportResult &result, std::string &error) {
    try {
        if (!is_dir(dir)) throw std::runtime_error("That folder was not found.");
        std::vector<std::string> files;
        for (const std::string &name : Glib::Dir(dir)) {
            Glib::ustring low = Glib::ustring(name).lowercase();
            auto ends = [&](const char *ext) {
                size_t n = std::strlen(ext);
                return low.bytes() > n && low.raw().compare(low.bytes() - n, n, ext) == 0;
            };
            if (ends(".txt") || ends(".md")) files.push_back(name);
        }
        std::sort(files.begin(), files.end());
        if (files.empty()) throw std::runtime_error("No .txt or .md files were found in that folder.");
        if (files.size() > 500) {
            result.skipped += int(files.size()) - 500;
            files.resize(500);
        }
        Group g;
        g.name = "Imported " + Glib::DateTime::create_now_local().format("%F %H:%M");
        for (const std::string &name : files) {
            std::string path = join(dir, name);
            gchar *text = nullptr;
            gsize len = 0;
            if (!g_file_test(path.c_str(), G_FILE_TEST_IS_REGULAR) || !g_file_get_contents(path.c_str(), &text, &len, nullptr) ||
                len > 1024 * 1024 || !g_utf8_validate(text, gssize(len), nullptr)) {
                g_free(text);
                ++result.skipped;
                continue;
            }
            std::string body(text, len);
            g_free(text);
            std::string title = name.substr(0, name.rfind('.'));
            if (!result.group) result.group = store.add_group(g);
            store.add_note(result.group, title, body);
            ++result.imported;
        }
        return true;
    } catch (const std::exception &e) {
        error = e.what();
        return false;
    }
}
