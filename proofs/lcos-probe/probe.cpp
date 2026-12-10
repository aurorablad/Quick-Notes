// SPDX-License-Identifier: GPL-3.0-or-later
// lcos-probe: throwaway compatibility test for LCOS Notes.
#include <gtkmm.h>
#include <gst/gst.h>
#include <sqlite3.h>
#include <gnu/libc-version.h>
#include <sys/utsname.h>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>

namespace {

std::string data_dir, report_path;
sqlite3 *db = nullptr;
Gtk::TextView *log_view = nullptr;

void report(const std::string &line) {
    std::ofstream(report_path, std::ios::app) << line << '\n';
    std::cout << line << std::endl;
    if (log_view) {
        auto buf = log_view->get_buffer();
        buf->insert(buf->end(), line + "\n");
        auto mark = buf->create_mark(buf->end());
        log_view->scroll_to(mark);
        buf->delete_mark(mark);
    }
}

bool sql(const std::string &q) {
    char *err = nullptr;
    if (sqlite3_exec(db, q.c_str(), nullptr, nullptr, &err) == SQLITE_OK) return true;
    report(std::string("FAIL sqlite: ") + (err ? err : "?"));
    sqlite3_free(err);
    return false;
}

std::string get(const std::string &key) {
    sqlite3_stmt *st = nullptr;
    std::string out;
    if (sqlite3_prepare_v2(db, "SELECT v FROM kv WHERE k=?", -1, &st, nullptr) != SQLITE_OK) return out;
    sqlite3_bind_text(st, 1, key.c_str(), -1, SQLITE_TRANSIENT);
    if (sqlite3_step(st) == SQLITE_ROW)
        if (auto *t = sqlite3_column_text(st, 0)) out = reinterpret_cast<const char *>(t);
    sqlite3_finalize(st);
    return out;
}

void put(const std::string &key, const std::string &value) {
    sqlite3_stmt *st = nullptr;
    if (sqlite3_prepare_v2(db, "INSERT OR REPLACE INTO kv VALUES(?,?)", -1, &st, nullptr) != SQLITE_OK) {
        report("FAIL sqlite prepare");
        return;
    }
    sqlite3_bind_text(st, 1, key.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, value.c_str(), -1, SQLITE_TRANSIENT);
    if (sqlite3_step(st) != SQLITE_DONE) report(std::string("FAIL sqlite write: ") + sqlite3_errmsg(db));
    sqlite3_finalize(st);
}

void environment() {
    report("=== lcos-probe " + std::string(Glib::DateTime::create_now_local().format("%F %T")) + " ===");
    std::ifstream os("/etc/os-release");
    for (std::string l; std::getline(os, l);)
        if (l.rfind("PRETTY_NAME", 0) == 0 || l.rfind("VERSION_CODENAME", 0) == 0) report(l);
    utsname u{};
    uname(&u);
    report(std::string("kernel ") + u.release + " " + u.machine);
    report(std::string("glibc ") + gnu_get_libc_version());
    report("gtk " + std::to_string(gtk_get_major_version()) + "." + std::to_string(gtk_get_minor_version()) +
           "." + std::to_string(gtk_get_micro_version()));
    report(std::string("sqlite ") + sqlite3_libversion());
    report(gst_version_string());
    for (const char *e : {"pulsesrc", "pulsesink", "alsasrc", "autoaudiosrc", "autoaudiosink", "vorbisenc",
                          "vorbisdec", "oggmux", "oggdemux", "wavenc", "wavparse", "playbin"}) {
        GstElementFactory *f = gst_element_factory_find(e);
        report(std::string(f ? "OK      " : "MISSING ") + "element " + e);
        if (f) gst_object_unref(f);
    }
    for (const char *v : {"XDG_CURRENT_DESKTOP", "XDG_SESSION_TYPE", "APPIMAGE"}) {
        const char *s = std::getenv(v);
        report(std::string(v) + "=" + (s ? s : "(unset)"));
    }
    if (auto display = Gdk::Display::get_default())
        for (int i = 0; i < display->get_n_monitors(); ++i) {
            auto m = display->get_monitor(i);
            Gdk::Rectangle r;
            m->get_geometry(r);
            report("monitor " + std::to_string(i) + ": " + std::to_string(r.get_width()) + "x" +
                   std::to_string(r.get_height()) + "+" + std::to_string(r.get_x()) + "+" +
                   std::to_string(r.get_y()) + " scale " + std::to_string(m->get_scale_factor()));
        }
}

// ---------- audio ----------
class Audio {
public:
    ~Audio() { drop(); }

