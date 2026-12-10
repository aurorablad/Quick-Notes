// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/app.h"
#include "notes/note_window.h"
#include "organizer/organizer.h"
#include "audio/voice_windows.h"
#include <set>
#include "app/transfer.h"
#include <glib-unix.h>
#include <glib/gstdio.h>
#include <csignal>
#include <iostream>

bool confirm(Gtk::Window &parent, const std::string &question) {
    Gtk::MessageDialog d(parent, question, false, Gtk::MESSAGE_QUESTION, Gtk::BUTTONS_OK_CANCEL, true);
    return d.run() == Gtk::RESPONSE_OK;
}

App::App(Store &s) : store(s) {}
App::~App() = default;

bool App::guard(const std::function<void()> &write) {
    try {
        write();
        return true;
    } catch (const std::exception &e) {
        Gtk::MessageDialog d(std::string("Quick Notes could not save: ") + e.what() +
                                 "\nCheck free disk space. Keep the note open and try again.",
                             false, Gtk::MESSAGE_ERROR);
        d.run();
        return false;
    }
}

NoteWindow &App::window(int64_t id) {
    auto &w = windows_[id];
    if (!w) w = std::make_unique<NoteWindow>(*this, id);
    return *w;
}

std::string App::recordings_dir() const {
    std::string dir = Glib::build_filename(Glib::get_user_data_dir(), "lcos-notes", "recordings");
    g_mkdir_with_parents(dir.c_str(), 0700);
    return dir;
}

void App::record(int64_t note_id) {
    if (!recorder_) recorder_ = std::make_unique<RecorderWindow>(*this);
    recorder_->open(note_id);
}

std::string App::backgrounds_dir() const {
    std::string dir = Glib::build_filename(Glib::get_user_data_dir(), "lcos-notes", "backgrounds");
    g_mkdir_with_parents(dir.c_str(), 0700);
    return dir;
}

std::string App::recording_format() const { return store.setting("record_format") == "wav" ? "wav" : "ogg"; }

void App::set_recording_format(const std::string &f) {
    guard([&] { store.set_setting("record_format", f == "wav" ? "wav" : "ogg"); });
}

std::string App::new_recording_path() const {
    std::string dir = recordings_dir(), ext = "." + recording_format();
    std::string base = "rec-" + Glib::DateTime::create_now_local().format("%Y%m%d-%H%M%S");
    std::string path = Glib::build_filename(dir, base + ext);
    for (int n = 2; Glib::file_test(path, Glib::FILE_TEST_EXISTS) ||
                    Glib::file_test(path + ".part", Glib::FILE_TEST_EXISTS); ++n)
        path = Glib::build_filename(dir, base + "-" + std::to_string(n) + ext);
    return path;
}

void App::play_recording(int64_t id, int64_t note_id) {
    if (!player_) player_ = std::make_unique<PlayerWindow>(*this);
    try {
        player_->open(store.recording(id), note_id);
    } catch (const std::exception &) {
    }
}

void App::stop_playing(int64_t id) {
    if (player_) player_->stop_if(id);
}

void App::show_recordings() {
    if (!recordings_) recordings_ = std::make_unique<RecordingsWindow>(*this);
    recordings_->refresh();
    recordings_->present();
}

void App::recordings_changed() {
    if (recordings_ && recordings_->get_visible()) recordings_->refresh();
    for (auto &w : windows_) w.second->refresh_footer();
}

// A crash or power cut can leave "name.ogg.part" files, and files could be copied in by hand.
// Nothing is deleted here: such files are renamed if needed and added to the list.
void App::recover_recordings() {
    std::string dir = recordings_dir();
    std::set<std::string> known;
    for (const Recording &r : store.recordings()) known.insert(r.file);
    std::vector<std::string> files;
    try {
        for (const std::string &f : Glib::Dir(dir)) files.push_back(f);
    } catch (const Glib::Error &) {
        return;
    }
    guard([&] {
        for (std::string f : files) {
            bool part = f.size() > 5 && f.compare(f.size() - 5, 5, ".part") == 0;
            std::string name = part ? f.substr(0, f.size() - 5) : f;
            bool audio = name.size() > 4 && (name.compare(name.size() - 4, 4, ".ogg") == 0 ||
                                             name.compare(name.size() - 4, 4, ".wav") == 0);
            if (!audio || known.count(name)) continue;
            if (part && Glib::file_test(Glib::build_filename(dir, name), Glib::FILE_TEST_EXISTS)) continue;
            if (part && Glib::file_test(Glib::build_filename(dir, f), Glib::FILE_TEST_EXISTS)) {
                GStatBuf st;
                if (g_stat(Glib::build_filename(dir, f).c_str(), &st) == 0 && st.st_size == 0) {   // nothing was recorded
                    g_unlink(Glib::build_filename(dir, f).c_str());
                    continue;
                }
            }
            if (part && g_rename(Glib::build_filename(dir, f).c_str(), Glib::build_filename(dir, name).c_str()) != 0)
                continue;
            store.add_recording((part ? "Recovered recording " : "Recording ") + name.substr(0, name.size() - 4),
                                name, 0);
            known.insert(name);
        }
    });
}

// Reminders: a note whose time has come is shown and raised; missed ones fire at start-up.
void App::check_reminders() {
    std::vector<Note> due;
    try {
        due = store.due_reminders(Glib::DateTime::create_now_utc().to_unix());
    } catch (const std::exception &) {
        return;
    }
    for (const Note &n : due) {
        if (!guard([&] { store.set_reminder(n.id, 0); })) continue;   // fire once
        open_group(n.group_id, n.id);
        window(n.group_id).alert();
    }
    if (!due.empty()) {
        recordings_changed();
        changed();
    }
}

void App::start() {
    make_tray();
    remind_tick_ = Glib::signal_timeout().connect([this] { check_reminders(); return true; }, 20000);
    recover_recordings();
    Glib::signal_idle().connect_once([this] { check_reminders(); });
    if (store.groups().empty()) {
        if (import_xfce() == 0) new_group();
        return;
    }
    bool any = false;
    for (const Group &g : store.groups())
        if (g.visible && !store.notes(g.id).empty()) {
            window(g.id).open();
            any = true;
        }
    if (!any) show_organizer();
}

void App::open_group(int64_t id, int64_t note_id) { window(id).open(note_id); }

void App::reload_group(int64_t id) {
    auto it = windows_.find(id);
    if (it != windows_.end()) it->second->reload();
}

void App::new_group() {
    int64_t id = 0;
    bool ok = guard([&] {
        Group g;
        size_t n = store.groups().size();
        g.name = n ? "Notes " + std::to_string(n + 1) : "Notes";
        g.geom.x += int(n % 8) * 28;
        g.geom.y += int(n % 8) * 28;
        id = store.add_group(g);
        store.add_note(id, "Note 1", "");
    });
    if (!ok) return;
    window(id).open();
    changed();
}

void App::show_all() {
    for (const Group &g : store.groups())
        if (!store.notes(g.id).empty()) window(g.id).open();
}

void App::hide_all() {
    for (auto &w : windows_)
        if (w.second->get_visible()) w.second->hide_note();
}

void App::show_organizer() {
    if (!organizer_) organizer_ = std::make_unique<Organizer>(*this);
    organizer_->refresh();
    organizer_->present();
}

void App::changed() {
    if (organizer_ && organizer_->get_visible()) organizer_->refresh();
}

void App::flush() {
    for (auto &w : windows_) w.second->flush();
}

void App::quit() {
    flush();
    Gio::Application::get_default()->quit();
}