    bool record(const std::string &ext) {
        if (pipe) { report("Stop the current recording or playback first."); return false; }
        const char *src = std::getenv("LCOS_PROBE_SOURCE");  // used only for automated testing
        final_path = data_dir + "/test." + ext;
        part_path = final_path + ".part";
        std::string desc = std::string(src ? src : "pulsesrc") + " ! audioconvert ! audioresample ! " +
                           (ext == "ogg" ? "vorbisenc ! oggmux" : "audio/x-raw,format=S16LE ! wavenc") +
                           " ! filesink name=out";
        if (!start(desc)) return false;
        recording = true;
        report("recording " + ext + " ...");
        return true;
    }

    void toggle_pause() {
        if (!pipe) return;
        paused = !paused;
        gst_element_set_state(pipe, paused ? GST_STATE_PAUSED : GST_STATE_PLAYING);
        report(paused ? "paused" : "resumed");
    }

    void stop() {
        if (!pipe) return;
        if (!recording) { drop(); report("playback stopped"); return; }
        if (paused) toggle_pause();
        // EOS lets the muxer finish the file; the bus handler does the rename.
        gst_element_send_event(pipe, gst_event_new_eos());
    }

    void play(const std::string &path) {
        if (pipe) { report("Stop first."); return; }
        if (!Glib::file_test(path, Glib::FILE_TEST_EXISTS)) { report("nothing to play: " + path); return; }
        gchar *uri = gst_filename_to_uri(path.c_str(), nullptr);
        std::string desc = std::string("playbin uri=\"") + uri + "\"";
        if (std::getenv("LCOS_PROBE_SOURCE")) desc += " audio-sink=fakesink";
        g_free(uri);
        playing = path;
        if (start(desc)) report("playing " + path);
    }

    bool busy() const { return pipe != nullptr; }

private:
    GstElement *pipe = nullptr;
    guint watch = 0;
    bool recording = false, paused = false;
    std::string final_path, part_path, playing;

    bool start(const std::string &desc) {
        GError *err = nullptr;
        pipe = gst_parse_launch(desc.c_str(), &err);
        if (!pipe || err) {
            report(std::string("FAIL pipeline: ") + (err ? err->message : "?"));
            g_clear_error(&err);
            drop();
            return false;
        }
        if (GstElement *out = gst_bin_get_by_name(GST_BIN(pipe), "out")) {
            g_object_set(out, "location", part_path.c_str(), nullptr);
            gst_object_unref(out);
        }
        GstBus *bus = gst_element_get_bus(pipe);
        watch = gst_bus_add_watch(bus, &Audio::on_bus, this);
        gst_object_unref(bus);
        if (gst_element_set_state(pipe, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
            GstBus *b = gst_element_get_bus(pipe);
            if (GstMessage *m = gst_bus_pop_filtered(b, GST_MESSAGE_ERROR)) {
                on_bus(b, m, this);
                gst_message_unref(m);
            } else {
                report("FAIL could not start audio (no device?)");
                drop();
            }
            gst_object_unref(b);
            return false;
        }
        return true;
    }

    void drop() {
        if (watch) g_source_remove(watch);
        watch = 0;
        if (pipe) {
            gst_element_set_state(pipe, GST_STATE_NULL);
            gst_object_unref(pipe);
        }
        pipe = nullptr;
        recording = paused = false;
    }

    static gboolean on_bus(GstBus *, GstMessage *msg, gpointer self) {
        auto *a = static_cast<Audio *>(self);
        if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR) {
            GError *err = nullptr;
            gst_message_parse_error(msg, &err, nullptr);
            report(std::string("FAIL audio: ") + err->message);
            g_clear_error(&err);
            a->drop();
        } else if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_EOS) {
            if (a->recording) {
                std::string from = a->part_path, to = a->final_path;
                a->drop();
                if (std::rename(from.c_str(), to.c_str()) == 0) report("OK saved " + to);
                else report("FAIL rename " + from);
            } else {
                gint64 pos = 0;
                gst_element_query_position(a->pipe, GST_FORMAT_TIME, &pos);
                report("OK playback finished, length " + std::to_string(double(pos) / GST_SECOND) + " s");
                a->drop();
            }
        }
        return TRUE;
    }
};