// Xfce Notes keeps one folder per window and one plain-text file per note.
int App::import_xfce() {
    std::string root = Glib::build_filename(Glib::get_user_data_dir(), "notes");
    if (!Glib::file_test(root, Glib::FILE_TEST_IS_DIR) || store.setting("xfce_imported") == "1") return 0;
    int count = 0;
    std::vector<int64_t> made;
    guard([&] {
        for (const std::string &folder : Glib::Dir(root)) {
            std::string dir = Glib::build_filename(root, folder);
            if (!Glib::file_test(dir, Glib::FILE_TEST_IS_DIR)) continue;
            int64_t group = 0;
            for (const std::string &file : Glib::Dir(dir)) {
                std::string path = Glib::build_filename(dir, file);
                if (!Glib::file_test(path, Glib::FILE_TEST_IS_REGULAR)) continue;
                std::string text;
                try { text = Glib::file_get_contents(path); } catch (const Glib::Error &) { continue; }
                if (!g_utf8_validate(text.data(), gssize(text.size()), nullptr)) continue;
                if (!group) {
                    Group g;
                    g.name = Glib::filename_display_name(folder);
                    g.geom.x += int(made.size() % 8) * 32;
                    g.geom.y += int(made.size() % 8) * 32;
                    group = store.add_group(g);
                    made.push_back(group);
                }
                store.add_note(group, Glib::filename_display_name(file), text);
                ++count;
            }
        }
        if (count) store.set_setting("xfce_imported", "1");
    });
    for (int64_t id : made) window(id).open();
    changed();
    return count;
}

namespace {
std::string autostart_path() {
    return Glib::build_filename(Glib::get_user_config_dir(), "autostart", "lcos-notes.desktop");
}
}  // namespace

bool App::autostart() const { return Glib::file_test(autostart_path(), Glib::FILE_TEST_EXISTS); }

void App::set_autostart(bool on) {
    if (!on) {
        g_unlink(autostart_path().c_str());
        return;
    }
    std::string exe = Glib::getenv("APPIMAGE");
    if (exe.empty()) {
        if (char *self = g_file_read_link("/proc/self/exe", nullptr)) {
            exe = self;
            g_free(self);
        }
    }
    // Desktop-entry quoting for the Exec line.
    std::string quoted = "\"";
    for (char c : exe) {
        if (c == '"' || c == '\\' || c == '`' || c == '$') quoted += "\\\\";
        if (c == '%') quoted += '%';
        quoted += c;
    }
    quoted += "\"";
    g_mkdir_with_parents(Glib::path_get_dirname(autostart_path()).c_str(), 0700);
    guard([&] {
        try {
            Glib::file_set_contents(autostart_path(),
                                    "[Desktop Entry]\nType=Application\nName=Quick Notes\nExec=" + quoted +
                                        "\nTerminal=false\n");
        } catch (const Glib::Error &e) {
            throw std::runtime_error(e.what());
        }
    });
}

bool App::hide_from_taskbar() { return store.setting("hide_taskbar") == "1"; }

void App::set_hide_from_taskbar(bool on) {
    guard([&] { store.set_setting("hide_taskbar", on ? "1" : "0"); });
    for (auto &w : windows_) w.second->apply_taskbar_hint();
}

void App::make_tray() {
    // A small yellow note drawn at run time, so no icon theme is needed.
    auto surface = Cairo::ImageSurface::create(Cairo::FORMAT_ARGB32, 22, 22);
    auto cr = Cairo::Context::create(surface);
    cr->rectangle(2.5, 2.5, 17, 17);
    cr->set_source_rgb(1.0, 0.93, 0.35);
    cr->fill_preserve();
    cr->set_source_rgb(0, 0, 0);
    cr->set_line_width(1);
    cr->stroke();
    for (int y : {7, 11, 15}) {
        cr->move_to(5, y + 0.5);
        cr->line_to(17, y + 0.5);
    }
    cr->stroke();
    tray_ = Gtk::StatusIcon::create(Gdk::Pixbuf::create(surface, 0, 0, 22, 22));
    tray_->set_tooltip_text("Quick Notes");
    tray_->signal_activate().connect([this] {
        bool any = false;
        for (auto &w : windows_) any = any || w.second->get_visible();
        any ? hide_all() : show_all();
    });
    tray_->signal_popup_menu().connect([this](guint button, guint32 time) {
        tray_menu_ = std::make_unique<Gtk::Menu>();
        auto add = [this](const char *label, std::function<void()> act) {
            auto *m = Gtk::manage(new Gtk::MenuItem(label));
            m->signal_activate().connect([act] { act(); });
            tray_menu_->append(*m);
        };
        add("New window", [this] { new_group(); });
        add("Show all notes", [this] { show_all(); });
        add("Hide all notes", [this] { hide_all(); });
        add("Record voice note", [this] { record(0); });
        add("Recordings…", [this] { show_recordings(); });
        add("All notes and settings…", [this] { show_organizer(); });
        add("About", [] {
            Gtk::AboutDialog d;
            d.set_program_name("Quick Notes");
            d.set_version(VERSION);
            d.set_comments("Sticky notes and voice notes. Offline, no accounts. Made for LCOS.");
            d.set_license_type(Gtk::LICENSE_GPL_3_0);
            d.run();
        });
        add("Quit", [this] { quit(); });
        tray_menu_->show_all();
        tray_menu_->popup(button, time);
    });
}

// Headless check of the audio engine: record with a pause, then play back and watch the levels.
static int selftest_audio(const std::string &ext) {
    Gio::init();
    auto loop = Glib::MainLoop::create();
    Recorder rec;
    Player pl;
    std::string path = Glib::build_filename(Glib::get_tmp_dir(), "quick-notes-selftest" + ext);
    g_unlink(path.c_str());
    int rec_levels = 0, play_levels = 0;
    int64_t recorded = 0, max_pos = 0, dur = 0;
    bool saved = false, finished = false;
    rec.signal_level.connect([&](double) { ++rec_levels; });
    rec.signal_error.connect([&](std::string t) { std::cout << "FAIL " << t << std::endl; loop->quit(); });
    rec.signal_finished.connect([&](std::string, int64_t ms) { saved = true; recorded = ms; loop->quit(); });
    if (!rec.start(path)) return 1;
    Glib::signal_timeout().connect_once([&] { rec.toggle_pause(); }, 1000);
    Glib::signal_timeout().connect_once([&] { rec.toggle_pause(); }, 1500);
    Glib::signal_timeout().connect_once([&] { rec.stop(); }, 3000);
    Glib::signal_timeout().connect_once([&] { loop->quit(); }, 10000);
    loop->run();
    std::cout << (saved ? "OK" : "FAIL") << " recorded " << recorded << " ms, " << rec_levels << " level updates, file "
              << (Glib::file_test(path, Glib::FILE_TEST_EXISTS) ? "exists" : "MISSING") << std::endl;
    pl.signal_level.connect([&](double) { ++play_levels; });
    pl.signal_position.connect([&](int64_t p, int64_t d) { max_pos = std::max(max_pos, p); dur = std::max(dur, d); });
    pl.signal_finished.connect([&] { finished = true; loop->quit(); });
    pl.signal_error.connect([&](std::string t) { std::cout << "FAIL " << t << std::endl; loop->quit(); });
    pl.load(path);
    pl.play();
    Glib::signal_timeout().connect_once([&] { loop->quit(); }, 10000);
    loop->run();
    std::cout << (finished ? "OK" : "FAIL") << " playback: position reached " << max_pos << " ms of " << dur << " ms, "
              << play_levels << " level updates" << std::endl;
    g_unlink(path.c_str());
    return saved && finished && rec_levels > 10 && play_levels > 10 ? 0 : 1;
}