// ---------- note window ----------
class Note : public Gtk::Window {
public:
    Note(const std::string &key, bool borderless) : key_(key) {
        set_title("Probe note (" + key + ")");
        set_decorated(!borderless);
        set_default_size(260, 200);
        auto css = Gtk::CssProvider::create();
        css->load_from_data("textview text { background-color: #fff59d; color: #000; }");
        text.get_style_context()->add_provider(css, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
        text.set_wrap_mode(Gtk::WRAP_WORD);
        std::string saved = get(key + ".text");
        text.get_buffer()->set_text(saved.empty() ? "Type here, move and resize me." : saved);
        text.get_buffer()->signal_changed().connect([this] { put(key_ + ".text", text.get_buffer()->get_text()); });
        top.set_label("Always on top");
        top.signal_toggled().connect([this] {
            set_keep_above(top.get_active());
            report(key_ + std::string(" keep-above requested: ") + (top.get_active() ? "on" : "off"));
        });
        drag.set_label("Drag here to move");
        grip.add_events(Gdk::BUTTON_PRESS_MASK);
        grip.add(drag);
        grip.signal_button_press_event().connect([this](GdkEventButton *e) {
            begin_move_drag(e->button, e->x_root, e->y_root, e->time);
            return true;
        });
        resize_btn.set_label("Drag to resize");
        resize_btn.signal_button_press_event().connect([this](GdkEventButton *e) {
            begin_resize_drag(Gdk::WINDOW_EDGE_SOUTH_EAST, e->button, e->x_root, e->y_root, e->time);
            return true;
        }, false);
        scroll.add(text);
        if (borderless) box.pack_start(grip, Gtk::PACK_SHRINK);
        box.pack_start(scroll);
        box.pack_start(top, Gtk::PACK_SHRINK);
        if (borderless) box.pack_start(resize_btn, Gtk::PACK_SHRINK);
        add(box);
        show_all_children();
    }

    void open() {
        std::string g = get(key_ + ".geom");
        int x, y, w, h;
        if (std::sscanf(g.c_str(), "%d %d %d %d", &x, &y, &w, &h) == 4) {
            resize(w, h);
            move(x, y);
            report(key_ + " restoring to " + g);
        }
        present();
        Glib::signal_timeout().connect_once(sigc::mem_fun(*this, &Note::log_geometry), 1000);
    }

    void log_geometry() {
        if (!get_visible()) return;
        report(key_ + " actual geometry " + geometry());
    }

    std::string geometry() {
        int x, y, w, h;
        get_position(x, y);
        get_size(w, h);
        return std::to_string(x) + " " + std::to_string(y) + " " + std::to_string(w) + " " + std::to_string(h);
    }

    void save() {
        if (get_visible()) put(key_ + ".geom", geometry());
    }

protected:
    bool on_configure_event(GdkEventConfigure *e) override {
        bool r = Gtk::Window::on_configure_event(e);
        save();
        return r;
    }

private:
    std::string key_;
    Gtk::Box box{Gtk::ORIENTATION_VERTICAL};
    Gtk::EventBox grip;
    Gtk::Label drag;
    Gtk::ScrolledWindow scroll;
    Gtk::TextView text;
    Gtk::CheckButton top;
    Gtk::Button resize_btn;
};

// ---------- control window ----------
class Control : public Gtk::Window {
public:
    Control() : classic("classic", false), bare("borderless", true) {
        set_title("lcos-probe");
        set_default_size(560, 460);
        set_border_width(8);
        box.set_spacing(6);
        button(row1, "Open classic note", [this] { classic.open(); });
        button(row1, "Open borderless note", [this] { bare.open(); });
        button(row1, "Force-kill app", [] {
            put("killtest", "written before forced kill");
            report("killing now; start the probe again");
            std::raise(SIGKILL);
        });
        button(row2, "Record Ogg", [this] { audio.record("ogg"); });
        button(row2, "Record WAV", [this] { audio.record("wav"); });
        button(row2, "Pause/Resume", [this] { audio.toggle_pause(); });
        button(row2, "Stop", [this] { audio.stop(); });
        button(row3, "Play Ogg", [this] { audio.play(data_dir + "/test.ogg"); });
        button(row3, "Play WAV", [this] { audio.play(data_dir + "/test.wav"); });
        button(row3, "Play unfinished Ogg", [this] { audio.play(data_dir + "/test.ogg.part"); });
        view.set_editable(false);
        view.set_monospace(true);
        scroll.add(view);
        box.pack_start(row1, Gtk::PACK_SHRINK);
        box.pack_start(row2, Gtk::PACK_SHRINK);
        box.pack_start(row3, Gtk::PACK_SHRINK);
        box.pack_start(scroll);
        add(box);
        show_all_children();
        log_view = &view;
    }
    ~Control() override { log_view = nullptr; }

private:
    Gtk::Box box{Gtk::ORIENTATION_VERTICAL}, row1, row2, row3;
    Gtk::ScrolledWindow scroll;
    Gtk::TextView view;
    Note classic, bare;
    Audio audio;