// Command-line backup / restore / export / import (no windows). Close the program first.
static bool cli_transfer(int argc, char **argv, int &rc) {
    std::string cmd = argv[1], arg = argc > 2 ? argv[2] : "";
    if (cmd != "--backup" && cmd != "--restore" && cmd != "--export" && cmd != "--import") return false;
    Gio::init();
    if (arg.empty()) {
        std::cerr << "usage: quick-notes " << cmd << " " << (cmd == "--backup" || cmd == "--restore" ? "FILE" : "FOLDER") << std::endl;
        rc = 2;
        return true;
    }
    std::string msg, err;
    if (cmd == "--restore") {
        if (!stage_restore(arg, err)) { std::cerr << "FAILED: " << err << std::endl; rc = 1; return true; }
        apply_staged_restore(msg);
        std::cout << msg << std::endl;
        rc = 0;
        return true;
    }
    apply_staged_restore(msg);
    Store store(Glib::build_filename(data_root(), "notes.db"));
    if (cmd == "--backup") {
        if (!make_backup(store, arg, err)) { std::cerr << "FAILED: " << err << std::endl; rc = 1; return true; }
        std::cout << "Backup written: " << arg << std::endl;
    } else if (cmd == "--export") {
        ExportResult r;
        if (!export_notes(store, arg, r, err)) { std::cerr << "FAILED: " << err << std::endl; rc = 1; return true; }
        std::cout << "Exported " << r.notes << " note(s) and " << r.recordings << " recording(s) to " << arg << std::endl;
    } else {
        ImportResult r;
        if (!import_notes(store, arg, r, err)) { std::cerr << "FAILED: " << err << std::endl; rc = 1; return true; }
        std::cout << "Imported " << r.imported << " note(s), skipped " << r.skipped << std::endl;
    }
    rc = 0;
    return true;
}

int main(int argc, char **argv) {
    gst_init(&argc, &argv);
    if (argc > 1 && std::string(argv[1]) == "--selftest-audio")
        return selftest_audio(argc > 2 && std::string(argv[2]) == "wav" ? ".wav" : ".ogg");
    if (argc > 1 && std::string(argv[1]).rfind("--", 0) == 0 && std::string(argv[1]) != "--version") {
        int rc = 0;
        if (cli_transfer(argc, argv, rc)) return rc;
    }
    if (argc > 1 && std::string(argv[1]) == "--version") {
        std::cout << "quick-notes " << VERSION << std::endl;
        return 0;
    }
    auto gapp = Gtk::Application::create(argc, argv, "org.lcosnotes.Notes");
    std::unique_ptr<Store> store;
    std::unique_ptr<App> app;

    gapp->signal_startup().connect([&] {
        std::string dir = data_root();
        std::string restored;
        bool did_restore = apply_staged_restore(restored);
        try {
            store = std::make_unique<Store>(Glib::build_filename(dir, "notes.db"));
        } catch (const std::exception &e) {
            Gtk::MessageDialog d(std::string("Quick Notes cannot open its database: ") + e.what(), false,
                                 Gtk::MESSAGE_ERROR);
            d.run();
            return;
        }
        app = std::make_unique<App>(*store);
        if (did_restore || !restored.empty()) {
            Gtk::MessageDialog d(restored, false, did_restore ? Gtk::MESSAGE_INFO : Gtk::MESSAGE_WARNING);
            d.run();
        }
        gapp->hold();                    // stay in the tray when every window is hidden
        app->start();
        for (int sig : {SIGINT, SIGTERM, SIGHUP})
            g_unix_signal_add(sig, [](gpointer p) -> gboolean {
                static_cast<App *>(p)->quit();
                return G_SOURCE_REMOVE;
            }, app.get());
    });
    // Starting the program again while it runs brings every note back.
    bool first = true;
    gapp->signal_activate().connect([&] {
        if (!first && app) app->show_all();
        first = false;
    });
    int rc = gapp->run();
    app.reset();
    return rc;
}