    template <class F> void button(Gtk::Box &row, const char *label, F f) {
        auto *b = Gtk::manage(new Gtk::Button(label));
        b->signal_clicked().connect(f);
        row.set_spacing(6);
        row.pack_start(*b, Gtk::PACK_SHRINK);
    }
};

// Automated check: record (with a pause) and play back both formats.
int selftest() {
    Audio audio;
    auto loop = Glib::MainLoop::create();
    auto pump = [&](unsigned ms) {
        Glib::signal_timeout().connect_once([&] { loop->quit(); }, ms);
        loop->run();
    };
    for (const std::string ext : {"ogg", "wav"}) {
        if (!audio.record(ext)) return 1;
        pump(2000); audio.toggle_pause();
        pump(1000); audio.toggle_pause();
        pump(2000); audio.stop();
        for (int i = 0; i < 50 && audio.busy(); ++i) pump(100);
        audio.play(data_dir + "/test." + ext);
        for (int i = 0; i < 100 && audio.busy(); ++i) pump(100);
    }
    return 0;
}

}  // namespace

int main(int argc, char **argv) {
    gst_init(&argc, &argv);
    const bool test = argc > 1 && std::string(argv[1]) == "--selftest";
    if (test) argc = 1;
    auto app = Gtk::Application::create(argc, argv, "org.lcosnotes.Probe", Gio::APPLICATION_NON_UNIQUE);

    data_dir = Glib::get_user_data_dir() + "/lcos-probe";
    report_path = Glib::get_home_dir() + "/lcos-probe-report.txt";
    g_mkdir_with_parents(data_dir.c_str(), 0700);
    if (sqlite3_open((data_dir + "/probe.db").c_str(), &db) != SQLITE_OK) {
        std::cerr << "cannot open database\n";
        return 1;
    }
    sql("PRAGMA journal_mode=WAL");
    sql("CREATE TABLE IF NOT EXISTS kv(k TEXT PRIMARY KEY, v TEXT)");

    environment();
    if (!get("killtest").empty()) {
        report("OK data survived forced kill: " + get("killtest"));
        sql("DELETE FROM kv WHERE k='killtest'");
    }

    int rc;
    if (test) {
        rc = selftest();
    } else {
        Control control;
        rc = app->run(control);
    }
    sqlite3_close(db);
    return rc;
}
